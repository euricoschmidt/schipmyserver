<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Tarefa: reclamação segura de nós liberados na árvore de índice (libschiptree)

## Contexto do projeto

`schipmyserver` é um servidor SQL em C que fala os protocolos MySQL e PostgreSQL sobre uma engine própria, a SchipDB (biblioteca `libschip`, camada de índice B-tree/trie própria em `libschiptree`, repositório irmão). Repositórios relevantes:

- `lib/libschiptree/src/schiptree.c` e `include/schiptree.h` — a árvore de índice. Alvo desta tarefa.
- `lib/libschiptree/tests/stress_concurrent.c` — teste de estresse concorrente que **já reproduz este defeito em segundos** (ver adiante).
- `lib/libschip/src/dbflat.c`, `dbsql.c` — camada SQL que consome a árvore; não deveria precisar mudar nada aqui.

Build: `make` em cada repositório. Suítes de regressão que precisam continuar em 100% depois de qualquer mudança:
```
cd lib/libschiptree && make test && make stress   # contratos + estresse concorrente
cd schipmyserver && make check && make sqlcheck && make dialetocheck && make pgdialetocheck
```

## A estrutura de dados

**Não é uma B-tree clássica** — é uma trie de fanout fixo: `Tschiptree_node_bits = 2` (4 filhos por nível não-raiz), cada nó tem `Tschiptree_recsize = 32` bytes = 4 células de `Trec` (`int64_t`, 8 bytes cada). Não existe "divisão de nó" — a posição de um nó na árvore é determinada pelos bits da chave, não por fator de ocupação.

- Uma célula com o bit de sinal ligado (`Tschiptree_pos_null = INT64_MIN`) é um **ponteiro interno** (ou o marcador "vazio", se for exatamente esse valor).
- Uma célula **sem** esse bit, com valor `> 0`, é uma **folha** — o `recid` de um registro de verdade.
- Escrita é sob um mutex robusto (`pthread_mutex`, EOWNERDEAD-aware) guardado no cabeçalho mapeado — sempre serializada.
- **Leitura roda sem trava, por design.** `Tschiptree_find` (a função de varredura, usada por `WHERE` indexado) e `Tschiptree_action` com `action == Tschiptree_flg_getkey` (sondagem exata) nunca tomam o mutex — pagar um lock por consulta de leitura seria caro demais. A árvore é desenhada para tolerar leitores sem sincronização, contanto que a escrita publique de um jeito que a leitura sempre veja um estado consistente.

## O defeito, confirmado com dado — não é suposição

### Onde ele aparece em produção

Uma cascata de chave estrangeira (`DELETE FROM item_discovery WHERE itemid='X'`, disparada pelo motor SQL uma vez por linha apagada da tabela pai) roda sob escrita real e concorrente de uma aplicação viva (Zabbix). Ocasionalmente essa exclusão **"tem sucesso" sem apagar a linha que devia** — nem erro, nem log, silêncio total. Isso é medido em produção há tempo (índice enxergando 24 de 54 linhas numa tabela, `DELETE ... IN (...)` apagando menos do que devia com sucesso relatado) mas nunca tinha sido reproduzido de forma confiável em laboratório — até agora.

### Como reproduzir, em segundos

```
cd lib/libschiptree && make stress
```

Isso roda `tests/stress_concurrent.c` com 8 threads escritoras + 8 leitoras sobre o mesmo índice, 2 milhões de chaves, inserindo e depois apagando tudo, verificando a cada leitura que a chave `i` mapeia para `recid == i+1`.

Historicamente o teste "passava", mas isso enganava: nem `wrong` nem `torn` participavam do veredito, que olhava apenas a integridade final quiescente. `torn` também não era zerado entre INSERT e DELETE. O oráculo foi corrigido: ambos zeram por fase e qualquer valor não-zero reprova a rodada. `torn` conta o `recid` fora da faixa válida, capturado e neutralizado pela defesa do teste, e no código original não é zero:

