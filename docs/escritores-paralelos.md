<!-- Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.
Documentacao proprietaria e confidencial. -->

# Escritores em paralelo — desenho (item 4 da fase 0 do Fleet)

12/10/2026. Objetivo: transações de escrita concorrentes no mesmo banco.
Hoje o schip faz ~4.500 TPS em `oltp_write_only` com qualquer concorrência; o
MariaDB chega a 22.271 com 32 threads. É também pré-requisito do Fleet v2
(executar transações locais em paralelo).

## Como o motor funciona hoje

| Peça | Onde | Efeito |
|---|---|---|
| Posse global por banco | `.trans` (pid do dono), `Tdb_trans_own` | UMA transação de escrita por banco na máquina inteira |
| Segurança física por operação | mutex robusto compartilhado no cabeçalho de cada tabela, `Tdb_lock_all` em `Tdb_write/rewrite/delete` (tabela + ligadas Pt/Lt + FK, em ordem de nome) | alocação, índice e UNIQUE já são seguros entre processos POR OPERAÇÃO |
| Desfazer | em memória, por `Tdb` (por processo): imagem anterior do registro, caudas `.var` sobrescritas, células `.lkn`, arquivos de catálogo | rollback reaplica em ordem inversa |
| Rollback de DELETE | regrava no MESMO recid ("se outra conexão reciclou esse recid, perde") | só é seguro porque as transações são seriais |
| Leitura sem leitura suja | servidor: bits `sujo`/`lendo`/`escrevendo` por tabela (ver "Leitura sem espera" abaixo) | leitor espera tabela suja de transação alheia — exceto a leitura simples por chave única de linha não travada |
| FOR UPDATE | `Tdb_lock_table`: segura o mutex da tabela até o fim | — |

## O que quebra se só tirar a posse global

1. **Escrita sobre escrita**: T1 altera a linha R (no lugar, sem confirmar), T2
   altera R; se T1 desfizer, a imagem antiga apaga a escrita de T2.
2. **Recid reciclado**: T1 apaga R (slot vai à lista livre), T2 insere e reusa o
   slot, T1 desfaz e regrava R por cima da linha de T2.
3. **Listas Pt/Lt e ligações de FK** (`.lkn`): o desfazer guarda a primeira
   imagem da célula; com outra transação mexendo na mesma lista, restaurar a
   célula corrompe o encadeamento.
4. **UNIQUE**: T2 insere a chave que T1 inseriu e ainda não confirmou → erro de
   duplicata imediato; se T1 desfizer, o erro de T2 foi falso.
5. **Leitura dentro de transação de escrita**: T2 lê tabela suja por T1 e espera
   T1; T1 espera a linha travada por T2 → impasse.
6. **Mesmo worker**: conexões do mesmo processo dividem o `Tdb` e portanto o
   desfazer — duas transações no mesmo worker continuam seriais.

## Desenho proposto

**Gerente de travas em memória compartilhada** (por banco, entre workers):
- Trava exclusiva por linha `(tabela, recid)` com o identificador da transação,
  tomada na primeira escrita da linha e solta no COMMIT/ROLLBACK.
- Espera NUNCA bloqueia o worker: tentativa sem bloqueio, e a conexão estaciona
  (mecanismo `Tdb_err_reclock` + fila já existentes), com prazo (1205).
- Detecção de impasse: grafo de espera com no máximo `workers` transações —
  ciclo ⇒ a transação mais nova recebe 1213 (como o InnoDB).

**Correções de estrutura**:
- Remoção adiada: slot apagado por transação aberta só vai à lista livre no
  COMMIT; o rollback regrava com segurança (corrige o item 2).
- Tabelas com Pt/Lt ou FK: a transação que escreve nelas toma trava EXCLUSIVA
  da tabela (do conjunto `Tdb_lock_set`) até o fim — seriais como hoje, mas só
  entre si (item 3).
- DDL: trava exclusiva do banco (a posse global de hoje, agora só para DDL).
- UNIQUE: duplicata contra linha travada por outra transação espera a trava e
  confere de novo (item 4).
