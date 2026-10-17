<!-- Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.
Documentacao proprietaria e confidencial. -->

# Fleet — cluster multi-master da SchipDB

13/10/2026. Substituiu o desenho anterior, já removido do código (diagnóstico
em [fleet-fase0.md](fleet-fase0.md)): ele tirava um retrato do banco inteiro
por transação, decidia cada uma numa rodada de consenso própria e disputava
uma posição global — 3,7 TPS contra 122 do Galera no ensaio de 11/10. Em
15/10 o código antigo (módulo `libfleet.so`) saiu inteiro e este passou a ser
o único Fleet: `src/fleet.c`, `SCHIPMY_FLEET`, estado em `fleet.estado`.

## Meta e referência

- Escrita aceita em **qualquer nó**; leitura local.
- Comparação cluster contra cluster com MariaDB + Galera 4.23, 3 nós, mesma
  divisão de núcleos (a e b no subspace com 3 núcleos cada, c no schip). Meta
  ≥ 2× o Galera. Referência medida: [fleet-fase0.md](fleet-fase0.md), seção
  "Referência de cluster".
- Desligado: custo zero (nenhum ponto de chamada ativo, como hoje).

| Galera, melhor ponto | relaxado | durável |
|---|---:|---:|
| point_select (dist) | 188.057 | — |
| read_only (dist) | 6.763 | — |
| write_only | 11.404 | 5.611 |
| read_write | 4.092 | 1.789 |

O nó isolado já faz mais que isso (relaxado write_only 26.335; durável com o
log de refazer 19.960). O que o cluster pode perder é o que custa o protocolo.

## Modelo (o do Galera, com ordem por líder)

1. A transação roda LOCAL, com as travas de linha da escrita paralela.
2. No COMMIT o nó monta o **writeset lógico**: por linha alterada, a operação
   (insert/update/delete), a identidade lógica (valor da chave primária,
   velho e novo) e a imagem nova (sem recid, com o conteúdo de texto longo);
   mais as **chaves de certificação** (hash de tabela + chave primária e
   únicas, velhas e novas) e `depende` = última posição global já aplicada
   no nó. As travas seguem seguras.
3. O writeset vai ao **líder**, que dá a posição global (ordem total) e
   distribui em **lotes** a todos. Lote confirmado = maioria recebeu.
4. Cada nó **certifica** cada writeset na ordem global, de forma
   determinística (todos chegam ao mesmo resultado): conflito se alguma chave
   foi escrita por writeset aceito com posição em (`depende`, posição).
5. Na origem: aceito → commit local e OK; rejeitado → rollback e 1213 (o
   mesmo código do Galera). Nos outros: aceito → **aplicação** nativa pela
   chave primária, na ordem global.
6. Aplicação que esbarra em trava de transação local: a local perderia na
   certificação de qualquer forma — se já foi enviada, espera; se ainda não,
   é **abortada à força** (BF abort, como no Galera) e o cliente recebe 1213.
7. DDL: ordem total isolada (TOI) — vai como texto na ordem global e cada nó
   o executa naquela posição, com o que veio antes já aplicado.

Leitura em outro nó pode ver o estado de alguns lotes atrás (como o Galera
com `wsrep_sync_wait=0`). Leitura causal (esperar a posição) fica para depois.

## Peças e processos

| Peça | Onde | Reuso |
|---|---|---|
| captura do writeset | libschip, a partir do desfazer (mesma fonte do log de refazer) | `Tdb_undo`, `Tkey_encode`, `Tvarlen` |
| aplicação nativa | libschip: localizar pela chave, gravar imagem + texto longo | `Tflat_readkey`, `Tdb_write/rewrite/delete` |
| agente Fleet | processo filho do supervisor: rede, líder/seguidor, certificação, aplicação | `fleetnet` (TLS 1.3, certificados fixados) |
| fila worker → agente | memória compartilhada + eventfd; conexão estacionada como no commit durável | `Srv_st_durav`, despertar por eventfd |
| certificação | índice em memória chave → última posição, podado abaixo do menor `depende` | novo (o `fleetcert` persiste em árvore: pesado no caminho quente) |

Tabela sem chave primária ou única não replica (o commit é recusado com erro
claro) — o Galera também exige PK para funcionar direito.

## Etapas

| Etapa | Entrega | Verificação |
|---|---|---|
| M1 | writeset lógico: captura e aplicação na libschip | aplicar em outra raiz e comparar tabela a tabela, com texto longo, delete, PK alterada |
| M2 | agente + líder fixo + lotes + certificação + resposta na origem; 3 nós locais | escrita concorrente nos 3, conteúdo idêntico no fim, conflito vira 1213 |
| M3 | BF abort, DDL em ordem total, AUTO_INCREMENT com passo/deslocamento por nó | testes de concorrência com aplicador; DDL durante carga |
| M4 | implantação no subspace + schip; sysbench distribuído contra o Galera | matriz relaxado/durável, invariantes |
| F2 | troca de líder (eleição por termo), entrada de nó (cópia + catch-up pelo log), durabilidade por maioria, controle de fluxo | injeção de falhas com processos reais (`test/fleet_falha_check.sh`) |

M1-M4 rodam com membros fixos e sem queda de nó: são o caminho de
desempenho e correção do caso normal, que é onde o desenho anterior falhou. F2 é
indispensável antes de produção.

## Estado

**M1 — pronta (13/10/2026).** `libschip/src/dbwriteset.c`: `Tdb_writeset`,
`Tdb_writeset_aplica`, `Tdb_writeset_chaves`. `make writesetcheck`
(`WS_TX=3000`): transações aleatórias num banco, writeset aplicado em outro,
tabelas idênticas byte a byte (texto longo, troca de PK, delete, insert+delete
na mesma transação, chave composta, ROLLBACK), índices = varredura, chaves de
certificação separando linhas distintas, tabela sem chave recusada.
Armadilhas do motor: toda tabela tem chave única implícita no `recid` (local
do nó, nunca identifica linha entre nós); `DbErro` devolve o que o tratador
instalado devolve; `Tvarlen_readat_buf` conta o tamanho sem o NUL.

**M2 e M4 — funcionando entre schip e subspace (13/10/2026).** Agente
`src/fleet.c` (um processo por nó), integração no servidor (COMMIT explícito
estaciona até a decisão), `scripts/fleet_no.sh` (a e b no subspace, c no
schip; agentes nos IPs reais, MySQL de teste só na VPN), `scripts/fleet_compara.sh`
(MD5 das tabelas nos três nós), `test/fleet_local_check.sh` (3 nós locais;
`ATRASO=1` sobe um nó com carga em curso; diagnóstico com `PILHA=1`). Em
todas as rodadas os três nós terminaram idênticos.