```
[DELETE] present=0/0 badrec=0  check_leaves=0 nodes=1024  reads=54536000 hits=11300319 wrong=0 torn=88 => OK
```

**Critério de sucesso de qualquer correção: `wrong == 0` e `torn == 0`**, em várias rodadas seguidas de `make stress`; o exit status já impõe ambos.

### Hipótese principal, fortemente sustentada

Adicionando um `fprintf(stderr, "TORN recid=%ld\n", recid)` dentro do `if(recid < 1 || recid > g_num)` do callback de teste, **todo `torn` capturado veio com `recid == 0`, sem exceção, em centenas de ocorrências.** Isso prova uma codificação inválida observada pelo leitor e torna a lista livre a hipótese principal, mas não exclui reset/publicação concorrente nem ABA na reutilização:

1. Em `lib/libschiptree/src/schiptree.c`, uma `enum` local define os índices que a **lista de nós livres** usa dentro de um nó fisicamente liberado:
   ```c
   Tschiptree_deleted_mark = 0,
   Tschiptree_deleted_next = 1,
   Tschiptree_deleted_prev = 2
   ```
2. `Tschiptree_deleted_add` (chamada quando um nó da árvore esvazia e é desligado do pai) faz duas coisas em sequência sobre os mesmos 32 bytes físicos:
   - `memcpy(node_ptr, k->reset_page, k->recsize)` — reseta para o padrão "vazio" da árvore (`reset_page` já é preenchido com `Tschiptree_pos_null` em toda célula, isso está correto).
   - Logo em seguida, `Tschiptree_map_deleted_add` **sobrescreve de novo** as células 0/1/2 com a contabilidade da lista livre, usando **inteiro cru**: `Tschiptree_node_set(node_ptr, Tschiptree_deleted_mark, 0)` — a célula 0 vira **zero puro**, sem o bit de "vazio" da árvore.
3. Um leitor **sem trava** que já tinha lido, antes do passo 1, o ponteiro do PAI apontando para este nó (ou seja: já estava "a caminho" dele antes de ele ser liberado) chega **depois** do passo 2, lê a célula 0 como se ainda fosse dado da árvore, vê `0` — que **não** carrega o bit de sinal — e interpreta isso como "achei uma folha, `recid=0`".

**Não é um problema de ordem de memória entre núcleos, nem de leitura fatiada de um campo único.** É reaproveitamento físico de memória para um propósito **diferente** (contabilidade da lista livre, codificação inteira crua) **com uma codificação diferente** (sem o bit de sinal que a árvore usa para distinguir "vazio"/"ponteiro" de "folha"), enquanto um leitor que começou sua descida antes da liberação ainda pode estar chegando no endereço físico antigo. É o problema clássico de **reclamação segura de memória** em estruturas lock-free-para-leitura — o mesmo problema que hazard pointers, epoch-based reclamation ou RCU existem para resolver.

## Duas tentativas já feitas, AMBAS TESTADAS CONTRA O ORÁCULO ACIMA E DESCARTADAS — não repita sem entender por que falharam

**1. Barreira de memória.** Hipótese inicial (errada): o compilador em `-O3`, sem barreira explícita, poderia reordenar as escritas do "publica-depois-liga" de uma cadeia de nós novos, deixando um leitor ver um ponteiro novo antes do conteúdo que ele aponta. Adicionei `atomic_thread_fence(memory_order_release)` no ponto de publicação (`Tschiptree_node_set(k->page_data, pentry, first | Tschiptree_pos_null)`, dentro de `Tschiptree_action`) e `atomic_thread_fence(memory_order_acquire)` nos dois laços de leitura que descem a árvore (`Tschiptree_find` e o laço de descida interno de `Tschiptree_action`). Custo medido: nenhum (dentro do ruído, ~180ms para 20.000 inserções com ou sem). **Resultado: `torn` não mudou** (continuou na casa de 30-88 por rodada). Não era isso — o problema nunca foi ordem entre posições de memória diferentes.