- Leitura dentro de transação de escrita: entra no grafo de espera (item 5).
- Transação por conexão no mesmo worker: o servidor troca `db->trans` ao
  despachar cada conexão (o worker executa uma instrução por vez) (item 6).

## Fases

| Fase | Entrega | Ganho esperado | Risco |
|---|---|---|---|
| A | Gerente de travas + travas de linha + remoção adiada + exclusiva para Pt/Lt/FK e DDL + impasse | escrita em linhas distintas em paralelo entre workers | alto: núcleo de transação do motor |
| B | UNIQUE espera a trava; transação por conexão no mesmo worker | menos erro falso; paralelismo além de `workers` | médio |
| C | Leitor espera só a LINHA suja (não a tabela) | leitura e escrita da mesma tabela em paralelo | alto: varredura do motor — FEITA em parte (15/10): busca por chave única; faixa e varredura ainda esperam a tabela |

Sem WAL, a atomicidade depois de queda continua como hoje (escrita parcial
possível). Cada fase com teste de concorrência que falha no código anterior,
stress com verificação de invariantes (somas, contagens, UNIQUE, listas) e
sysbench no subspace.

## Decisões pendentes

1. **Empacotamento**: a mudança é na `libschip` (pacote próprio). A árvore de
   trabalho de `lib/libschip` tem código não commitado do Fleet antigo (Codex):
   `dbflat.c`, `dbschip.c`, `dbvar.c`, `dbfleetstorage.c`. Gerar o pacote leva
   isso junto.
2. **Semântica**: conflito de escrita passa a poder dar 1213 (impasse) e 1205
   (prazo), como no MySQL/MariaDB; aplicações já tratam, mas hoje o schip só
   dá 1205.

## Estado em 13/10/2026 — fase A entregue (0.5.16~fase0.11)

Decisões tomadas: trabalho do Codex na libschip/include separado no branch
`fleet-codex`; fase A primeiro.

Implementado como desenhado, com estes acréscimos vindos dos testes:

- **Leitura antes da trava**: o SQL lê a linha e calcula o valor novo antes de
  gravar. Se a trava é tomada agora e a imagem lida difere da do arquivo, a
  instrução é refeita (sem isto: saldo final −88.200 no `leitura_suja`).
  `Tdb_delete` trava antes de reler.
- **Travas de valor de chave única** (novo e antigo) e, em UPDATE/DELETE por
  igualdade em chave única simples, trava do valor procurado antes de
  procurar (sem isto: 1062 no sysbench `oltp_write_only`).
- `trans_espera` zerado a cada despacho (pacote bem-sucedido era repetido);
  espera por trava conferida antes da regra do dono (laço de 13 mil
  repetições); época das travas só muda se havia trava a soltar e o relógio
  do prazo conta desde a primeira espera (1205 nunca vencia).
- Comando que não é DML pura (SELECT que o classificador não entende, CALL)
  espera transação ativa, para não ler o não confirmado.

Testes novos: `test/escrita_paralela_check.sh`, `test/prazo_linha_check.sh`;
`test/trava_adiada_check.sh` ajustado (espera na mesma linha; linhas
diferentes não esperam entre workers). Convivência com processo no modo
antigo verificada com duas instâncias sobre a mesma raiz.

Limitações conhecidas: conexões do mesmo worker seguem seriais (fase B); o
dono lendo por SQL não classificado pode ver o não confirmado de outra
transação; UPDATE/DELETE por chave de texto ou composta não trava o valor
procurado (pode dar 1062 no INSERT seguinte do mesmo valor); `SCHIPMY_ESCRITA_PARALELA=off`
volta ao modo antigo.

## Correções de 13/10/2026 (0.5.16~fase0.14)

Achadas pelo teste de queda do log de refazer (`test/redo_log_check.sh`), não
por ele: as duas já estavam na fase0.11 instalada.