Correções que os testes forçaram: reenvio de lote perdido (frames se perdem
na partida e em queda de conexão) com retenção no líder até todos
confirmarem; contrapressão no fleetnet (derrubava a conexão com buffer TLS
acima de 128 KB); recid da origem no INSERT aplicado; trava de valor da
chave antes de localizar a linha; agente no protocolo de tabela suja (um
DISTINCT relia linha recém-apagada); aplicação em grupo (um fsync por grupo
de até 256 writesets); controle de fluxo (líder segura a ordem com um nó mais
de 2.000 posições atrás na aplicação); **BF abort** (aplicação esbarrando em
transação local sem decisão a desfaz — sem isso o controle de fluxo e as
travas locais formavam um impasse e o cluster parava). 12 workers por nó: com
3, o COMMIT esperando o cluster segurava o worker (conexões do mesmo worker
são seriais) e o teto era ~7.400 TPS.

Galera remedido na mesma rede (gcomm nos IPs reais, com TLS):
`build/fleet-bench/fase0-galera2/`. Fleet: `build/fleet-bench/fleet-resf1/`
(relaxado, antes do BF/grupo/fluxo) e `fleet-resf3/` (durável).

| relaxado, TPS | Fleet | Galera | |
|---|---:|---:|---|
| point_select 64 thr, um nó | 166.413 | 82.681 | 2,0× |
| point_select 32 thr, dist | 233.608 | 181.033 | 1,3× |
| read_only 32 thr, um nó | 4.310 | 3.410 | 1,26× |
| read_only 32 thr, dist | 4.752 | 6.645 | 0,72× |
| write_only 1 thr, um nó | 4.286 | 800 | 5,4× |
| write_only 8 thr, um nó | 12.280 | 8.089 | 1,5× |
| write_only 32 thr, dist | 15.707 | 11.815 | 1,33× |
| read_write 32 thr, um nó | 2.188 | 2.377 | 0,92× |
| read_write 32 thr, dist | 3.416 | 4.160 | 0,82× |

| durável, TPS | Fleet | Galera |
|---|---:|---:|
| write_only 64 thr, um nó | 3.836 | 5.343 |
| read_write 32 thr, um nó | 1.872 | 1.084 |
| write_only 32 thr, dist | 755 | 844 |
| read_write 64 thr, dist | 552 | 1.394 |

Onde perde e por quê: leitura distribuída — o nó do schip divide núcleos com
a produção e cada consulta do cliente no subspace paga a ida e volta até lá
(read_only no nó c: 1.939 com cliente remoto, 3.247 com cliente local);
durável distribuído — os nós a e b dividem o disco lento do subspace (2,8 ms
por fsync) e o controle de fluxo segura o cluster no ritmo dele; conexões do
mesmo worker seguem seriais (fase B da escrita paralela).

**M3 — pronta (13/10/2026, só nos 3 nós locais; ainda não implantada).**
`AUTO=1 DDL=1 sh test/fleet_local_check.sh` (também com `ATRASO=1`).

- *Autocommit replicado.* Antes, escrita sem `BEGIN` gravava só no nó local
  (divergência calada). Agora vira transação do servidor (`fleet_auto`); no
  fim do comando o writeset vai ao agente e a resposta fica **retida**
  (`Srv_st_fleet`, fora do epoll, como o commit agrupado) até a decisão:
  aceito confirma e manda o OK guardado, conflito desfaz e manda 1213. O
  pacote não é reexecutado. Em lote multi-instrução a espera é síncrona (a
  instrução seguinte depende desta). Erro, prazo de trava vencido e impasse
  desfazem a transação implícita.
- *Reexecução no BF abort (replay, como no Galera).* O BF desfazia e
  respondia 1213 a uma transação cujo writeset **já estava no cluster**,
  supondo que ela perderia a certificação; mas a trava disputada nem sempre é
  chave certificada (dois INSERTs de notas diferentes), o cluster a aceitava
  e só o nó de origem ficava sem ela. Agora o worker marca o ticket na memória
  compartilhada (`Fleet_replay_marca`) **antes** de desfazer qualquer coisa; o
  agente, ao chegar na posição dela em ordem, aplica o writeset ele mesmo e
  responde `FLEET_APLICADO` (depois de publicar `aplicada`). Só então o cliente
  recebe o OK. ~60 reexecuções por rodada do teste.
- *AUTO_INCREMENT por nó.* `Tsql_auto_passo`/`Tsql_auto_desloc` na libschip
  (fórmula do MySQL); no Fleet, passo = nós e deslocamento = nó+1, e
  `SHOW VARIABLES` mostra os valores reais. INSERTs simultâneos nos três nós
  não disputam mais o mesmo id.
- *DDL em ordem total (TOI).* O worker não executa a DDL: manda
  `FDL1`+sql_mode+texto ao agente e retém a resposta. Na certificação ela é
  sempre aceita e vira **barreira**: writeset com `depende` anterior a ela foi
  montado sobre o esquema antigo e recebe 1213. O agente de **cada** nó (o da
  origem inclusive) a executa sozinha na posição dela, pelo mesmo
  `Srv_sql_run` do cliente numa conexão sintética; a origem recebe
  `FLEET_APLICADO` ou `FLEET_DDL_ERRO` com o erro (que é o mesmo do nó sozinho).
  Limites: só no protocolo MySQL; `CREATE/DROP DATABASE` e DDL em transação
  com escrita (commit implícito) ainda não replicam; a barreira é por
  cluster, não por tabela.

**F2 — troca de líder e volta de nó (13/10/2026, 3 nós locais).**
`FALHA=<0|1|2> [VOLTA=1] sh test/fleet_falha_check.sh`: `kill -9` em um nó
no meio da carga; os dois que ficam seguem confirmando, terminam idênticos, a
soma se conserva e **nenhuma nota cujo cliente recebeu OK falta** (inclusive
as do morto). Com `VOLTA=1` o morto volta por cópia e os três terminam
idênticos com carga nos três. Passa para os três nós (o líder inclusive).

- *Vida dos pares.* Último quadro de cada par; morto após 1,5 s. Controle de
  fluxo só com os vivos (antes um nó caído parava o cluster). Retenção do log:
  o líder guarda até o mais lento de todos, mas um morto segura no máximo
  `FLEET_RETEM` (2M) posições atrás do vivo mais lento; seguidor guarda as
  últimas 100 mil (pode virar líder). A compactação agora libera os `ws`
  (vazavam).
