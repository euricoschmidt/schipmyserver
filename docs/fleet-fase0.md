<!-- Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.
Documentacao proprietaria e confidencial. -->

# Fleet — fase 0: linha de base honesta (12/10/2026)

Objetivo: saber, antes de qualquer código de cluster, quanto o schip standalone
entrega contra o MariaDB standalone sob a carga padrão da indústria (sysbench).
Um cluster não passa da concorrência que um nó sozinho sustenta.

## Método

- Host `subspace` (i7-9700, 8 núcleos, 62 GB, NVMe RAID), kernel 6.12.107.
- Instâncias isoladas (`systemd-run`, sem CPUQuota), uma de cada vez:
  - `fase0-schip`: schipmyserver **0.5.16~fase0.1** (pacote instalado), `-w 6`,
    núcleos 0-5, dados em `/opt/fleet-fase0/schip-data`.
  - `fase0-maria`: MariaDB 11.8.6, núcleos 0-5, buffer pool 4 GB, sem binlog,
    **READ COMMITTED** (o nível que o schip oferece).
- Cliente sysbench 1.0.20 nos núcleos 6-7, protocolo preparado (`ps-mode=auto`).
- 8 tabelas × 100.000 linhas. Cada ponto: 5 s de aquecimento descartado + 30 s.
- CPU do servidor: `cpu.stat` do cgroup da unit (soma todos os workers).
- Perfis: **relaxado** (schip `SCHIPMY_SYNC_ON_COMMIT=0` × MariaDB
  `innodb_flush_log_at_trx_commit=2`) e **durável** (`=1` × `=1`).
- Roteiros: `scripts/fase0_matriz.sh` (referência interna) e
  `scripts/fase0_sysbench.sh` (referência interna). Dados brutos:
  `build/fleet-bench/fase0-res1/resultado.csv`.
- **Pausa entre pontos (desde 15/10):** os dois NVMe do subspace são Samsung
  980 de consumo em RAID1 e degradam depois de escrita sustentada (~6 GB): um
  fica ~95% ocupado e o `fdatasync` espera por ele. Um ponto durável medido
  logo depois de um `write_only` pesado mede o disco — o Galera cai 38% com o
  mesmo volume. `scripts/fase0_cluster.sh` aceita `PAUSA_S` (pausa antes de
  cada ponto, igual para os dois sistemas); o pareado durável usa 90 s, que
  bastaram para o disco voltar (3 de 3 rodadas sem desequilíbrio). Detalhes em
  [fleet.md](fleet.md).

## Resultado (TPS; MariaDB entre parênteses)

| Perfil relaxado | 1 thread | 8 threads | 32 threads | 64 threads |
|---|---:|---:|---:|---:|
| point_select | **34.172** (27.585) | **215.757** (157.574) | **263.588** (173.284) | **249.199** (167.625) |
| read_only | **1.215** (1.073) | 174 (**6.400**) | 152 (**6.643**) | 153 (**6.445**) |
| write_only | **5.019** (3.780) | 532 (**11.812**) | 607 (**22.271**) | 491 (**19.972**) |
| read_write | **957** (442) | 144 (**1.332**) | 123 (**4.006**) | 142 (**1.508**) |

| Perfil durável | 1 thread | 8 threads | 32 threads | 64 threads |
|---|---:|---:|---:|---:|
| write_only | 128 (**783**) | 86 (**7.750**) | 39 (**21.610**) | 48 (**24.376**) |
| read_write | 50 (**209**) | 49 (**1.717**) | 46 (**5.002**) | 40 (**2.220**) |

CPU por consulta no point_select: schip 0,023 ms, MariaDB 0,034 ms.

**Leitura:** sozinho, o schip vence tudo (1,1× a 2,2×) e gasta ~30% menos CPU.
Com transações concorrentes ele cai para 2-13% do MariaDB **com o servidor
ocioso** (≈23 s de CPU em 30 s somando 6 núcleos), e a CPU por transação sobe
de 0,7 ms para 4,5-6 ms: a espera também consome CPU. Com fsync por commit, o
schip não agrupa commits (128 TPS com 1 thread, 7,8 ms por commit).

### Depois do núcleo da transação (0.5.16~fase0.3)

Mesma referência MariaDB; dados em `build/fleet-bench/fase0-res2/`.