1. **Espera circular de leitura.** Duas transações que gravam numa tabela e
   depois a leem esperavam uma pela outra: a regra "leitura espera tabela suja
   de outra transação" ficava fora do detector de impasse, e as duas paravam
   até o prazo — 50 s e 1205 nas duas (reproduzido na versão instalada). Agora
   a espera do dono entra no grafo do `dblock.c` (`Tdb_lock_espera_pid`, por pid
   do worker), e o ciclo — inclusive o misto "espero sua tabela, você espera
   minha linha" — vira 1213 na hora pelo mesmo caminho do prazo vencido: o
   pacote estacionado é descartado, a transação desfeita, a resposta sai pelo
   fio da conexão. (Uma primeira versão despachava o pacote marcado para o
   `Srv_sql_run` responder: repetia instrução.) Carga do teste: 31 commits e 8
   conexões paradas → ~9.000 commits em 4 s com ~6% de 1213. Sem versões
   anteriores de linha (MVCC) as duas não têm como seguir; o InnoDB não para
   aqui porque a leitura dele não espera. `test/impasse_leitura_check.sh`.
2. **Linha órfã no ROLLBACK.** Desfazer uma inserção devolvia o slot à lista
   livre na hora, com a trava da linha ainda segura até o fim da transação.
   Outra transação reaproveitava o slot, gravava registro e índices e só então
   esbarrava na trava ao se registrar no desfazer: a instrução falhava com a
   linha já gravada e fora de qualquer desfazer (1062 ao repetir o INSERT,
   linha a mais na tabela). Agora o desfazer também usa a remoção adiada,
   finalizada depois de soltar as travas no COMMIT e no ROLLBACK; e `Tdb_write`
   remove a linha se não conseguir registrá-la.

## Leitura sem espera (fase C, parte 1 — 15/10/2026)

O bit `sujo` fazia dois papéis: isolamento (não ler o não confirmado) e
proteção da estrutura compartilhada (árvore e páginas mapeadas), porque o
escritor só esperava os leitores na PRIMEIRA escrita da tabela. Separados:

- **`escrevendo`** (terceiro mapa, por worker): vale só durante cada
  instrução de escrita e durante COMMIT/ROLLBACK. O motor rearma o aviso a
  cada instrução (`Tdb_touch_rearma`), e o escritor espera `lendo` esvaziar a
  cada uma; no COMMIT/ROLLBACK o servidor marca tudo o que sujou e espera
  (`Srv_escreve_tudo`) — o desfazer roda com o aviso desligado e o COMMIT
  solta as travas antes de devolver os slots apagados.
- **Leitura simples** (uma tabela, sem parênteses, junção ou UNION; o
  classificador marca `lsimples`) de tabela só `suja`, entre as instruções de
  outro worker, entra sem esperar. O motor (`sql_exec_select`, gancho
  `Tsql_vigia_set`) só aceita busca por igualdade em chave única com a linha
  sem trava de outra transação (`Tdb_linha_alheia` → `Tlk_linha_alheia`):
  toda linha alterada, apagada ou inserida por transação aberta tem trava,
  então "livre" quer dizer confirmada. Linha travada ou chave não achada
  (apagada ou trocada por transação aberta): conflito; outro acesso (faixa,
  varredura): conflito de plano, e a memória do classificador para de tentar
  aquele texto. No conflito nada sai: a saída é descartada e a mesma
  instrução espera a tabela como antes (a reexecução não conta de novo nos
  limites da conta).
- Continuam estritos: `escrevendo` alheio, sujeira do agente do Fleet, DDL
  (bit do banco), outra conexão do MESMO worker (o mesmo `Tdb` e a mesma
  transação) e dono fora do pool.
- `test/leitura_sem_espera_check.sh`: linha livre responde na hora; linha
  alterada/apagada/inserida/com chave trocada, faixa e varredura esperam;
  carga com escritores (duas instruções na mesma linha, DELETE+INSERT da
  mesma chave, ROLLBACK) e leitores — nenhuma leitura errada; com a checagem
  de trava desligada o mesmo teste acusa dezenas de milhares.
- Custo medido (sysbench read_write durável): −2,6% no total (nó com
  clientes remotos +20%, os outros −5%), pelo escritor esperar os leitores a
  cada instrução. Mantida pelo comportamento: transação longa segurada pela
  aplicação não trava mais a leitura pontual das outras linhas.