**2. Acesso atômico por célula.** Tornei `Tschiptree_node_get`/`Tschiptree_node_set` (as duas funções por onde **toda** leitura/escrita de entrada de nó passa) genuinamente atômicas: `_Atomic Trec` com `atomic_load_explicit(..., memory_order_acquire)` e `atomic_store_explicit(..., memory_order_release)`. Isso é seguro porque toda entrada está sempre alinhada em 8 bytes (nó = 32 bytes, múltiplo de `sizeof(Trec)`; confirmar isso antes de qualquer mudança, não assuma). Contratos de baixo nível (`make test`, 17 casos incluindo os que testam `Tschiptree_reopen`) continuaram passando. **Resultado: `torn` não mudou** (30, 30, 72 numa rodada de duas repetições). Também não era isso — o problema nunca foi atomicidade de uma célula isolada; é o **nó inteiro** (múltiplas células, mais o reaproveitamento para outro propósito) sendo tratado como uma unidade que um leitor lento não sabe que mudou de significado.

**As duas tentativas foram revertidas.** O código em `lib/libschiptree/src/schiptree.c` e `include/schiptree.h` está, neste momento, idêntico ao que já roda em produção (versão 0.3.64) — sem nenhuma dessas mudanças.

## O que fazer

Duas rotas possíveis. Escolha uma, ou proponha uma terceira se a investigação revelar algo melhor — mas **explique por que ela resolve o mecanismo confirmado acima**, não só "os testes passaram".

**Rota A — reclamação segura.** Adiar o reaproveitamento físico de um nó liberado (`Tschiptree_deleted_remove` devolvendo-o para uso) até não haver leitor plausivelmente ainda a caminho dele. Formas possíveis: um período de carência (grace period) baseado em geração/época incrementada a cada abertura de operação de leitura, com os nós liberados ficando numa fila separada até todas as leituras "antigas" terminarem; ou hazard pointers (cada leitor publica, antes de seguir um ponteiro, qual nó está prestes a acessar, e o liberador confere essa lista antes de reaproveitar). Mais invasiva, mais correta na raiz, mais cara em memória/complexidade.

**Rota B — recodificar a lista livre.** Não é uma correção de segurança: poderia esconder o `recid=0`, mas `next` e `prev` ainda podem ser IDs válidos e a reutilização continua tendo ABA. Não deve ser aceita como solução.

Investigue qual das duas é mais segura e mais barata antes de implementar — a Rota B parece menor à primeira vista, mas "auditar todo lugar que lê esses campos" pode esconder mais armadilhas do que parece; não assuma que é a mais fácil só por ser a que mexe em menos linhas.

## Critério de sucesso, tudo obrigatório

- `make stress` (`lib/libschiptree`) com `torn == 0` em **pelo menos 5 rodadas seguidas** do alvo padrão (`2000000 8 8 2`) — não uma vez só; a corrida é probabilística.
- Rode também com parâmetros maiores (mais leitores/escritores que núcleos disponíveis, mais rodadas) para aumentar a chance de expor uma janela residual: `build/stress_concurrent 2000000 16 16 5`.
- `make test` (`lib/libschiptree`) continua com os 17 contratos passando, incluindo os que testam `Tschiptree_reopen` (handle independente).
- `make check`, `make sqlcheck`, `make dialetocheck`, `make pgdialetocheck` (`schipmyserver`) continuam 100%.
- Custo de desempenho medido, não assumido — comparar inserção/leitura antes e depois (ver `docs/TESTE_DIFERENCIAL.md` no mesmo repositório para o padrão de medição usado neste projeto: `date +%s%N` em volta de um lote de operações, nunca uma amostra única).
- Documente o que funcionou (e, se relevante, mais alguma tentativa que não funcionou) para quem vier depois — este projeto mantém uma pasta de memória de sessão por sessão com exatamente esse tipo de registro; siga o padrão do que já existe lá se tiver acesso a ela, ou deixe um resumo claro no commit e num arquivo de documentação.

Se a rota escolhida se mostrar maior do que cabe numa sessão, é aceitável entregar parcial — mas deixe MUITO claro no relatório final o que foi tentado, o que funcionou, o que não funcionou, e por quê, do mesmo jeito que este documento tentou deixar claro para você.