- *Eleição (Raft).* Termo em todo quadro (`T` avisa líder velho). Seguidor sem
  ouvir o líder por 1 s + sorteio candidata-se (`V`/`v`); voto exige log tão
  atualizado (termo da última entrada, depois posição); quem ouviu o líder há
  pouco nega voto **sem adotar o termo** (nó isolado que volta não derruba o
  líder). Lote não mistura termos; cada entrada guarda o termo de quem a criou.
  O líder novo põe um NOP do seu termo e só conta maioria a partir dele
  (figura 8 do Raft). Ao adotar um líder, o seguidor **não** corta o log
  (ver "Revisão de 15/10"): só conflito por posição e termo substitui.
  Cada voto conta uma vez por par (`votantes`).
- *Writesets pendentes.* A origem guarda o que enviou até a decisão e reenvia
  ao líder novo; o líder recém-eleito descarta o que já está no log pelo par
  (origem, ticket). Tickets vêm de um gerador em memória compartilhada semeado
  pelo relógio: um nó reiniciado repetia tickets e o líder os descartava como
  duplicata (cliente esperando para sempre).
- *Entrada própria sem quem espere* (worker que desistiu, nó que voltou):
  o agente a aplica como remota — ninguém mais a confirmaria.
- *Parada limpa e volta.* O supervisor para os workers primeiro (eles esperam
  as decisões) e depois o agente, que esvazia a aplicação e grava
  `fleet.estado` (posição, termo, barreira de DDL, a tabela de certificação
  — sem ela a certificação do nó que volta não seria determinista —, o commit
  conhecido e a **cauda** recebida além do aplicado, que pode já estar na
  maioria). O voto fica em `fleet.voto`, gravado com fsync antes de sair e
  nunca consumido (ver "Segunda revisão"). Na volta o
  estado é consumido e o nó entra como seguidor; sem líder conhecido, pergunta
  a todos (`A`) e o líder responde `C`. Quem **caiu** acha só o marcador
  `fleet.membro`: recusa entrar (posição desconhecida) e pede cópia.
- *Cópia (SST).* Hoje operacional: um doador para limpo, o diretório dele (com
  o estado) é copiado para o nó que entra — **preservando o `fleet.voto` do
  próprio nó** — e os dois sobem. Com 3 nós e um
  morto, o cluster fica sem maioria durante a cópia.

**No cluster real (13/10, pacote `0.5.16~fase0.18` extraído em
`/opt/fleet-fase0/pkg18`, nada instalado):** `scripts/fleet_falha_real.sh` —
sysbench `write_only` 32 threads em b e c, `kill -9` no líder (a) aos 20 s:
12 mil TPS → 0 em 21 s, 1.986 em 22 s, 0 em 23 s, 11 mil em 24 s (cerca de
3 s sem confirmar: detecção 1,2-1,9 s + eleição + reenvio dos pendentes); o
sysbench não abortou (709 mil transações) e b e c terminaram idênticos. Volta
de a por cópia de b parado limpo (`fleet.estado` de 4,5 MB, quase tudo
tabela de certificação), carga nos três (16.289 TPS) e os três idênticos.
Desempenho sem regressão: `write_only` um nó 8 threads com semente nova,
pacote 17 11.177-11.605 contra 18 11.014-11.279 TPS; CPU do servidor por
transação 31 µs (17) contra 28-29 µs (18). `read_write` distribuído caiu de
3.398 (resf1) para ~2.000 já no pacote 17 — veio com BF/grupo/fluxo ou com o
ambiente, não com a F2; a investigar.
`KillMode=mixed` na unit (`packaging/systemd/schipmyserverd.service`) e no
`fleet_no.sh`: com o padrão o systemd mandava SIGTERM ao grupo todo e o agente
gravava o estado antes de os workers confirmarem.

Limites que ficam: cópia não bloqueante (doador continuando membro), log
durável (queda de todos os nós ao mesmo tempo perde o que não foi aplicado),
reenvio duplicado de writeset mais velho que a retenção do líder.

**Leitura: dois desperdícios no motor (13/10 noite).** A queda do
`read_write` distribuído (3.398 → ~2.000) era do caminho de rede do cliente
até o schip: a porta MySQL de teste só existe na VPN, que hoje tem 0,68 ms de
RTT (IP real: 0,28 ms) — e o Galera, medido em seguida pelo mesmo caminho,
fazia 3.296. Isolando por nó e por tipo de consulta (CPU do servidor por
transação no nó b, `perf` com pilha DWARF), `ORDER BY` e `DISTINCT` sobre 100
linhas custavam 200-250 µs a mais que a faixa simples:
- `Tsql_sort_row` (e `Tsql_join_sort_row`) reservavam as 32 chaves de
  `SQL_MAX_ORDER`, cada uma com texto embutido de 256 bytes — ~9,5 KB por
  linha; 100 linhas moviam ~1 MB entre `realloc`, `memset` e o `qsort`
  (45% da CPU do `ORDER BY c`). Agora as chaves ficam no fim da struct e o
  vetor usa passo de só `norderby` chaves.
- A chave do `DISTINCT` fazia `Tbuf_new`/`Tbuf_close` e `Tbuf_printf` por
  linha; agora um buffer reaproveitado e montagem à mão.
Local: `ORDER BY` 4.738 → 10.000 TPS, `DISTINCT` 3.752 → 7.576. `sqlcheck`
851/851, `dialetocheck` 0 faltas/0 divergências, `observiumquerycheck` 176/176,
semi-junção ok.

| distribuído, mesmo caminho, em seguida | Galera | Fleet antes | Fleet agora |
|---|---:|---:|---:|
| read_write 8 thr | 3.243 | 1.882 | 2.494 (0,77×) |
| read_write 32 thr | 4.231 | 3.036 | 4.131 (0,98×) |
| read_only 32 thr | 6.795 | 4.510 | 8.314 (1,22×) |
| write_only 32 thr | 11.660 | 16.273 | 16.007 (1,37×) |

Atenção: as portas 3460 e 3440 do schip estão ABERTAS para a internet
(testado de fora); os servidores de teste continuam só na VPN/loopback.