| schip, relaxado | 1 thread | 8 threads | 32 threads | 64 threads |
|---|---:|---:|---:|---:|
| read_only | 1.181 | **912** (era 174) | **936** (152) | **985** (153) |
| write_only | 5.045 | **3.896** (532) | **3.859** (607) | **3.765** (491) |
| read_write | 936 | **810** (144) | **837** (123) | **817** (142) |

| schip, durável | 1 thread | 8 threads | 32 threads | 64 threads |
|---|---:|---:|---:|---:|
| write_only | 181 (128) | 178 (86) | 174 (39) | 184 (48) |
| read_write | 136 (50) | 141 (49) | 142 (46) | 140 (40) |

point_select inalterado (270.231 com 32 threads). A CPU por transação voltou
a ~0,9 ms. O schip agora fica **no teto serial** em qualquer concorrência; o
que falta para alcançar o MariaDB é remover o teto (itens 2-4 abaixo).

### Depois da trava adiada (0.5.16~fase0.4)

BEGIN não toma mais a trava; a primeira instrução que não é leitura pura toma
(`SCHIPMY_TRANS_LAZY`, padrão ligado). Dados em `build/fleet-bench/fase0-res3/`.

| schip (MariaDB), relaxado | 1 thread | 8 threads | 32 threads | 64 threads |
|---|---:|---:|---:|---:|
| read_only | **1.244** (1.073) | 6.147 (6.400) | **6.931** (6.643) | 6.364 (6.445) |
| read_write | **992** (442) | **1.976** (1.332) | 1.550 (4.006) | 1.359 (1.508) |
| write_only | **5.011** (3.780) | 4.784 (11.812) | 4.457 (22.271) | 4.200 (19.972) |

| schip, durável | 1 thread | 8 threads | 32 threads | 64 threads |
|---|---:|---:|---:|---:|
| write_only | 183 (783) | 184 (7.750) | 183 (21.610) | 189 (24.376) |
| read_write | 140 (209) | 202 (1.717) | 208 (5.002) | 203 (2.220) |

read_only agora empata com o MariaDB e é limitado por CPU (5,2 de 6 núcleos):
0,85 ms de CPU por transação nos dois. O schip ganha nas consultas por chave
(0,022 contra 0,034 ms) e perde nas 4 consultas de faixa de 100 linhas
(ORDER BY, DISTINCT, SUM) — custo do motor a otimizar à parte. Escrita
concorrente segue serializada (item 4) e o perfil durável não agrupa commits
(item 3).

**Semântica:** transação com BEGIN era efetivamente serializável; agora é
READ COMMITTED real, o nível que o servidor declara. Ler, decidir e gravar com
segurança exige `SELECT ... FOR UPDATE`, como no MySQL/MariaDB.
`SCHIPMY_TRANS_LAZY=off` volta ao comportamento anterior. Teste:
`test/trava_adiada_check.sh` (17 verificações, com 1 e 4 workers).

### Commit agrupado (0.5.16~fase0.9)