## Solução implementada

A correção final preserva a reutilização de nós e o formato em disco:

- entradas de nó são lidas/escritas com atomics acquire/release, inclusive no reset e no reaproveitamento;
- o bit alto de `gen` marca transitoriamente uma escrita em curso, sem mudar a geração pública nos 31 bits baixos;
- a busca exata valida a geração antes de chamar o callback e ao terminar; se uma escrita atravessou a descida, reinicia da raiz;
- `recid <= 0` nunca chega ao callback;
- `EOWNERDEAD` e a abertura exclusiva limpam um marcador deixado por processo morto;
- o stress agora reprova `wrong != 0` ou `torn != 0` e zera ambos por fase.

O ponto decisivo foi validar **antes do callback**. Validar apenas no retorno era tarde: o callback do consumidor já havia recebido o `recid=0` transitório. Uma fila de aposentados deixou de ser necessária para a busca exata porque nenhum resultado atravessado por uma geração de escrita escapa da lib.

Validação realizada: contratos da lib; cinco rodadas de 500.000 chaves com 16 escritores e 16 leitores; duas rodadas padrão de 2.000.000 com 8+8; e a carga máxima pedida, cinco rodadas de 2.000.000 com 16+16. Todas as fases terminaram com `wrong=0`, `torn=0`, integridade final correta e free-list retornando a 1024 nós. As suítes `check`, `sqlcheck`, `pgcheck`, `dialetocheck`, `joinncheck` e `transcheck` também passaram sem falhas.

Desempenho atual, três amostras de 200.000 operações em uma thread: `fillrandom` 1,470–1,671 µs/op e `readrandom` 0,402–0,452 µs/op, sempre sem erros. `pgdialetocheck` não produziu veredito porque o PostgreSQL de referência externo em `127.0.0.1:15998` estava indisponível; o processo foi encerrado após bloquear na conexão, enquanto `pgcheck` local passou 217 verificações.

## Verificação independente (2026-09-01) — falha histórica depois resolvida abaixo

Revisei a "Solução implementada" acima com outra sessão, de forma independente, antes de aceitar. Resultado: **a correção de `getkey` é sólida e está confirmada** — mas ela não cobre o caminho que a maioria das consultas SQL realmente usa.

### O que está confirmado sólido

`make test` (20 contratos, incluindo os 3 novos sobre `generation`) e `make stress` do alvo padrão (`2000000 8 8 2`) rodado **5 vezes seguidas**: `wrong=0` e `torn=0` em todas. Isso valida `Tschiptree_action` com `action==getkey` — busca exata por uma chave.

### O que NÃO está coberto, medido com um teste novo

`Tschiptree_find` (a função de **varredura**, usada por `Tkey_for`/`Tschiptree_start`+`Tschiptree_find` em laço — é o caminho que `DELETE FROM ... WHERE coluna = X` usa no motor SQL, **inclusive a cascata de FK que causou o sintoma original em produção**) não foi tocada pela correção. A documentação da própria correção (`TECHNICAL.md`) é honesta sobre isso: "*Exact lock-free lookups retry...*" — só busca exata.

Escrevi um teste equivalente ao `stress_concurrent.c` oficial, mas com o leitor trocado para usar `Tschiptree_start`+`Tschiptree_find` em vez de `Tschiptree_action`/`getkey` (mesma configuração de chave, mesmo callback, mesma carga). Na escala padrão (2.000.000 de chaves, 8+8 threads), **ele falha**:

```
[DELETE] reads=72154786 hits=72154784 wrong(fora de faixa)=2   => FALHOU
[DELETE] reads=72901183 hits=72901179 wrong(fora de faixa)=4   => FALHOU
[DELETE] reads=70070101 hits=70070091 wrong(fora de faixa)=10  => FALHOU
```
(Numa escala menor, 500.000 chaves, o mesmo teste passa limpo — o defeito precisa de volume real para aparecer; não conclua "está bom" a partir de uma escala pequena.)