**Escrita relaxada: chamadas de sistema por instrução (13/10 noite).** Perfil
inclusivo dos workers no `write_only` (perf DWARF no subspace):
`Srv_dbslot_refresh` + `Srv_database_exists` custavam ~12% (lstat + statx +
pread da geração do esquema A CADA instrução). Agora: a geração do esquema é
lida por `mmap` do `.schema.gen` (libschip `dbschema_gen.c`; o mapa é por
descritor e desfeito antes do close); e com o `flock` compartilhado do banco
mantido desde a última verificação, o banco não pode ter sido apagado nem
recriado (`DROP DATABASE` exige o exclusivo) — só a geração importa. Também:
o cache de FK guardava UMA tabela (o sysbench alterna 8: `stat` por
instrução) — agora o estado do arquivo é por banco/geração/segundo; o CHECK
fazia `snprintf`+`stat` por LINHA gravada — agora por geração/segundo; o
`AUTO_INCREMENT` abria e fechava o `.seq` por INSERT — agora descritor em
cache (invalidado pela geração; reaberto depois de `fork`, porque `flock` é
por descrição de arquivo). Mudança de FK/CHECK em outro processo aparece em até 1 s
(o `stat` do segundo seguinte — a semântica de antes); o ROLLBACK que
restaura arquivo de catálogo faz a geração andar (sem isso o cache do próprio
processo ficava com a restrição desfeita — achado pelo `sqlcheck`). Fazer a
geração andar no COMMIT de toda transação que gravou catálogo foi tentado e
desfeito: disparava nos commits internos de um `ALTER` em curso e os workers
reabriam o banco com o catálogo pela metade (2 em 5 rodadas do teste do Fleet
com DDL; 0 em 5 sem).
Escrita: um nó 8 thr ~11.100 → 12.848-13.223; distribuído 32 thr ~16.200 →
17.839-17.914 (1,54× o Galera).

**Durável: segmentos do log reciclados.** Medido no disco do subspace:
`fdatasync` depois de sobrescrever blocos já escritos 0,54 ms; depois de
append (o arquivo cresce, o journal desce junto) 1,29 ms. O log de refazer
agora reserva a posição de cada entrada por contador atômico em `redo.ctl`
(`pos[]`, controle v2) e grava com `pwrite`; o checkpoint guarda o segmento
processado como `redo.livre.<n>` (até 2) e o reaproveita no giro seguinte;
cada entrada leva o número do segmento + 1 (entrada de um uso anterior do
arquivo não casa). A reciclagem nunca atravessa reinício (a recuperação, com a
trava exclusiva, apaga os livres — senão um livre voltaria com o MESMO número
e as entradas velhas passariam por válidas); queda com o controle v1 ainda
reaplica o formato antigo. `redo_log_check` normal e `CKPT=200000` passam,
`REDO=off` continua falhando (controle), parada limpa não deixa segmento.

| durável, 32 thr, Galera medido em seguida | Galera | Fleet antes | Fleet agora |
|---|---:|---:|---:|
| write_only um nó | 5.160 | 3.974-6.253 | 7.661 (1,48×) |
| write_only distribuído | 5.113 | 2.516-2.788 | 4.802 (0,94×) |
| read_write distribuído | 3.959 | 1.212-1.557 | 2.146 (0,54×) |

**Durável, segunda rodada (13/10 noite).**
- Segmento novo sem livre para reciclar agora é PRÉ-ALOCADO com zeros de
  verdade pela thread do checkpoint antes de publicar (`fallocate` deixaria
  extents "não escritos" e convertê-los é metadado a cada entrada); o primeiro
  segmento, criado vazio pelo primeiro escritor, gira cedo (4 MB).
- Checkpoint preguiçoso (`SCHIP_REDO_SEGS`, padrão 8, como o `max_wal_size`
  do PostgreSQL): segmentos de 64 MB giram, mas só o excesso sobre 8 é
  processado e reciclado; com escrita parcial no log (`quebrado`) processa
  todos. A/B alternado (`write_only` durável distribuído): 1 segmento 3.910 e
  4.788, 8 segmentos 5.345 e 4.059 — dentro da oscilação; mantido por
  desenho, ganho não comprovado. Segmento de 1 GB só serve com pré-alocação
  (sem ela o teste inteiro rodava num arquivo crescendo: 2.216 TPS).
- Disco do subspace: Samsung 980 (NVMe de consumo, sem proteção de energia)
  em RAID1 md — cada fsync esvazia o cache dos dois; schip: Micron 5300 (SSD
  com proteção), fsync 0,13-0,22 ms.
- Custo do commit durável por transação, um cliente (`read_write`, mesma
  base, relaxado → durável): Galera 1,92 → 2,99 ms (+1,07); Fleet no LÍDER
  1,03 → 1,45 ms (+0,4); Fleet num SEGUIDOR do subspace 1,09 → 2,9-3,4 ms
  (+2); seguidor c (schip, pela VPN) 21,4 → 22,8 ms (+1,4). Linha do tempo
  (strace, mesmo relógio): decisão em 0,8 ms, `fdatasync` 0,85 ms, e o agente
  do líder aplicando o mesmo writeset com o próprio `fdatasync` ao mesmo tempo
  no mesmo disco (a e b dividem o RAID).
- Sob carga, agentes em dia (nada recebido sem certificar, nada certificado
  sem aplicar, fila do líder vazia): o limite do `read_write` durável está
  nos workers — uma transação por worker e por banco (as conexões do mesmo
  worker não se sobrepõem, e seus commits não se juntam no mesmo fsync). É a
  fase B da escrita paralela.
- Ainda por instrução: `pread` do `mysql/sets/generation.auth` (geração do
  catálogo de contas) — mesmo remédio do `.schema.gen` (mmap).

**Durável: o que NÃO resolveu e o que sobra (13/10 noite).**
- Distribuição de conexões: o ouvinte compartilhado com `EPOLLEXCLUSIVE` +
  rodízio já põe no máximo UMA conexão de cliente por worker (conferido em
  `/proc/<pid>/net/tcp` no nó a, 32 clientes, 32 workers). A serialização
  por worker não limita este teste.
- Ordem das respostas do commit agrupado: desligada só para medir (inseguro),
  `read_write` durável distribuído 2.129/2.113 com ordem contra 2.183/2.084 sem
  — não é o gargalo (experimento desfeito).
- `O_DIRECT` no log (entradas alinhadas ao `statx DIOALIGN` do segmento, 512
  bytes): o `fdatasync` caiu de 0,67 para 0,46 ms mas a escrita direta passou a
  custar 0,34 ms (antes 0,007) — 0,80 contra 0,68 ms por commit; desfeito.
  (Galera sob a mesma carga: `pwrite` 0,12 ms, `fdatasync` 0,38 ms, ~957
  flushes/s no nó a.)