O COMMIT durável solta a trava ANTES do fsync. Com outras conexões no mesmo
worker, o fsync vai para uma thread do worker que junta o lote (um
`fdatasync` por arquivo) e a resposta fica no buffer até o fsync e a ordem
dos commits anteriores (senha por commit, publicada antes de soltar a
trava). Conexão sozinha no worker sincroniza no próprio laço, sem troca de
núcleo. `SCHIPMY_GROUP_COMMIT=off` volta ao antigo. Correção junto: perder o
CAS da posse com o dono já solto dava 1105 ("não foi possível iniciar
transação") sob troca rápida de dono; agora estaciona.

| durável, TPS | 1 thread | 8 threads | 32 threads | 64 threads |
|---|---:|---:|---:|---:|
| write_only, antes (fase0.4) | 183 | 184 | 183 | 189 |
| write_only, agora | 175 | 602 | 1.225 | 1.677 |
| read_write, schip (janela limpa) | 154 | 540 | 1.127 | 1.367 |
| read_write, MariaDB (mesma janela) | 572 | 2.701 | 3.607 | 3.493 |

Antes do agrupamento, read_write durável ficava em ~200 TPS com qualquer
concorrência. Com 1 thread não há diferença (141 contra 143, três rodadas).

**Medição durável no subspace não é confiável**: noutra janela, minutos
depois, os DOIS motores caíram 3-5× ao mesmo tempo (schip 42/130/268/374,
MariaDB 110/1.956/2.364/4.122) — I/O de outros serviços no mesmo RAID.
Comparar só rodadas pareadas na mesma janela.

**Diferença estrutural que sobra:** o MariaDB confirma com UM fsync sequencial
do redo log; o schip, sem WAL, sincroniza ~8 arquivos de dado e índice por
transação (agrupados por lote). Fechar isso pede WAL (conflita com o `mmap`,
decisão já tomada) ou durabilidade por réplica no cluster — o modelo do
Galera, que confirma com N cópias em memória sem fsync local.

### Escritores em paralelo — item 4, fase A (0.5.16~fase0.11)

Travas de linha entre workers no lugar de uma transação por banco (libschip
`dblock.c`; desenho em [escritores-paralelos.md](escritores-paralelos.md)).
Rodada pareada com o MariaDB na mesma janela; dados em
`build/fleet-bench/fase0-res8/`.

| relaxado, TPS (MariaDB) | 1 thread | 8 threads | 32 threads | 64 threads |
|---|---:|---:|---:|---:|
| point_select | **33.915** (27.533) | **216.495** (157.290) | **261.476** (171.968) | **252.707** (164.338) |
| read_only | **1.228** (1.045) | **6.443** (6.296) | **6.874** (6.502) | **6.779** (6.321) |
| write_only | **4.929** (342) | **26.843** (8.907) | **26.335** (22.104) | **24.812** (24.634) |
| read_write | **970** (589) | **4.029** (3.194) | **4.463** (3.063) | **3.986** (3.273) |

**No perfil relaxado o schip vence o MariaDB em todas as cargas e
concorrências.** write_only com 8 threads: 4.800 (fase0.9) → 26.843.

Durável na mesma rodada: schip write_only 54/135/257/377 TPS contra MariaDB
720/8.456/21.490/24.165. Não é regressão (modo concorrente ligado e desligado
dão o mesmo, com as mesmas 8 chamadas `fdatasync` por transação): o
`fdatasync` bruto no subspace mediu 1,86 ms nesta janela (≈0,7 ms na da
fase0.9). Sem WAL, o schip paga ~8 fsyncs de arquivos diferentes por commit;
o MariaDB, um sequencial. Próximo passo possível: emitir os fsyncs do lote em
paralelo (latência de um, não de oito).

### Fsyncs em paralelo (0.5.16~fase0.12)

O commit durável descia cada arquivo tocado (dado e cada índice) em série. Agora
os arquivos descem juntos por um pool de threads por processo (libschip
`dbsyncpar.c`, `Tdb_paralelo`), usado pelo `Tdb_sync` (autocommit, conexão
sozinha no worker) e pela thread de commit agrupado do servidor.
`SCHIP_SYNC_PARALELO=0` volta à série; padrão 8 threads.

Microbenchmark no subspace (8 arquivos, 1 página suja cada): série 4,2-15 ms,
threads 1,7-5,3 ms (sempre ~3× melhor), io_uring igual à série (o kernel
executa o fsync do anel em série). O flush do disco do subspace **deriva de 0,5
a 1,9 ms em minutos**: rodadas em bloco deram resultados contraditórios (a
mesma configuração em série fez 592 e 169 TPS). A medição válida alterna série
e paralelo a cada ponto, com o mesmo binário e 3 repetições
(`scripts/fase0_ab_duravel.sh`, dados em `build/fleet-bench/fase0-ab12/`):

| durável, TPS (mediana de 3) | série | paralelo | ganho |
|---|---:|---:|---:|
| write_only, 1 thread | 166 | 232 | +40% |
| write_only, 8 threads | 584 | 908 | +55% |
| write_only, 32 threads | 1.198 | 1.811 | +51% |
| read_write, 1 thread | 118 | 111 | igual (ruído) |
| read_write, 8 threads | 399 | 620 | +55% |
| read_write, 32 threads | 702 | 705 | igual (ruído; 640-967) |

Ganho real, mas o durável segue longe da referência (Galera 5.611, MariaDB
8.456 em write_only com 8 threads). O que sobra é estrutural: cada worker
sincroniza os MESMOS arquivos por conta própria (6 workers = até 6 flushes do
mesmo arquivo por lote) e a ordem entre workers faz cada resposta esperar o
lote mais lento. O próximo passo é um sincronizador único por banco, entre
workers; depois dele, só um log sequencial (WAL) reduz o número de flushes.

### Sincronizador único entre workers (0.5.16~fase0.13)

Cada worker descia os mesmos arquivos por conta própria. Regra que permite
dividir: um `fdatasync` que **começou depois** que as escritas de uma transação
terminaram cobre essas escritas, venha de qual processo vier (mmap
`MAP_SHARED`, cache de páginas único). Na memória compartilhada do pool: um
relógio de senhas e um registro por arquivo (chave exata dev+inode) com o flush
em curso e a maior senha concluída. A transação lê o relógio depois de escrever
(`t`); está coberta quando termina um flush com senha `s > t`. Por arquivo há só
um flush em curso; quem chega durante ele espera (futex) e um único processo
inicia o próximo, que cobre todos os que chegaram no intervalo. Vale para a
thread de commit agrupado, para a conexão sozinha no worker e para o autocommit:
a libschip ganhou o gancho `Tdb_fdatasync_hook`, usado pelo `Tdb_sync`.
`SCHIPMY_SYNC_COMPARTILHADO=off` desliga.

Contagem direta (perf, write_only com 8 threads): 8,0 → 6,0 `fdatasync` por
transação. A/B com o mesmo binário, alternando a cada ponto, 3 pares (5 em
read_write com 32 threads); dados em `build/fleet-bench/fase0-ab13/`:

| durável, TPS (mediana) | separado | compartilhado | ganho |
|---|---:|---:|---:|
| write_only, 1 thread | 233 | 254 | +9% |
| write_only, 8 threads | 924 | 1.218 | +32% |
| write_only, 32 threads | 1.904 | 3.002 | +58% |
| write_only, 64 threads | 1.472 | 3.051 | +107% |
| read_write, 1 thread | 109 | 173 | +59% |
| read_write, 8 threads | 611 | 1.063 | +74% |
| read_write, 32 threads | 1.806 | 2.523 | +40% |
| read_write, 64 threads | 890 | 2.228 | +150% |

Somando com os fsyncs paralelos (fase0.12), o durável saiu de write_only 584 /
read_write 399 (8 threads, série) para 1.218 / 1.063. **read_write durável já
passa o melhor ponto do Galera** (1.789, todos os clientes num nó): 2.228-2.523
com 32-64 threads. write_only durável ainda fica abaixo (3.051 contra 5.611): cada
transação precisa de ~6 arquivos distintos descidos, e o Galera/InnoDB, de um
log só. O próximo salto aqui é um log sequencial.

### Log sequencial de refazer (0.5.16~fase0.15)

O commit durável desce só um log sequencial com as imagens novas dos slots
alterados; dados e índices ficam para o kernel e para o checkpoint, e a
recuperação reaplica depois de queda. Desenho e estado em
[log-sequencial.md](log-sequencial.md). A/B com o mesmo binário
(`SCHIP_REDO=off` × ligado), alternando a cada ponto, 3 pares; dados em
`build/fleet-bench/fase0-resab8/`:

| durável, TPS (mediana) | sem log | com log | ganho |
|---|---:|---:|---:|
| write_only, 1 thread | 261 | 314 | +20% |
| write_only, 8 threads | 1.179 | 3.176 | 2,7× |
| write_only, 32 threads | 2.998 | 13.724 | 4,6× |
| write_only, 64 threads | 4.500 | 19.960 | 4,4× |
| read_write, 1 thread | 162 | 231 | +43% |
| read_write, 8 threads | 824 | 2.420 | 2,9× |
| read_write, 32 threads | 2.434 | 3.970 | 1,6× |
| read_write, 64 threads | 3.183 | 3.879 | 1,2× |

**O durável passa o Galera inteiro com folga**: write_only 19.960 contra 5.611
(3,6×), read_write 4.050 contra 1.789 (2,3×). Contra o MariaDB sozinho no
durável (res8: 8.456 / 21.490 / 24.165 com 8/32/64 threads) ainda fica atrás
com poucas threads (3.176 com 8): o lote do commit agrupado é pequeno e cada
um paga um `fdatasync` do log; o InnoDB junta mais.

Modo relaxado contra a versão instalada (fase0.13 × fase0.15, pareado,
`build/fleet-bench/fase0-resab7/`): write_only igual (26.818 × 26.807 com 8
threads; 26.285 × 26.055 com 32); read_only e read_write até 3% abaixo, na
faixa do ruído deste ambiente.

No caminho, três defeitos corrigidos (detalhes em
[escritores-paralelos.md](escritores-paralelos.md) e
[log-sequencial.md](log-sequencial.md)): espera circular de leitura entre
escritores paralelos (50 s e 1205, já na versão instalada), linha órfã no
ROLLBACK de inserção, e `f->k[j]` no `Tdb_sync` (SIGBUS no commit durável).

Correção verificada: estresse com invariantes (`test/escrita_paralela_check.sh`),
prazo de espera por linha (`test/prazo_linha_check.sh`), convivência com
processo no modo antigo sobre o mesmo banco (soma exata), integridade após
cargas pesadas (contagem = distintos = índice = varredura, CHECK TABLE OK) e a
suíte inteira de regressão.

## Causas

1. **Uma transação por banco** (palavra `.trans` com o pid do dono). O teto é
   ~1.000 TPS em read_only, qualquer que seja a concorrência — medido com
   `-w 1`: 1.127 (1 thread) → 975 (8 threads). Transação **só de leitura**
   também toma a trava no BEGIN.
2. **A transação serializada pulava entre núcleos frios.** Com `-w 6`: 1.130 →
   643 (2 threads) → 232 (8 threads). A primeira hipótese (custo do despertar
   entre workers) estava **errada**: a passagem leva ~0,5 ms mesmo sob strace e
   cada transação executa as mesmas 14 consultas (uprobe). `perf stat` por
   transação: 3,56 M instruções com 1 worker e 3,72 M com 6, mas **4,38 GHz
   contra 0,83 GHz efetivos** — o governador `powersave` (padrão do Debian em
   Intel) não sobe a frequência de um núcleo que trabalha 1/6 do tempo, e cada
   transação caía num núcleo diferente. Prova: os mesmos 6 workers presos a UM
   núcleo rendem 1.002 TPS. Correção em 0.5.16~fase0.3: o dono da transação
   roda num núcleo escolhido pelo banco (`SCHIPMY_TRANS_CPU`, padrão `auto`).
   O despertar continua acordando todos os workers que esperam (melhoria menor,
   pendente).
3. **Commit durável sem agrupamento:** cada transação sincroniza seus próprios
   arquivos; não há log de redo com group commit.
4. Em toda instrução o dono faz `pread` + `stat` do catálogo + `pread`
   (detecção de mudança de esquema), ~4 syscalls por instrução.

## Defeitos corrigidos nesta fase (0.5.16~fase0.1)

- `COM_STMT_PREPARE` de SELECT anunciava 0 colunas: o sysbench não lia o
  resultado e a instrução seguinte falhava com 2014 (*Commands out of sync*).
  Agora o prepare descreve as colunas executando com `?`=NULL sob LIMIT 0
  (`Srv_describe`, `My_stmt_descritivel`); sem condições seguras, mantém 0.
- O motor varria a tabela inteira com LIMIT 0 quando o filtro não casava
  (o limite só era conferido após a primeira linha aceita) — corrigido nos
  caminhos de tabela única e LINK (`dbsql.c`).
- Testes novos em `stmtcheck`: colunas no PREPARE_OK e duas instruções
  alternadas no padrão do sysbench.

## Defeitos achados e ainda abertos

- **CREATE TABLE concorrente em workers diferentes perde tabelas em silêncio**
  (8 criações, 5 sobrevivem; com `-w 1`, 8/8). Tarefa separada aberta.
- CREATE TABLE de tabela existente devolve 1064 em vez de 1050.

## Consequência para o Fleet

O Fleet não pode superar o Galera em carga transacional enquanto um nó
serializa todas as transações do banco: o Galera roda sobre o MVCC do InnoDB
(6.400 TPS em read_only com 8 threads, contra o teto de ~1.000 do schip).
O trabalho de cluster depende, nesta ordem, de:

1. ~~Transação serializada em núcleos frios~~ — **feito** (fase0.3): `-w 6`
   chega ao teto de `-w 1`. Resta o despertar que acorda todos os que esperam.
2. ~~Trava adiada~~ — **feito** (fase0.4): read_only empata com o MariaDB;
   read_write com 8 threads passa dele (1.976 contra 1.332).
3. ~~Commit agrupado~~ — **feito** (fase0.9): 5-9× com concorrência no
   durável. O resto da diferença é a falta de WAL (ver acima).
4. ~~Concorrência real de escritores~~ — **fase A feita** (fase0.11): travas
   de linha e de valor de chave única entre workers. Restam a fase B
   (conexões do mesmo worker em paralelo) e a C (leitor espera só a linha).

## Referência de cluster: MariaDB + Galera, 3 nós (13/10/2026)

- MariaDB 11.8.6 + Galera 4.23, SST por `mariabackup`, `wsrep_slave_threads=6`,
  READ COMMITTED, buffer pool 4 GB; roteiro
  `scripts/fase0_galera.sh` (referência interna).
- Nós: **a** e **b** no subspace (núcleos 0-2 e 3-5), **c** no schip
  (0-5), ligados pela WireGuard (RTT médio 0,68 ms). Os três escutam na
  porta 3440 em endereços próprios (b em 127.0.0.3): o sysbench gira a lista
  de hosts e a de portas separadamente, não as casa.
- Cliente nos núcleos 6-7 do subspace; **um** = todas as conexões no nó a,
  **dist** = conexões em rodízio nos três. Mesma carga e tempos da matriz
  standalone. Roteiros `scripts/fase0_galera_matriz.sh` (referência interna)
  e `scripts/fase0_cluster.sh` (referência interna); dados em
  `build/fleet-bench/fase0-galera1/`.

| relaxado, TPS um / dist | 1 thread | 8 threads | 32 threads | 64 threads |
|---|---:|---:|---:|---:|
| point_select | 25.206 / 24.794 | 82.660 / 138.997 | 81.017 / 173.460 | 79.879 / 188.057 |
| read_only | 1.060 / 973 | 3.605 / 5.838 | 3.529 / 6.624 | 3.473 / 6.763 |
| write_only | 308 / 277 | 7.519 / 7.819 | 8.700 / **11.404** | 8.459 / 10.973 |
| read_write | 327 / 215 | 2.220 / 3.071 | 2.310 / **4.092** | 2.255 / 4.038 |

| durável, TPS um / dist | 1 thread | 8 threads | 32 threads | 64 threads |
|---|---:|---:|---:|---:|
| write_only | 229 / 202 | 4.170 / 1.145 | **5.611** / 1.138 | 5.536 / 1.057 |
| read_write | 153 / 92 | 1.520 / 949 | 1.732 / 879 | **1.789** / 1.806 |

Observações:

- **Escrita distribuída gera conflito de certificação**: no dist relaxado,
  write_only perde 4.470 transações em 30 s com 32 threads (9.899 com 64);
  contadores dos nós após a rodada: ~7.000 `cert_failures` e ~9.000
  `bf_aborts` em cada nó, controle de fluxo parado 11-12% do tempo. O
  sysbench repete a transação (erro ignorado), então o TPS já é o útil.
- Leitura escala com nós (point_select 80 mil → 188 mil distribuindo), escrita
  quase não (8.700 → 11.404): cada nó aplica todas as escritas.
- Durável distribuído despenca (5.611 → 1.138): a e b dividem o mesmo disco do
  subspace, que mediu **2,8 ms** por escrita síncrona de 4 KB (`dd
  oflag=dsync`) contra 0,37 ms no schip. Os números duráveis valem para este
  hardware, não como teto do Galera.
- Cada nó do Galera tinha 3 núcleos; o standalone de cima, 6. O Fleet será
  medido na mesma divisão (2 nós no subspace com 3 núcleos cada + 1 no schip).

**Alvo do Fleet (≥ Galera, idealmente 2×), contra o melhor ponto do Galera:**

| carga (relaxado) | Galera melhor | 2× | schip standalone hoje (0.5.16~fase0.11) |
|---|---:|---:|---:|
| point_select | 188.057 | 376 mil | 261.476 (32 thr) |
| read_only | 6.763 | 13.526 | 6.874 (32 thr) |
| write_only | 11.404 | 22.808 | 26.335 (32 thr) |
| read_write | 4.092 | 8.184 | 4.463 (32 thr) |
| write_only durável | 5.611 | 11.222 | 257 (32 thr) |

Um nó schip sozinho já passa o Galera inteiro em escrita relaxada (2,3×) e
empata em leitura. Faltam: a leitura não escala sem mais nós — é o que o Fleet
dá de graça se aplicar barato; read_write precisa da fase C (leitor espera só
a linha); e o durável é o maior buraco (8 `fdatasync` por transação contra um
log sequencial).