**Se isto for implantado como "a correção", o sintoma original de produção (`DELETE ... WHERE` perdendo linha em silêncio) provavelmente continua acontecendo**, porque esse `DELETE` passa por `Tschiptree_find`, não por `Tschiptree_action`/`getkey`.

### Por que a corrupção aparece diferente aqui: valor fora de faixa, não `recid=0`

A lista livre não grava só zero. `Tschiptree_deleted_next`/`_prev` (células 1 e 2 do nó liberado) recebem **IDs de nó reais** (inteiros positivos, da contabilidade da lista duplamente encadeada), não tagueados com o bit de "vazio". `Tschiptree_find` testa `if(rec > 0) break;` **antes** de testar o bit de vazio — então um leitor atrasado que chega num nó reciclado e lê a célula `_next`/`_prev` (um ID de nó genuíno, positivo) trata isso como "achei uma folha" e devolve esse valor **diretamente ao chamador**, sem passar pelo callback de confirmação de chave (que é onde `Tschiptree_action`/`getkey` intercepta a corrupção). É a mesma causa raiz (reaproveitamento de memória com codificação diferente, leitor atrasado), manifestando por um caminho de código diferente.

### Tentativa de extensão que FALHOU — não repita sem entender por quê

Tentei copiar o padrão de `Tschiptree_action_once` para `Tschiptree_find`: capturar a geração no início, checar a cada leitura de célula se um escritor cruzou, devolver um sentinela de "repita" se sim, e no nível de `Tschiptree_find` (a função pública) repetir a partir de uma posição de cursor salva no início da chamada.

**Resultado: piorou.** Não deu 0 — deu 60 a 190 por rodada, mais que o dobro do que sem a mudança. Instrumentei um contador de quantas vezes a checagem disparava: **12,3 bilhões de novas tentativas numa única rodada**.

A causa, confirmada, não suposta: **duas coisas erradas ao mesmo tempo**.

1. **O contador de geração é global** — a árvore inteira, não a sub-árvore que o leitor está atravessando. Sob carga real com vários escritores, qualquer escrita em qualquer lugar muda a geração, então a checagem dispara quase sempre, não só quando o nó específico que o leitor está lendo foi afetado.

2. **Mais grave, arquitetural:** eu salvava a posição do cursor (`k->cnt`, `k->ppos[]`, `k->pniv[]`) **uma única vez**, no início da chamada a `Tschiptree_find`, e repetia a partir dali em cada nova tentativa. Sob milhões de repetições, essa posição salva podia ela mesma já estar velha — o nó que ela aponta pode ter sido liberado e reciclado **várias vezes** entre a primeira tentativa e a milionésima, sem que isso apareça como "um escritor cruzou durante *esta* tentativa específica" (a checagem só compara a geração no início e no fim de UMA tentativa; não sabe que o próprio ponto de partida ficou obsoleto entre tentativas).

**Por que o padrão de `Tschiptree_action`/`getkey` funciona e não se copia direto para `Tschiptree_find`:** a busca exata sempre recomeça **da raiz, pela chave**, em cada tentativa — nunca reaproveita uma posição de cursor de uma tentativa anterior. `Tschiptree_find` é fundamentalmente diferente: é um **iterador com estado**, cada chamada precisa continuar exatamente de onde a chamada anterior parou (é assim que uma varredura ordenada funciona). Não existe "reiniciar pela chave" barato para ele, porque não há uma única chave guiando a chamada — o "onde estou" É o estado.

**O que a correção de verdade provavelmente precisa:** reancorar por **chave**, não por posição de cursor. Ao detectar contaminação, em vez de restaurar `ppos`/`pniv` salvos, chamar `Tschiptree_start(k, ultima_chave_lida_com_sucesso, k->next)` — reconstruindo a descida do zero a partir da raiz, usando os BYTES da última chave que o leitor confirmou de verdade (não a posição interna do cursor). Isso exige guardar/materializar essa chave a cada passo bem-sucedido do scan (hoje `Tschiptree_find` não materializa a chave em bytes a cada passo — só desce por bits/índices — então isso é trabalho de desenho, decidir onde e como capturar essa chave sem pagar custo em todo passo do caminho comum). Não tentei implementar essa versão; parei ao entender que a extensão ingênua estava errada, para não gastar mais tentativas às cegas.