- Volume escrito no subspace (nós a+b, `vmstat`), `read_write` durável
  distribuído 32 thr: Galera 18,7 MB/s a 3.955 TPS (4,7 KB/transação), Fleet
  26,2 MB/s a 2.177 TPS (12 KB/transação, 2,6×). Fontes: páginas das tabelas
  (arquivos mapeados; o kernel as desce a cada ~30 s — o InnoDB as segura no
  buffer pool pela janela do log), o log de refazer de cada nó (commits
  próprios E aplicados) e a pré-alocação de segmentos novos (os testes partem
  sempre de base nova e nunca chegam ao regime de reciclagem do checkpoint
  preguiçoso). É trabalho de motor de armazenamento: gestão das páginas sujas
  (adiar/agrupar a descida das páginas das tabelas para a janela do log).

**Durável: o gargalo era o agente, não as páginas (14/10).**
- Medição em regime aquecido (`/proc/diskstats` + `/proc/vmstat`, nós a+b):
  40 MB/s escritos, ~todo cache de páginas; o journal é desprezível. As
  tabelas desciam muito mais que o prazo de 30 s do kernel explicaria porque
  o COMMIT sincronizava toda tabela marcada suja que ele NÃO tocou (sujeira de
  rollback e da liberação adiada de slot) — `strace -k`: `Srv_trans_end` →
  `fdatasync` em dados e índices. Agora o commit coberto pelo log pula essas
  tabelas (lista livre e contagem a recuperação refaz; o rollback registra no
  log as imagens restauradas, sem fsync próprio — `test/redo_rollback_check.sh`,
  que falha sem esse registro). Volume 40 → 28 MB/s; o resto é o kernel
  regravando cada arquivo inteiro a cada ~30 s (prazo por inode) — custo fixo
  do `mmap`, não por transação. Mas o TPS NÃO mudou: o volume não era o gargalo.
- O gargalo: o agente fazia o `fdatasync` do commit da APLICAÇÃO dentro do
  próprio laço (`strace -w -c`: 18% do tempo no líder, 37% num seguidor) e
  nesse tempo não confirmava, não processava o índice de commit nem entregava
  decisões. Agora o commit da aplicação é adiado (`Tdb_sync_adiar`) e os
  descritores vão a uma thread do agente que junta os pedidos; a parada limpa
  espera ela esvaziar antes de gravar o estado.
- Dois travamentos antigos do durável, achados com o retrato novo dos workers
  (SIGUSR2 → estado de cada conexão no stderr): (1) num lote multi-instrução, a
  instrução anterior confirmava (fsync pendente) e a última, retida pelo
  cluster, perdia a retenção — o laço testava o fsync antes; (2) idem com a
  instrução seguinte esbarrando numa trava — o pacote não estacionava. Agora a
  ordem é retenção do Fleet → estacionamento → fsync, e a conclusão do fsync
  não mexe em conexão retida ou estacionada. Também: a espera síncrona do lote
  atende BF a cada volta (a transação que espera vira reexecução).

| pareado, 12 workers | Galera | Fleet |
|---|---:|---:|
| durável write_only um nó 32 thr | 4.846 | 9.442 (1,95×) |
| durável write_only distribuído 32 thr | 5.765 | 11.902 (2,06×) |
| durável read_write distribuído 32 thr | 4.008 | 3.167 (0,79×) |
| relaxado read_write distribuído 8 thr | 2.977 | 2.532 (0,85×) |
| relaxado read_write distribuído 32 thr | 3.668 | 4.630 (1,26×) |
| relaxado read_only distribuído 32 thr | 6.687 | 8.795 (1,32×) |
| relaxado write_only distribuído 32 thr | 12.183 | 18.065 (1,48×) |

**read_write: o 0,79× era oscilação; CPU por instrução e um defeito de junção (14/10 tarde).**
- O `read_write` durável distribuído a 0,79× não se repetiu: o mesmo script,
  em seguida, deu 4.458 contra 4.015 do Galera (1,11×). Medindo com um
  sysbench por nó: durável ≈ relaxado (~4.400-4.500).
- Mesma carga por nó, os dois com 3 núcleos por nó (`taskset`): Galera 4,96
  núcleos (a+b) a 3.946 TPS = 1,26 ms de CPU por transação do cluster; Fleet
  4,50 a 4.440 = 1,01 ms. Os dois batem no teto da máquina (subspace 81%
  ocupado, com o cliente). Teto da espera de leitura por tabela suja,
  medido desligando-a (inseguro, só para medir): +17% (5.300). Sem MVCC, o
  `read_write` aqui fica perto de 1,3×; o resto é CPU por instrução.
- Chamadas de sistema por instrução cortadas (nó a, `strace -c` sob carga):
  `kill(pid,0)`+`getpid` da prova de vida do dono da transação — a palavra
  guarda a marca do PRÓPRIO supervisor no modo concorrente (Tdb_trans_foreign)
  e o BEGIN testava cada transação ativa (Tlk_begin, agora um slot rotativo
  por BEGIN): 386 mil de cada em 8 s → 0; `fstat`+`pread` do
  `generation.auth` vazio (o atalho por mmap exigia 8 bytes; agora estende
  com zeros = geração 0); leitura antecipada do socket (cabeçalho e corpo num
  `read`, só após autenticação e sem TLS; bytes guardados contam em
  Srv_io_pending); despertar direcionado (worker só com leitura parada só é
  acordado quando uma tabela que ela aguarda foi limpa; o agente agora avisa
  ao terminar de aplicar — antes dependia do commit de algum worker); e o
  `epoll_ctl(MOD)` que só reafirmava `EPOLLIN`. CPU por transação 1,01 →
  0,90-0,95 ms.
- DEFEITO antigo (pkg16 já tinha): junção da tabela com ela mesma logo depois
  de outro worker crescer a tabela devolvia 0 linhas (ou SIGSEGV). O clone do
  alias (`sql_file_clone`) dividia `map` com o original, cada um com seu
  `mapped_size`; o primeiro a crescer fazia `mremap(MAYMOVE)` e o outro ficava
  com o endereço desmapeado. Agora o clone mapeia o arquivo por conta própria
  (MAP_SHARED). Achado pelo `authcheck` intermitente ("statement longo
  cancelado": o produto cartesiano "terminava" em 0,86 ms com zero linhas).
  `test/juncao_crescida_check.sh`: 12/24 sem a correção, 24/24 com.

| pareado, 12 workers (14/10 tarde) | Galera | Fleet |
|---|---:|---:|
| durável write_only um nó 32 thr | 4.870 | 9.883 (2,03×) |
| durável write_only distribuído 32 thr | 5.359 | 13.312 (2,48×) |
| durável read_write distribuído 32 thr | 4.003 | 4.451 (1,11×) |
| relaxado read_write distribuído 8 thr | 3.381 | 4.154 (1,23×) |
| relaxado read_write distribuído 32 thr | 4.273 | 5.170 (1,21×) |
| relaxado read_only distribuído 32 thr | 6.728 | 8.840 (1,31×) |
| relaxado write_only distribuído 32 thr | 11.860 | 17.947 (1,51×) |

**CPU por instrução no caminho do SELECT (14/10 noite).**
- Perfil do nó a sob `read_only` por nó: `sql_exec_select` 37% inclusivo;
  envio da resposta (TCP local, kernel) ~20% e `epoll_wait` ~6% — iguais
  para o Galera, um `write` por instrução, nenhum `read` perdido.
- Cortes (todos com o mesmo resultado, conferidos pelas suítes):
  CHAR emitido por cópia direta em `sql_emit_row` (era `Tvar_char` com
  `snprintf("%-*s")` e depois aparar — a coluna `c` CHAR(120) de toda linha
  do sysbench); o próprio `Tvar_char` sem `snprintf` (2 milhões de casos
  conferidos contra o snprintf, inclusive o retorno); comparação de texto
  PAD SPACE numa passada só (eram dois `strlen` por comparação, no qsort do
  ORDER BY); `sql_parse_cond` sem zerar os 16 KB de `native_in` (lido sempre
  até `nnative_in`); SELECT sem agregado sem zerar os 39 KB do acumulador;
  classificador de leitura do servidor com memória por texto (chave: texto,
  banco, protocolo, dialeto, geração do esquema e das ROTINAS — função do
  usuário veta; `test/leitura_tabela_check.sh` agora roda tudo duas vezes e
  tem o caso da função criada depois, que falha sem a geração das rotinas);
  `Srv_word` com pré-filtro pela primeira letra; uma busca `redcap_` guarda
  as duas reescritas do REDCap (eram três `strcasestr` por instrução).
- A/B alternado de CPU por transação (3 rodadas, durável, 12 workers):
  read_only 0,535 → 0,466 ms (−12,9%), read_write 0,927 → 0,858 (−7,4%).
- `make fuzzcheck`: 1 divergência de dado (caso 47) e 11 só de ordem —
  idênticas no build anterior (pkg18), não vêm destas mudanças.

| pareado, 12 workers (pkg22, 14/10 noite) | Galera | Fleet |
|---|---:|---:|
| durável write_only um nó 32 thr | 5.106 | 10.115 (1,98×) |
| durável write_only distribuído 32 thr | 5.814 | 13.519 (2,33×) |
| durável read_write distribuído 32 thr (após 2× write_only) | 3.992 | 3.494 (0,88×) |
| durável read_write distribuído 32 thr (base nova, A/B) | — | 5.224-5.263 (pkg18: 4.823-4.865) |
| relaxado read_write distribuído 8 thr | 3.279 | 4.000 (1,22×) |
| relaxado read_write distribuído 32 thr | 4.257 | 5.721 (1,34×) |
| relaxado read_only distribuído 32 thr | 6.634 | 9.277 (1,40×) |
| relaxado write_only distribuído 32 thr | 11.666 | 19.318 (1,66×) |

**read_write DURÁVEL logo após write_only pesado (achado: é o disco, ver abaixo).** Base nova ~5.250;
logo depois de 2× write_only (≈800 mil DELETE+INSERT): 3.494, 3.685, 5.060,
5.090, 4.162 — de −3% a −33%, variável. No relaxado o mesmo roteiro cai só 3%
(5.688 → 5.528); o disco escreve MENOS nesse trecho (não é descida de páginas
sujas: `Dirty` igual) e o `fdatasync` médio fica igual (0,44-0,47 ms, sob
strace o efeito não apareceu). O log fica com 9 segmentos (acima do limite
do checkpoint preguiçoso, 8); a rodada lenta teve uma rotação no meio, a
rápida também — correlação fraca. O Galera não sofre no mesmo roteiro. É o
que derruba o ponto do pareado (que roda rw depois dos wo).

**Teste do log consertado.** `derruba KILL` em `test/redo_log_check.sh`
mandava KILL aos workers antes do supervisor; o supervisor via um worker
morrer e REFAZIA outro, que ficava órfão com a porta (achado: um worker de
uma bateria anterior escutando na 3621 com o diretório apagado). A rodada
seguinte conversava com ele, o CREATE DATABASE falhava e o controle REDO=off
"passava" sem rodar. Agora o supervisor é congelado (SIGSTOP) antes, como em
redo_rollback_check e fleet_falha_check.

**A queda do durável após write_only é do DISCO (15/10).**
- Amostra a cada 2 s (TPS, CPU, iowait, % ocupado de cada NVMe do md2 e do
  schip) em 4 rodadas de 2× write_only + read_write: as 3 lentas (3.454,
  3.993, 3.994) têm os dois NVMe DESEQUILIBRADOS — um a 90-97% ocupado, o
  outro a 20-40%, iowait 9-20%, quedas a ~1.500 TPS quando um satura; a
  rápida (5.163) tem os dois juntos em ~75%. CPU e schip iguais. Não é
  térmico (30 °C, zero minuto acima do limite de aviso).
- Volume gravado no md2 em 2× write_only: Fleet 6,1 GB (983 mil transações,
  6,1 KB/transação somando a e b; 5,6 GB escrita explícita = log), Galera 1,8
  GB (345 mil, 5,1 KB/transação). Por transação o custo é parecido; o Fleet
  grava 3,4× mais porque faz 2,85× mais transações.
- Prova: o GALERA, depois do MESMO volume (6× write_only), cai de 3.989 para
  2.470 no read_write (−38%) com o mesmo desequilíbrio dos discos.
- Recuperação: 90 s parado e o read_write do Fleet volta a 4.981-5.184, sem
  desequilíbrio (3 de 3).
- Os SSDs (Samsung 980 1 TB, de consumo, sem DRAM) já gravaram 184 TB cada em
  ~1.500 h ligados (12% de desgaste) — boa parte desta campanha de testes.
- `scripts/fase0_cluster.sh` ganhou `PAUSA_S` (pausa antes de cada ponto,
  os dois sistemas iguais); o pareado durável passa a usar 90 s.

| pareado durável com PAUSA_S=90 (pkg22, 15/10) | Galera | Fleet |
|---|---:|---:|
| write_only um nó 32 thr | 5.200 | 10.081 (1,94×) |
| write_only distribuído 32 thr | 5.548 | 13.465 (2,43×) |
| read_write distribuído 32 thr | 4.137 | 5.150 (1,24×) |

**Leitura sem espera, etapa 1 (15/10).**
- Antes: leitura de tabela com transação alheia aberta (bit `sujo` de outro
  worker) esperava a transação inteira — e o bit também protegia a ESTRUTURA
  (árvore e páginas mapeadas): o escritor só esperava os leitores na primeira
  escrita da tabela.
- Agora há um terceiro mapa, `escrevendo`: vale só durante cada instrução de
  escrita e durante COMMIT/ROLLBACK (`Srv_escreve_tudo`, porque o desfazer
  roda com o aviso do motor desligado e o COMMIT solta as travas antes de
  devolver slots). O motor avisa de novo a cada instrução (`Tdb_touch_rearma`)
  e o escritor espera `lendo` esvaziar a cada uma (cede a CPU antes de dormir:
  a leitura simples dura dezenas de µs).
- Leitura simples (uma tabela, sem parênteses/junção/UNION — o classificador
  marca `lsimples`) de tabela só `suja`, entre instruções de outro worker,
  entra sem esperar: o motor (`sql_exec_select`, gancho `Tsql_vigia_set`)
  aceita só busca por igualdade em chave única com a linha sem trava alheia
  (`Tdb_linha_alheia` → `Tlk_linha_alheia`). Linha com trava ou chave não
  achada (apagada ou trocada por transação aberta): conflito passageiro;
  outro acesso (faixa, varredura): conflito de plano, e a memória do
  classificador para de tentar aquele texto. Conflito: nada sai, a saída é
  descartada (marca de `c->net`/`seq`) e a MESMA instrução espera como antes
  (`vigia_negado`; a reexecução não conta de novo nos limites da conta).
  Continuam estritos: `escrevendo` alheio, sujo do agente do Fleet, DDL (bit
  do banco), outra conexão do mesmo worker (o mesmo `Tdb` e a mesma
  transação) e dono fora do pool.
- No Fleet a espera da certificação (`Srv_fleet_commit`) vem antes do
  `Srv_escreve_tudo`: durante ela os leitores entram.
- `test/leitura_sem_espera_check.sh`: linha livre responde na hora; linha
  alterada/apagada/inserida/com chave trocada, faixa e varredura esperam;
  a própria transação vê o que mudou; carga com 3 escritores (a e b da mesma
  linha em duas instruções, DELETE+INSERT da mesma chave, 20% de ROLLBACK) e
  4 leitores: ~50 mil leituras, nenhuma errada. Com a checagem de trava
  desligada o mesmo teste acusa 28 mil leituras erradas e soma final errada.
- Desempenho (sysbench read_write durável, por nó, 3 rodadas alternadas):
  total −2,6% — nó c (clientes remotos, transações mais longas) +20%, a e b
  −5%: o escritor espera os leitores a cada instrução e no COMMIT. O ganho é
  de comportamento: transação longa segurada pela aplicação não trava mais a
  leitura pontual das outras linhas. Mantida por isso (decisão do usuário).

**Instalação (14/10).** 0.5.16~fase0.19 (libschip + schipmyserver) instalada em
schip e subspace, a partir da fase0.15: Fleet v1 removido, cortes de CPU do
SELECT, correção da junção da tabela com ela mesma depois de crescer em outro
worker, leitura sem espera. Antes de instalar: leitura sem espera e Fleet
local durável rodados com o binário e a lib tirados do pacote. No subspace os
serviços que usam o motor foram parados e religados; o Zabbix teve erros só na
janela da troca. O observium segue na 0.5.15. Os pacotes fase0.15 ficaram nos
dois hosts para voltar.

**Revisão de 15/10 (cinco achados no commit `086fa4a`, todos procediam).**
`make fleetprotocheck` (`test/fleet_protocolo.c`) chama as funções reais de
`fleet.c` com quadros montados, sem rede; P2, P3 e P4 falham no código
anterior. P1 e P3 também estão em `test/fleet_local_check.sh`.

- *P1 — escrita feita por SELECT não replicava.* Função armazenada com
  INSERT chamada por `SELECT f()`, `SET @x = f()` (avaliado em `myintro.c`) ou
  `EXECUTE` gravava só no nó local. Agora, com o Fleet ligado, toda instrução
  que não é sabidamente só de leitura abre a transação implícita
  (`Srv_fleet_escreve` lista as exceções: SHOW, USE, BEGIN/COMMIT, SET sem
  função…), e o SET com função a abre antes de `myintro`. Como rede de
  segurança, `Tdb_exige_transacao` faz a libschip recusar escrita em tabela de
  usuário fora de transação durante o despacho (DDL ficam de fora: vão por TOI).
- *P2 — troca de líder cortava entrada já confirmada.* `Fleet_adota` truncava
  o log acima do commit que o seguidor conhecia; a entrada podia estar na
  maioria (commit ainda não anunciado) e o líder novo, por ter votado nela,
  não a reenviaria. Agora vale a regra do Raft: `Fleet_guarda` só substitui
  quando a mesma posição chega com **outro termo** (e nunca o já
  certificado); mesma posição e termo é reenvio. O seguidor só certifica até
  `casada` — o trecho que comprovadamente coincide com o líder corrente —, e
  `A`/`R` usam `casada`.
- *P3 — writeset grande estourava o buffer do lote.* O primeiro item do lote
  pulava a checagem de tamanho; um writeset perto de 1 MiB passava de
  `FLEET_LOTE` (heap-buffer-overflow). Limite `FLEET_WS_MAX` (1 MiB − 4,1 KB,
  `_Static_assert` contra `FLEET_LOTE`): o servidor desfaz a transação e
  responde "transacao grande demais para o cluster"; o agente recusa o que
  passar do limite em vez de montar o lote.
- *P4 — voto repetido elegia.* Cada `v` incrementava o contador; um par que
  repete a resposta (reconexão) contava duas vezes. Agora é um mapa de bits
  por termo.
- *P5 — `APLICADO` da reexecução saía antes do fdatasync.* No modo durável a
  resposta à reexecução espera a geração de sincronização que cobre a posição
  (`Fleet_aguarda`, gerações `pedida`/`feita` da thread de sync). O
  confirmado-em-memória do resto (ACK de maioria antes do fsync dos
  seguidores) é o mesmo contrato do Galera e ficou como está.
- *Achado ao validar: reabertura no meio da DDL.* `AUTO=1 DDL=1` falhava às
  vezes (≈1 em 6, mais com a máquina carregada) com "falha ao recarregar banco
  'fl'" (`Tdb_err_noopen`): o worker reabria o banco enquanto o agente aplicava
  uma DDL em outro processo, com o catálogo citando um arquivo que ainda não
  existia ou já tinha saído. A janela é anterior à revisão; as correções só
  mudaram o tempo. `Srv_dbslot_refresh` agora tenta de novo por até ~0,7 s
  enquanto o banco existe, e a mensagem final leva o código e o errno (o
  texto da libschip vai só ao syslog). Sob duas séries simultâneas: 12/12
  limpas (antes, 3 falhas em 8).

**Instalação (14/10 noite).** 0.5.16~fase0.20 (libschip + schipmyserver) em
schip e subspace, por cima da fase0.19: as correções da revisão e a nova
tentativa de reabertura. Antes de instalar: Fleet local durável com AUTO e DDL
e leitura sem espera rodados com o binário e a lib tirados do pacote. No
subspace os serviços que usam o motor foram parados e religados (janela de
15 s). O observium segue na 0.5.15; os pacotes fase0.19 ficaram nos dois hosts
para voltar.

**Segunda revisão (14/10 noite, quatro achados sobre a fase0.20, todos
procediam).** Testes: `make fleetprotocheck` (estado e voto),
`test/fleet_local_check.sh` (troca de valores únicos) e
`test/fleet_divergente_check.sh` (novo); os três falham na fase0.20.

- *Troca de valores UNIQUE divergia depois de um COMMIT bem-sucedido.* O
  writeset leva o estado final de cada linha; trocar `v` de duas linhas (10↔20
  via 30) chegava como "1 vira 20" e "2 vira 10", e nenhuma ordem de
  regravação passa pelo índice único — os seguidores paravam com os valores
  velhos. `Tdb_writeset_aplica` agora aplica em duas fases: saem as linhas
  apagadas e as que mudam de chave única; depois entram as novas e as que
  mudaram, e as demais são regravadas no lugar. O estado final da origem é
  único e o que ficou de fora não mudou, então a segunda fase não colide. A
  linha que muda de chave troca de recid no seguidor (o recid é local; tabela
  com Pt/Lt não replica). Cobertos: troca, rotação de três, chave primária
  trocada e reusada, apagar e reinserir a mesma chave.
- *Nó com aplicação parada seguia atendendo.* A falha de aplicação só parava o
  avanço (e tentava de novo a cada volta do laço); o nó continuava aceitando
  escrita, que o cluster confirmava, e o cluster terminava com três estados.
  Agora a divergência é permanente (`Fleet_mem->divergente`): os workers
  recusam toda instrução com 1047/08S01 (PG 57P03), menos SHOW; o agente
  recusa writeset novo daquele nó; a parada não grava estado e a volta exige
  cópia. O nó segue no consenso (o log não diverge, só os dados).
- *A parada limpa esquecia a cauda do log.* O estado guardava só o aplicado; o
  que o nó tinha recebido além dele (e podia estar na maioria) sumia na volta
  — o mesmo erro corrigido em `Fleet_adota`, por outro caminho. O estado agora
  leva a cauda (termo, origem, ticket, writeset) e o commit conhecido; na volta
  ela entra sem estar casada com o líder (`casada` = aplicado).
- *O voto era esquecido na volta.* `fleet.voto` (nó, termo, voto) é gravado com
  fsync e rename **antes** de o voto sair e antes de pedir votos; falhando a
  gravação, o nó não vota. O arquivo leva o número do nó: numa cópia sem o
  arquivo do próprio nó (ou com o do doador) o nó se abstém — não vota nem se
  candidata — até seguir um líder, e a abstenção também vai ao arquivo.
  Limite: se o arquivo do próprio nó se perde, um termo acima do líder atual
  visto antes da perda não é recuperável; por isso a cópia o preserva.

**Instalação (14/10, 22h20).** 0.5.16~fase0.21 em schip e subspace, por cima
da fase0.20: as correções da segunda revisão. Antes de instalar, com o binário
e a lib tirados do pacote: nó divergente, Fleet local durável com AUTO e DDL,
queda e volta do líder no durável e leitura sem espera. No subspace, janela de
15 s com os serviços que usam o motor parados e religados. O observium segue
na 0.5.15; os pacotes fase0.20 ficaram nos dois hosts para voltar.

**Terceiro achado (14/10 noite, sobre a fase0.21): `SET` com função
dessincronizava o protocolo.** No nó divergente, `SET @got = fence_side()`
(função que escreve) recebia OK e a instrução seguinte falhava com "Packet
sequence number wrong". O `SET` com função é avaliado pelo `myintro`, fora do
`Srv_sql_run`: a transação implícita abria, o OK já ficava montado
(`fleet_auto_pronta`), o agente recusava o writeset e a recusa acrescentava um
ERR depois do OK — duas respostas para uma instrução. Valia para qualquer
recusa desse caminho, inclusive conflito de certificação (1213). Agora a recusa
descarta a resposta montada (volta à marca e à sequência, como no `INSERT …
RETURNING`), e no nó divergente o `SET` com função é recusado com 1047 antes de
rodar a função. `SELECT 1` e consultas a variáveis, que não tocam dado,
continuam respondendo. Coberto em `test/fleet_divergente_check.sh`.


**Instalação (14/10, 22h55).** 0.5.16~fase0.22 em schip e subspace: a correção
do `SET` com função (uma resposta só). Mesmo procedimento da fase0.21; janela
de 15 s no subspace. Os pacotes fase0.21 ficaram nos dois hosts para voltar.

**Observium (14/10, 23h04).** Também na fase0.22, vindo da 0.5.15 (pula
tudo desde 29/09: log de refazer, commit agrupado, escritores paralelos,
leitura sem espera). Janela de 49 s entre ciclos do poller, com backup a frio
dos dados antes. Mesmas contagens antes e depois; poller manual e o ciclo
agendado (29 devices) sem erro de banco. Os três hosts na mesma versão.