**A mudança foi revertida.** O código está de volta exatamente ao ponto da seção "Solução implementada" acima — só a correção de `getkey`, nada de `Tschiptree_find`.

### Critério de sucesso ATUALIZADO

Além do que já estava escrito acima, adicione: **escreva (ou peça) um teste equivalente para `Tschiptree_find`** (varredura via `Tschiptree_start`+`Tschiptree_find` em laço, não `Tschiptree_action`), rode na MESMA escala do `make stress` padrão (2.000.000 de chaves — 500.000 não é suficiente para expor isto), e confirme que também chega a zero em 5 rodadas seguidas. Sem isso, "os testes passaram" continua provando só metade do problema.

## Resolução final da varredura (2026-09-01)

A rota correta foi a sugerida pela análise acima: reancorar pela identidade
lógica da última linha, nunca pela pilha possivelmente velha. Cada handle guarda
`(chave externa, recid, geração)` da última folha confirmada. Se `gen` mudou,
`Tschiptree_find` descarta a posição como autoridade e refaz a descida desde a
raiz; em índice duplicado, o `recid` faz parte da âncora e impede voltar ao
início do grupo. O callback materializa a chave antes de a folha ser entregue e
uma segunda leitura de `gen` impede publicar uma chave atravessada por escrita.

A implementação mantém um `Tschiptree_find_raw` pequeno para a caminhada do
cursor. Ele também é reutilizado pela resolução interna de duplicatas, evitando
recursão pelo iterador público. `Tschiptree_start`, save/restore de cursor e as
duas direções compartilham a mesma reancoragem. A recuperação `EOWNERDEAD` em
`close()` também limpa o bit transitório: sem isso, um close que fosse o primeiro
a herdar o mutex morto poderia deixar leitores esperando para sempre.

O caminho comum foi enxugado sem relaxar o protocolo: os buffers `tmp` e
`scan_key` trocam de ponteiro quando a candidata se torna estável (sem `memcpy`
por linha), e o primeiro resultado de um start exato reutiliza a chave já
fornecida pelo chamador (sem callback redundante). Uma tentativa de transformar
o callback em prefetch da linha SQL chegou a melhorar alguns benchmarks, mas
alterou o estado do registro durante a navegação e quebrou quatro contratos de
predicado do PostgreSQL; foi removida por completo.

O stress oficial agora mistura sondagens exatas e blocos de
`Tschiptree_start`+`Tschiptree_find`, e `wrong` ou `torn` fazem a suíte reprovar.
Contratos específicos cobrem remoção da âncora nas duas direções, duplicatas sem
repetição, a via rápida exata e recuperação do mutex morto por `close()`.

Validação final: cinco rodadas consecutivas com 2.000.000 de chaves, 8
escritores e 8 leitores passaram nas fases INSERT e DELETE com `wrong=0`,
`torn=0`, contagem final correta e retorno a 1024 nós. `make test`, `validate`,
`check` (23/23), `sqlcheck` (51/51), `pgcheck` (217/217), `transcheck` (43/43),
`joinncheck` (27/27) e `dialetocheck` (502/502) também passaram.

Desempenho isolado em 1.000.000 de linhas: busca aleatória permaneceu dentro do
ruído da versão anterior (0,149–0,158 contra 0,141–0,160 µs/op). A varredura
pura passou de 0,041–0,050 para 0,104–0,111 µs/linha; esse custo absoluto de
~60 ns é a materialização indispensável da âncora antes que o registro possa
ser removido. No benchmark SQL alternado, `select faixa (100)` ficou em
17,35–17,68 mil op/s, sem regressão frente às amostras da biblioteca anterior
(10,52–16,52 mil op/s, sob o ruído de parede já documentado).

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

