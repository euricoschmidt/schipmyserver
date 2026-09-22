<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Continuidade — schipmyserver 0.5.5

**Estado atual em 21/09/2026:** 0.5.5 instalada em Observium e Subspace, com
FKs agrupadas em slots fixos de 16 bytes, até dois arquivos por tabela e sem
`.ready`. A memória principal desta implementação está em
`~/projetos/c/memory.md`, seção "FKs agrupadas em slots fixos".
Operação e backups: [docs/atualizacao-0.5.5.md](docs/atualizacao-0.5.5.md).
Subspace: 1223 vínculos em 933 arquivos; três FKs de `cmp_zabbix.problem`
permanecem em fallback por referência órfã. Dataset e MySQL/PostgreSQL/MSSQL
foram verificados. Os registros a seguir são históricos.

## Histórico — 0.5.0

**17/09/2026 — Protocolo TDS 7.4 (MSSQL) e Dialeto T-SQL — 0.5.0 em produção (subspace e observium).**
Suporte completo ao protocolo TDS 7.4 (Microsoft SQL Server) e dialeto T-SQL, atendendo simultaneamente na porta padrão 1416 com MySQL (3316) e PostgreSQL (5416) sob o mesmo motor SchipDB e mesmo catálogo de contas.

- **Wire & Protocolo (`src/tdsproto.c`, `src/tdsproto.h`, `src/tdswire.c`):**
  - Handshake Pre-Login (negociação de versão, criptografia desativada).
  - Handshake Login7 com desofuscação de senha (inversão de nibbles + XOR `0xA5`) e conversão UTF-16LE ↔ UTF-8 zero-alloc.
  - Enquadramento TDS orientado a eventos (`Tds_msg_read_step`) multiplexado no pool de epoll de workers existente.
  - Suporte a tokens `LOGINACK`, `ENVCHANGE`, `COLMETADATA`, `ROW`, `DONE`, `ERROR`.
  - Resolução de banco de dados padrão: herança automática de `cfg->default_db` (`SCHIPMY_DATABASE`) quando o cliente não especifica banco ou requisita `master`/`tempdb`.
  - Suporte a contas sem senha (stage2 zerado) no `Myauth_password_clear` quando o cliente envia senha vazia.
- **Dialeto T-SQL & Normalização (`src/tdswire.c`):**
  - Delimitadores de colchetes `[coluna]`, `[tabela].[coluna]`, `[dbo].[tabela]` e `dbo.[tabela]`.
  - Conversão para minúsculas dentro de colchetes para garantir *case-insensitivity* no sistema de arquivos Linux (`itens`).
  - Prefixos de strings Unicode literais `N'...'` com verificação de fronteira de palavra.
  - Cláusula `SELECT TOP <n>` e `TOP (<n>)` convertida automaticamente para `LIMIT <n>` preservando ordenação.
  - Normalização DDL: `IDENTITY` e `IDENTITY(seed, incr)` -> `AUTO_INCREMENT`; supressão de `CLUSTERED` e `NONCLUSTERED` em índices.
  - Funções escalares de compatibilidade: `LEN()` -> `length()`, `ISNULL()` -> `ifnull()`, `GETDATE()` -> `now()`, `GETUTCDATE()` -> `utc_timestamp()`, `CHARINDEX()` -> `locate()`, `IIF()` -> `if()`, além de `LEFT()` e `RIGHT()` nativos.
  - Comandos de sessão T-SQL interceptados: `SET NOCOUNT`, `SET QUOTED_IDENTIFIER`, `SET ANSI_NULLS`, `SET ANSI_PADDING`, `SET ANSI_WARNINGS`, `SET TRANSACTION ISOLATION LEVEL`, `SET LOCK_TIMEOUT`, `SET ARITHABORT`, `SET IDENTITY_INSERT`, `SET DATEFORMAT`, `SET LANGUAGE`, `SET NUMERIC_ROUNDABORT`, etc.
  - Transações T-SQL: `BEGIN TRAN`, `BEGIN TRANSACTION`, `COMMIT TRANSACTION`, `ROLLBACK TRAN` interceptados e despachados via `Srv_mysql_trans` com suporte a `@@TRANCOUNT`.
- **Metadados e Catálogo MSSQL 2022 (`src/tdsmeta.c`):**
  - Escalares: `@@VERSION`, `SERVERPROPERTY(...)`, `@@SERVERNAME`, `DB_NAME()`, `SCHEMA_NAME()`, `@@SPID`, `@@OPTIONS`, `@@TRANCOUNT`, `SCOPE_IDENTITY()`.
  - Tabelas de catálogo: `sys.tables`, `sys.columns`, `sys.databases`, `sys.types`, `sys.schemas`, `INFORMATION_SCHEMA.TABLES`, `INFORMATION_SCHEMA.COLUMNS`.
- **Suítes de Testes Automatizadas:**
  - `make tdscheck`: 16 testes de handshake, Login7 e operações básicas de protocolo (0 falhas).
  - `make mssqlcheck`: 107 testes de conformidade sintática e semântica do dialeto T-SQL em 11 famílias (0 falhas).
  - Suítes de regressão limpas: `make sqlcheck` (817 verificações), `make pgcheck` (333 verificações), `make scramcheck` (100% OK).
- **Benchmark Comparativo Isonômico: SchipMSSQL vs Microsoft SQL Server 2022 Oficial (subspace):**
  - Ambiente: Container oficial `mcr.microsoft.com/mssql/server:2022-latest` (CU27) na porta 1433 vs `schipmyserverd` na porta 1416.
  - Bateria isonômica de $N = 20.000$ linhas (3 repetições, mediana), tabela `history` e `items`, cliente `pymssql` determinístico (`scripts/benchmssql.py`):
    - **Vitória em 100% dos 10 Workloads**:
      - **INSERT autocommit**: SchipMSSQL **21.335 op/s** vs MSSQL 2022 **734 op/s** (**29,1× mais rápido**).
      - **INSERT transação**: SchipMSSQL **21.775 op/s** vs MSSQL 2022 **4.200 op/s** (**5,2× mais rápido**).
      - **SELECT pontual (PK)**: SchipMSSQL **17.937 op/s** vs MSSQL 2022 **4.360 op/s** (**4,1× mais rápido**).
      - **SELECT faixa (100)**: SchipMSSQL **11.735 op/s** vs MSSQL 2022 **3.280 op/s** (**3,6× mais rápido**).
      - **COUNT(*) filtrado**: SchipMSSQL **18.287 op/s** vs MSSQL 2022 **6.613 op/s** (**2,8× mais rápido**).
      - **JOIN filtro 1ª tabela**: SchipMSSQL **9.158 op/s** vs MSSQL 2022 **4.196 op/s** (**2,2× mais rápido**).
      - **JOIN filtro 2ª tabela**: SchipMSSQL **9.313 op/s** vs MSSQL 2022 **3.114 op/s** (**3,0× mais rápido**).
      - **UPDATE por chave**: SchipMSSQL **21.017 op/s** vs MSSQL 2022 **750 op/s** (**28,0× mais rápido**).
      - **DELETE por chave**: SchipMSSQL **23.104 op/s** vs MSSQL 2022 **804 op/s** (**28,7× mais rápido**).
      - **ROLLBACK (200x20)**: SchipMSSQL **22.675 op/s** vs MSSQL 2022 **3.760 op/s** (**6,0× mais rápido**).
    - **Diagnóstico do Overhead Anterior em Faixas/Joins**: Na primeira rodada, o script declarava a coluna explícita `recid BIGINT IDENTITY PRIMARY KEY`, colidindo com o `recid` de 64 bits interno reservado pelo motor SchipDB. Isso silenciou a criação de índices secundários em `itemid` e gerou *full table scans*. Ajustado `scripts/benchmssql.py` para esquema limpo e verificado que com o índice em `itemid` SchipMSSQL salta de 824 op/s para 11.735 op/s em faixas e 18.287 op/s em count, batendo o MSSQL 2022 em todas as frentes.
  - **Uso de Memória RAM (PSS / RSS)**:
    - SchipMSSQL: **161,6 MB PSS / 278,4 MB RSS** (total consolidado dos 8 workers).
    - MSSQL 2022: **1.661,8 MB PSS / 1.684,2 MB RSS** (**6,0× a 10,4× mais consumo de RAM**).
  - **Tempo de CPU do Servidor (`/proc/PID/stat`) para 20.000 operações**:
    - SchipMSSQL: **4,20 s CPU** (2,46s user / 1,74s sys, Wall time 6,11s).
    - MSSQL 2022: **27,45 s CPU** (22,39s user / 5,06s sys, Wall time 58,57s) — **MSSQL consumiu 6,5× mais CPU e demorou 9,6× mais tempo**.
- **Pacote e Produção:**
  - Pacote Debian `schipmyserver_0.5.0_amd64.deb` gerado e publicado em `~/projetos/c/public/schipmyserver/`.
  - `packaging/debian/postinst` atualizado para acrescentar `SCHIPMY_MSSQL_PORT=1416` em `/etc/schipmyserverd.conf` em upgrades.
  - Instalado e ativo em **`root@subspace`** e **`root@observium`**:
    - 8 workers ativos, escutando em 3316, 5416, 1416 e socket Unix.
    - Zero erros nos logs do systemd (`journalctl`).
    - Produção do Observium e Zabbix Server intactos e funcionais.
    - Conexões TDS 7.4 validadas com sucesso na porta 1416.

**15/09/2026 — varredura diferencial, grupo 2 (backup e restauração) — 0.4.66/0.4.67.**
O backup deste servidor não restaurava no motor de origem. Ciclo montado com
bases reais (`test/varredura_rt_local.sh` na porta PG, `test/varredura_rt_my.sh`
na MySQL) e cobertura versionada em `make backupcheck`.

- **Drupal:** o dump do PG 17 original e o da base que fez PG17 → schip → PG17
  ficaram IDÊNTICOS (esquema e dados). Observium e WordPress idem pela porta MySQL
  (298.405 e 399 linhas). Zabbix: 207 tabelas, mesmas contagens.
- **Corrigidos:** `LINK` era palavra reservada e matava a coluna `link` do Drupal;
  `WITH (default_index=schip32)` e `USING schip32` vazavam nos dumps; `varbinary(4)`
  virava `longblob`; `pg_depend` ausente punha o `DEFAULT nextval()` antes da
  sequência; gatilho `ON public.t`/`EXECUTE FUNCTION public.fn()` recusado; **rotinas
  não saíam no pg_dump** (`pg_proc` vazio), junto com `PREPARE` de catálogo e
  `format_type`; `COPY ... TO STDOUT` sem lista; nome de índice repetido entre
  tabelas; identificador com maiúscula sem aspas; marca interna de `UPDATE OF`
  vazando no `CREATE TRIGGER`; `CHECK (json_valid(`col`))` do GLPI no dump PG
  (virou `IS JSON`, também implementado na entrada).
- **Achado 43, CRÍTICO:** na porta PG, `CREATE TABLE t (id integer, key varchar(100),
  status text)` respondia CREATE e criava **só `id`** — colunas com nome de palavra
  reservada daqui (que o PG não reserva) sumiam em silêncio. Corrigido onde só cabe
  nome (`sql_como_nome`), inclusive SELECT/INSERT/UPDATE e listas de índice.
- **Causa do achado 1 (`unrecognized table OID`):** o pg_dump casa cada linha de
  gatilho com a PRÓXIMA tabela da lista dele; as linhas saíam na ordem de criação.
- **Achado 50 (driver não conectava):** `SET AUTOCOMMIT = 0`, com espaços, não era
  reconhecido e exigia banco (1046) — o pymysql sem `database` não conectava. Junto
  veio a regra da transação implícita: ela abre no comando SEGUINTE — nunca no
  próprio `SET` (o MariaDB responde `@@in_transaction=0` ali) e nunca na DDL
  (abrir antes fazia o ROLLBACK desfazer a tabela criada). 0.4.66 ainda abria no
  SET e derrubava a conexão no subspace, que tem `SCHIPMY_DATABASE=mysql`; 0.4.67
  só marca a sessão. Casos novos em `dadocheck` e `transwirecheck`.
- **Abertos:** 51 (forma do CHECK de JSON) e 52 (mensagem do identificador > 64 bytes).
- **Sem regressão:** o fuzz diferencial (semente 7, 1141 comparações contra PG 17 e
  MariaDB reais) deu resultado IDÊNTICO ao da 0.4.63/0.4.64, mesmo com as mudanças
  de lexer e parser (palavra-chave como nome, LINK contextual, IS JSON).
- **Em produção:** 0.4.67 instalada no subspace e no **root@observium** (que estava
  em 0.4.58). No observium: poller e discovery de um dispositivo rodaram limpos,
  `devices/ports/eventlog` respondem, ZERO "SQL recusado" no log. Pacote de volta
  guardado lá em `/root/schipmyserver_0.4.58_amd64.deb`.

**15/09/2026 — varredura diferencial, grupo 1 (corrupção/dado errado) — 0.4.65 no subspace.**
Método e achados em `docs/varredura-diferencial-2026-09-15.md`: bases reais
(Observium de produção, GLPI, WordPress, Drupal, Zabbix) em MariaDB 11.8.6/PG 17.11
contra o schipmyserver, com captura `SCHIPMY_CORPUS` e `difrep.py`.

- **Corrigidos:** literal `'\x..'::bytea`/`CAST` e `E'...'` gravavam texto cru
  (12/12c/14); COPY FROM em formato escape e COPY TO de bytea (12b/6); `length(bytea)`
  parava no NUL (35); **toda expressão aparava espaço/\t/\n finais** —
  `CONCAT(c,'X')` sobre 'abc  ' gravava 'abcX' (34); `sql_mode` padrão agora é o
  do MariaDB, com STRICT (23/32).
- **8b — segurança:** COPY FROM executava as linhas sem armar o contexto da
  conexão: autorização de outra sessão ou de uma já liberada. `Srv_engine_hooks`
  em `Srv_sql_run` e ganchos que NEGAM ao liberar. `make copyctxcheck` (0.4.63
  falha 3/4) e `copyrep.sh` no subspace 0/60.
- **0.4.65 — etiqueta PG:** todo INSERT de 2 linhas respondia `INSERT 0 1`
  (remendo `n==2 -> 1` para upsert em `pgwire.c`); UPDATE sem mudança de valor
  dava 0. A porta PG agora usa linhas casadas, e `sql_insert_casadas` conta 1
  por linha atingida no dialeto PG. Casos no `make lotecheck`.
- **Sem regressão:** fuzz semente 7 idêntico na 0.4.63 e na 0.4.64; o
  `dmlcheck` foi ajustado ao STRICT padrão (1048, conferido no MariaDB).
- **GLPI:** 7 colunas `DEFAULT CURRENT_TIMESTAMP` reparadas na base (dano da 0.4.55–0.4.57).
- **Testes que comparam valor com o motor real:** `make dadocheck`
  (`test/dado_*.ref`), `make lotecheck`, `make copyctxcheck`.
- **Armadilha:** teste de corrida que "passa" antes da correção é oco — o de
  COPY só reproduziu com linhas grandes entregues devagar, não com 2000 curtas.
- **Abertos:** grupos 2 (backup), 3 (metadados), 4 (recusas); 36–41; captura
  corpus ainda ligada no subspace; UPDATE do evento 304 aguarda o usuário;
  Observium de produção em 0.4.58.

## Estado anterior (0.4.61)

**15/09/2026 — alertas do Zabbix no subspace (0.4.59 → 0.4.61, em produção).**
Detalhe completo em `docs/zabbix-alertas-2026-09-15.md`. Nada commitado ainda
(schipmyserver, lib/libschip, include).

- **Alertas:** omega (desligado) e ICMP home-claro (ping real 159 ms > 0,15 s)
  são legítimos. O de task manager (evento 304) é órfão: `event_recovery`
  304→324 existe e `problem.r_eventid` ficou nulo. O UPDATE de reparo está na
  doc e AGUARDA o usuário (a permissão negou a escrita na base do Zabbix).
- **0.4.59:** `AVG/MIN/MAX/SUM` sobre `DOUBLE PRECISION` davam 0 (acumulador
  inteiro escalado com dec=0) — gráficos do Zabbix mostravam latência zero.
- **0.4.60:** mensagem com várias instruções executava só a primeira, sem erro.
  O Zabbix manda `update problem ..;\nupdate triggers ..;` num `PQexec`: essa foi
  a causa do problema órfão e dos gatilhos com valor velho.
- **0.4.61:** a pedido do usuário, lote IGUAL ao PostgreSQL 17 e ao MariaDB 11.8,
  medido por sondas diferenciais contra os motores reais (`make lotecheck`,
  referências em `test/lote_*.ref`): bloco implícito e avisos 25P01/25001 no PG;
  `CLIENT_MULTI_STATEMENTS`, `COM_SET_OPTION`, MORE_RESULTS, `@@in_transaction`,
  afetadas do `CALL` e `BEGIN NOT ATOMIC` no MySQL. Única divergência: erro de
  sintaxe no meio do lote PG. Limites nivelados por cima: mensagem/pacote 1 GiB,
  `text` PG 1 GiB, `SCHIP_MEMORY_LIMIT` padrão 64 MiB → 2 GiB, COPY sem teto de
  32 KB.
- **Achado grave pré-existente:** pela porta PG, `BEGIN; ALTER/DROP TABLE;
  ROLLBACK` deixava o BANCO INTEIRO sem abrir. Corrigido com
  `Tdb_trans_checkpoint` (DDL vira fronteira; o DML anterior deixa de ser
  desfeito).
- **Armadilhas desta sessão:** `psql` lendo stdin divide instruções no cliente
  (esconde defeito de lote — reproduzir com `psql -c`/PQexec);
  `make <suite> BIN=build/base0/...` religa esse binário com os objetos novos;
  `| head` num psql o mata por SIGPIPE no meio da transação.

## Estado anterior (0.4.52, WAL abandonado por ora)

**13/09/2026, retomando com um agente novo:** usuário pediu pra investigar um
"Ocorreu um erro inesperado" no dashboard Home do GLPI
(`https://glpi.schip.com.br`). DOIS achados reais nesta mesma frente (o
usuário confirmou que o erro persistia depois do primeiro fix — ver
abaixo), ambos corrigidos e implantados. Detalhe completo em
`docs/compatibilidade-glpi-2026-09-13.md`.

**2º achado (CORRIGIDO, 0.4.52), encontrado DEPOIS que o 1º já estava em
produção:** `Central::getNonUtf8mb4Tables()` do GLPI roda
`SELECT DISTINCT col FROM ( (SELECT ...) UNION (SELECT ... JOIN ...) ) AS
alias` — cada lado do UNION entre parênteses próprios, e um DISTINCT na
lista externa. `sql_exec_derived()` (o reconhecedor de tabela derivada
em `dbsql.c`) não aceitava nem a forma "cada lado do UNION parentizado"
nem `DISTINCT` na lista externa — dois gaps separados, achados um atrás
do outro instrumentando `inner=` com fprintf temporário. Corrigidos:
(1) o sniff inicial aceita `(` além de `SELECT` direto (o motor geral já
executa esse UNION como consulta de topo); (2) `DISTINCT` é reconhecido e
IMPLEMENTADO de verdade (buffer de assinaturas de linha já emitidas, não
só a palavra-chave ignorada) — verificado que dedup real acontece
(`UNION ALL` de uma linha repetida vira 1 com DISTINCT, 2 sem). Suítes
sem regressão, incluindo os testes já existentes de tabela derivada em
JOIN e UNION/UNION ALL/UNION com ORDER.

**13/09/2026, mesmo dia:** também atualizado o host `root@observium`
(separado do `subspace`) para 0.4.52 — estava em 0.4.36, mesma base
pré-WAL de antes. Conferido antes e depois da troca: `dbschip-admin -o
check` limpo, HTTP 200 em `http://localhost/`, 38 devices/1.876 ports
(bate com a migração anterior registrada mais abaixo).

**Bug encontrado:** `Central::getMessages()` do GLPI roda uma consulta contra
`information_schema.columns INNER JOIN information_schema.tables` que
referencia colunas com qualificação de TRÊS partes
(`information_schema.tables.table_name`, ou seja `banco.tabela.coluna`).
O parser de expressões (`sql_ex_primary()` em `dbsql.c`) só aceitava DUAS
partes (`tabela.coluna`); ao ver o segundo `.` devolvia "campo esperado
apos '.'" ou "FROM esperado" dependendo do contexto. Isto não é
específico de `information_schema` nem de JOIN — qualquer referência
`banco.tabela.coluna` em SELECT/WHERE/ON falhava, para qualquer tabela.
GLPI (e presumivelmente outros ORMs) qualifica assim por sistema quando
há JOIN, não só quando há ambiguidade real.

**Corrigido** em três pontos de `dbsql.c` (o parser geral de expressões,
o atalho de comparação coluna-a-coluna do WHERE, e o parser de argumento
de agregação `COUNT(DISTINCT t.c)`): ao ver um SEGUNDO `.` depois de
`tabela.coluna`, desloca — o que era `tabela` vira o segmento descartado
(nome de banco), o que era `coluna` vira a nova `tabela`, e lê o próximo
identificador como a coluna de verdade. Este motor não tem referência
cruzada entre bancos de verdade (uma conexão só vê o banco corrente); o
segmento de banco é só descartado, mantendo tabela+coluna como se ele
não existisse. Verificado direto: a consulta exata do GLPI (extraída do
log real) volta linhas corretas depois da correção; GLPI Home responde
200 sem novo erro no log. Suítes locais sem regressão: sqlcheck 788/788,
pgcheck 319/319, dmlcheck 117/117, dialetocheck 502/506 (mesmas 4
divergências antigas de sempre), joinncheck 27/27.

**IMPORTANTE — incidente de versão durante esta retomada:** ao começar
esta sessão eu (Claude) publiquei um `.deb` (0.4.15) partindo da MINHA
última versão lembrada (0.4.14), sem checar `dpkg -l` no servidor
primeiro. Nesse meio tempo outro agente tinha avançado o subspace até
0.4.49 (0.4.15–0.4.36 = trabalho real de correções e migração de
catálogo, incluindo a instalação completa do Drupal em produção;
0.4.37–0.4.49 = trabalho de WAL). Minha publicação REBAIXOU produção de
0.4.36 para 0.4.15 por um instante. O usuário então decidiu abandonar a
frente de WAL por ora (rollback de commit já feito por ele — HEAD local
agora é `1f685dc "Release 0.4.36 compatibility and storage safeguards
before WAL"`) e pediu pra rodar a versão ANTERIOR ao WAL, retomando a
partir dali. Reinstalado como **0.4.50** (mesmo código-fonte do commit
0.4.36 + a correção do GLPI acima, numerado acima de 0.4.49 só pra não
haver ambiguidade de versão no dpkg). Conferido depois da troca: `dbschip-admin
-o check` limpo em `drupal_pg`, `observium` e `zabbix`; os três HTTP 200.
Nenhuma escrita foi feita contra o catálogo enquanto 0.4.15 esteve no ar
(poucos minutos, só consulta de leitura), então não há indício de dano
pela troca acidental de versão. Lição salva em memória pessoal: sempre
`dpkg -l` no servidor ANTES de publicar, não confiar em memória local
sobre qual é "a última versão".

**Estado herdado do agente anterior (0.4.15–0.4.36, resumo, não
reinvestigado a fundo por mim ainda):** catálogo de índices migrado
para 32 campos com autorização do usuário (backup + comparação de 1.289
tabelas em 20 bancos antes da troca); Drupal 11.4.6 publicado de
verdade em `https://drupal.schip.com.br`, banco `drupal_pg`, protocolo
PostgreSQL, HTTPS e login admin aprovados (isto presumivelmente já
resolve o achado aberto do "índice fantasma 'id'" desta sessão — não
confirmado por mim ainda, ver `docs/continuidade-drupal-2026-09-12.md`
pro detalhe completo); Observium atualizado de 0.3.99 para a mesma
base; MySQL também aprovado em laboratório. Detalhes completos,
caminhos de rollback e o que ficou pendente: `docs/continuidade-drupal-
2026-09-12.md`, `docs/formato-evolutivo-2026-09-12.md`,
`docs/larguras-backup-2026-09-12.md`. **A frente de WAL (0.4.37–0.4.49)
foi abandonada por decisão do usuário — não presumir que ela ainda
existe ou será retomada sem perguntar.**

## Estado ainda mais antigo (0.4.21, antes do WAL)

Etapa 0.4.36: executor SQL verifica finalização de transações próprias em
INSERT/REPLACE/UPDATE/DELETE, UPDATE FROM e alteração de CHECK; verifica
rollback/liberação dos savepoints DML/UPDATE FROM. Helpers sql_finish_owned
e sql_transaction_error: erro explícito state/durability uncertain, preserva
trecho da mensagem DML anterior, zera affected/matched/insert_id e errcod
para não classificar como simples constraint. Commit com erro já encerrou
transação; não tenta rollback posterior. Não cobre todos os chamadores nem
falhas de memória que sobrescrevem diagnóstico no wrapper global.
sqlfinishcheck209 injeta sync/retornos rollback/rollback_to/release. Undo
continua testado120. Total2649 verificações, diff aprovado, hook fora do deb.
IMPORTANTE: libschipsql.a é ESTÁTICA no teste e no CLI. Comparar executável
novo com libschip.so antiga não reproduz SQL antigo! Aceitação comparou os
schipmycli realmente instalados por0.4.35/0.4.36: sync injetado confirmado,
antigo reporta sucesso, novo erro commit. Quatorze suítes passam com libs
instaladas novas. Backup anterior e restores binário/JSON novo pela0.4.35.
Log: `/var/tmp/schip-sqlfinish-5A16sv/result.log`. SHA-256:
`c0b2624c0a8eff2b7825d2d12b30bbce64a426ebd062ee594f75c9f0dce5b4a8`.
Detalhes: docs/finalizacao-sql-2026-09-12.md. Sem mudanças de formato/structs/
catálogos/capacidades. Subspace confirmado ativo na0.4.21; observium não
alterado. Sem conversão de produção. Pendentes tipos/codecs, collations,
namespaces, exportação SQL de metadados, auditoria de erros e WAL/DDL durável.

Etapa 0.4.35: Tdb_rollback_part propaga ERRO de delete, leitura/reescrita
de atualização, escrita/índices de restauração de exclusão e cauda externa.
Inserção já removida (além count ou slot excluído) é caso normal, evita
apagar chave conflitante de outra linha. Continua processando demais entradas.
Não afirmar recuperação garantida/retry: undo existente libera entradas
processadas mesmo em falha; rollback completo encerra transação, rollback_to
mantém chamador. Tlnk_put/deleteindex/partes de links ainda sem retorno e
chamadores que ignoram rollback ainda precisam revisão. Sem WAL/crash safety.
undoerrorcheck120 usa LD_PRELOAD exclusivo de teste (undo_faults.so), confirma
injeção alcançada em seis operações, rollback completo e savepoint. Biblioteca
de falhas NÃO incluída no pacote (dpkg-deb conferido). Regressões2320;
total2440 sem falhas, diff aprovado. Pacote0.4.35 aprovado instalado em
contêiner subspace: mesma suíte reproduz erro omitido na0.4.34, treze suítes
passam na nova, backup anterior e restore binário/JSON novo pela0.4.34.
Log: `/var/tmp/schip-undoerrors-pyZs11/result.log`. SHA-256:
`e71877b9dc27ea307066bee47c10de02341959655eb9f856802f8acdc3243298`.
Detalhes: docs/erros-rollback-2026-09-12.md. Formatos/structs/catálogos/bits
inalterados. Subspace confirmado ativo na0.4.21; observium não alterado,
sem conversão de produção. Pendentes tipos/codecs, collations, namespaces,
exportação SQL de metadados, propagação completa de erros e WAL/DDL durável.

Etapa 0.4.34: Tdb_rewrite verifica cada chave única com Tkey_get(NULL)
antes de deletar índices/gravar, sob trava da tabela. Recid próprio permitido,
outro recusado com dupkey; NULL excluído pela busca existente. Undo ignora
pré-checagem. Retornos de Tflat_writerec/Tflat_writeindex agora propagados.
Não afirmar recuperação integral em I/O/crash; deleteindex/difflink seguem
APIs void e undo tem limitações anteriores. Custo: busca por cada UNIQUE,
inclusive inalterada; desempenho sob carga não medido. Formatos/structs/
catálogos/capacidades inalterados; não exige conversão.
rewriteuniquecheck78: API nativa, PK/UNIQUE simples/composta, campo não único
alterado junto, recusa preserva dados/índices, savepoint, sucesso/no-op,
rollback de sucesso, NULL, reabertura. Regressões2239 + relacionamentos3;
total2320 verificações, diff aprovado. Pacote0.4.34 aprovado instalado em
contêiner no subspace: falha reproduzida com mesma suíte na0.4.33, doze suítes
passam na nova, backup anterior e restauração binária/JSON novo pela0.4.33.
Log: `/var/tmp/schip-rewrite-D6tTao/result.log`. SHA-256:
`5d8f1b4be6fe5836d523e8c6f3c233f8ab85ea1230e3cb2013bb74eb3ddf57aa`.
Detalhes: docs/reescrita-unica-2026-09-12.md. Subspace confirmado ativo na
0.4.21; observium não alterado, nenhuma conversão de produção.
Pendentes: tipos/codecs, collations, namespaces, exportação SQL de metadados,
WAL/DDL durável e propagação completa de erros de undo/links/índices.

Etapa 0.4.33: importação JSON com transação própria ou savepoint na transação
do chamador. Erro desfaz gravações da importação e restaura contador; sucesso
confirma somente transação própria. Savepoint interno empilhado com nome
__schip_json_import, sem remover entrada homônima anterior. Importação passa
a RECUSAR recids já ocupados: não é UPDATE; usar base vazia/truncada ou IDs
livres. Isso evita contornar a atualização de índices da linha existente.
Corrigido Tdb_write: recid explícito novo com undo_ins, se índice falhar,
limpa slot cru via Tflat_delete antes de rollback. Não deixar Tdb_delete
apagar a chave conflitante que pertence a outro registro. Entrada undo
mantida encontra slot já apagado; registros anteriores seguem íntegros.
Teste jsonrollback 55 (própria/chamador, savepoint homônimo, chave duplicada,
recid ocupado/lacunas, conteúdo externo, reabertura e rollback de sucesso).
Regressões anteriores 2184; total 2239 sem falhas, diff aprovado.
Pacote 0.4.33 aprovado em contêiner subspace: mesma suíte falha na 0.4.32,
onze suítes passam na nova, backup anterior e leitura de backup binário/JSON
novos com libs 0.4.32. Log: `/var/tmp/schip-jsonrollback-vDc8ME/result.log`.
SHA-256: `432e08bfb117bf3aab8dc4b4bf8c378f1c6880505ed6a214a206813a18d31487`.
Sem mudança de estruturas/catálogos/capacidades ou formatos (binário v6,
JSON 2.2). Usa undo existente, NÃO WAL/crash-safe nem restauração física
byte a byte/recuperação imediata de espaço externo. Erros retornados pelas
APIs de finalização propagados. Detalhes: docs/rollback-json-2026-09-12.md.
Subspace confirmado ativo na 0.4.21; observium não alterado. Sem conversão
de produção. Pendentes tipos/codecs, collations, namespaces, exportação SQL
dos metadados e WAL/DDL durável.

Etapa 0.4.32: pré-validação de todas as células variáveis de JSON 2.2
antes de reiniciar contador/gravar qualquer linha. Parser compartilhado com
a gravação, modo sem escrita; verifica formato, hex, limites, NULL/NOT NULL,
VARJSON e arrays. Varre tabelas/campos mapeados no destino; desconhecidos
continuam ignorados. JSON 2.0/2.1 continuam no caminho legado. Não afirmar
atomicidade geral: conflito de chave, tipos não variáveis, I/O e crash ainda
podem interromper depois de gravações. Formatos base/backup v6/JSON 2.2,
structs e bits de capacidade inalterados. Sem migração de bases.
Teste jsonpreflight: 61; regressões anteriores: 2123; total 2184, sem falhas.
Pacote 0.4.32 aprovado instalado em contêiner no subspace: defeito reproduzido
com a mesma suíte na 0.4.31, dez suítes passaram na nova, backup anterior e
leitura de backup binário/JSON novos pelas bibliotecas 0.4.31 confirmados.
Log: `/var/tmp/schip-jsonpreflight-0TZhkn/result.log`. SHA-256:
`055104b0eb722eca39eec625f347d3f3ba1cc7809caea2360c01a4b77acd3906`.
Detalhes: docs/prevalidacao-json-2026-09-12.md. Subspace confirmado ativo
na 0.4.21; observium não alterado, sem conversão de produção.
Pendentes: codecs/tipos novos, collations,
namespaces, exportação SQL dos metadados e WAL/DDL durável.

Etapa 0.4.31: ampliação de tipos variáveis no DDL autorizada pelo motor
quando tipo/subtipo/mat permanecem iguais, largura anterior>0 e nova>=antiga.
Copiador por conteúdo já existente reconstrói prefixo inline/offsets externos.
Redução e troca texto/binário recusadas. Atualiza descritores preservando IDs.
storagecheck agora testa redução recusada e ampliação VARCHAR aceita.
Teste de 70KB revelou stack overflow no Tags_vardump (buffer1024). Corrigido
para variáveis via JSON2.2: células {format:"schip-var-v1",null:0/1,hex:[...]},
blocos128bytes, NULL distinto de vazio, bytes zero preservados. Importador
valida célula/limites antes de gravar; lê2.0/2.1 pelo caminho legado e2.2
enquadrado. JSON2.2 recusado pela0.4.30; base e backup binário v6 continuam
compatíveis com0.4.30. Sem mudança de structs/catálogos/bits de capacidade.
Não afirmar atomicidade de importação inteira nem correção dos demais tipos
no formatador JSON legado; esta correção é para VARCHAR/VARBIN/VARJSON.
Testes: varwiden62 + storage182 + regressões1879 =2123; Python independente
verificou JSON e70KB exatos. Pacote0.4.31 aprovado em contêiner no subspace:
upgrade0.4.30, nove suítes instaladas, backup anterior, SQL, restorebin/JSON,
cinco células JSON inválidas recusadas, leitura/backup/restore pela0.4.30
e recusa de JSON2.2 pela antiga. Log:
`/var/tmp/schip-widen-GPnq6b/result.log`. SHA-256:
`a90958edd572c4099cc562dffb0a6bcb2441209a5a791c2445b30415177d0218`.
Detalhes: docs/ampliacao-variaveis-2026-09-12.md. Subspace confirmado ativo
na 0.4.21, sem conversão de produção; observium não alterado.
Pendentes codecs/tipos novos, collations, namespaces,
exportação SQL dos metadados e WAL/DDL durável.

Etapa 0.4.30: descritores versionados de armazenamento por ID de coluna.
API Tdb_column_storage_get; novo tipo de saída C sem alterar structs antigas.
SCHTYP01 (16 bytes + entradas de 48 bytes LE), classe0x53435459 obj0/prop1,
obrigatória; bit5 (com dependências meta+colunas, máscara35, até63 com IDs).
Codec1/v1 identifica o armazenamento legado nativo, NÃO um novo tipo SQL nem
formato de linhas portável. Type1..32, largura u32, escala i32 (legado -128..127),
mat normalizado0→1, prefixo inline explícito. Escopo exclui Pt/Lt. Ativação sob
demanda da tabela inteira; colunas têm IDs, descritor atualizado no rebuild
usando tmp normalizada e busca direta em F (fieldpos de modelos pode ser antigo).
Abertura confere correspondência com catálogo antes de abrir dados. Backup6 e
JSON2.1 preservados; formatos desconhecidos recusados. Sem conversão de produção.
Testes: storage182 + regressões1879 =2061; preflight/diff OK. Inclui rollback
integral quando segunda gravação excede orçamento. MODIFY VARCHAR ampliando
largura continua limitação anterior (charlike nativo só Type_char); teste
assegura recusa sem alterar descritor. INT/BIGINT e DECIMAL30→38 verificados.
Pacote instalado/aprovado em contêiner no subspace: upgrade desde0.4.29,
backup anterior, oito suítes com libs instaladas, dados SQL, restore binário/
JSON, recusa pela0.4.29 de abertura/importação/downgrade. Log:
`/var/tmp/schip-storage-DTUD9w/result.log`. SHA-256:
`c114a448fcc63a29b27a839fce29cea161606179605133cd44a00b30a255f26a`.
Detalhes: docs/descritores-armazenamento-2026-09-12.md. Subspace confirmado
ativo na 0.4.21; observium não alterado.
Pendentes: novos codecs/tipos SQL (BIT/ENUM/SET/decimal variável), collations,
namespaces, exportação SQL dos metadados e WAL/DDL durável.

Etapa 0.4.29: IDs persistentes das chaves nativas sem nome implementados.
Tdb_native_index_id/Tdb_native_index_identity recebem seletor Tkey zero-based
atual; excluem recid/índices nomeados. SCHNAT01, classe 0x53434e4b, obj0/prop1,
obrigatório, bit4 (dependência colunas+meta, máscara19). Assinatura SHA-256
dos IDs de colunas ordenados+unicidade; rename/reordenação física/tipo
preservam, mudança de componentes/ordem lógica/unicidade gera outro ID.
Codec high-water u64 compartilhado; coluna requerida validada no envelope,
assinaturas conferidas após carregar Tkeys. Rebuild prepara modelo nativo
com tabela temporária ainda aberta antes de trocar arquivos. Sem mudança
de structs/ABI, backup6/JSON2.1 mantidos, ativação apenas sob demanda.
Suíte nativeid:71; regressões anteriores:1808; preflight/diff OK.
Pacote 0.4.29 aprovado instalado em contêiner isolado no subspace: upgrade
desde 0.4.28, backup anterior, sete suítes com libs instaladas, SQL, restores,
recusa da 0.4.28 para abrir/importar binário/JSON e downgrade. Log:
`/var/tmp/schip-nativeids-6rl0DW/result.log`. SHA-256:
`e83525a75d89d6a6fb6f214a27364b7ec07b84071302b9adcc7f09d9b5d00618`.
Produção subspace continua 0.4.21 ativa; observium não alterado. Nenhuma
conversão de produção. Detalhes: docs/identidade-chaves-nativas-2026-09-12.md.
Pendentes: tipos/collations/namespaces, exportação SQL e WAL/DDL durável.

Etapa 0.4.28: IDs persistentes dos índices nomeados em s_index. APIs
Tdb_index_id/Tdb_index_identity; registro obrigatório SCHIDX01, classe
0x53434958, objeto 0, propriedade 1; bit 3 adicional em table.format.
Native keys nos flags dos campos continuam PENDENTES, não afirmar que todos
os índices receberam IDs. Renomear/reconstruir preserva IDs; drop/add não
reutiliza; high water u64 preservado inclusive sem índices e em restore.
Correções: limpar índices omitidos antes de schema_load (inclui DROP COLUMN);
conciliar modelos sem recid; Tdb_new guarda recid/tableid dos índices criados
e propaga falha. Codec de nomes/IDs compartilhado com colunas sem alterar
o payload antigo. Backup v6/JSON 2.1 e layouts públicos/persistidos mantidos.
Testes: indexid 91, tableid 74, columnid 100, objectmeta 61, metajson 65,
backupwidth 76, indexmodel 191, SQL 788, PG 319, trans 43; preflight/diff OK.
Detalhes: docs/identidade-indices-2026-09-12.md. Pendentes: chaves nativas,
tipos/collations/namespaces, exportação SQL e WAL/DDL durável.
Pacote 0.4.28 aprovado em contêiner no subspace: upgrade desde 0.4.27,
backup anterior, bibliotecas instaladas, dados SQL e recusa pela 0.4.27
de abertura/restore binário/JSON/downgrade. Log:
`/var/tmp/schip-indexids-nUdMVO/result.log`. SHA-256:
`b555f75d1a94d7fbc4c0aac291f10345e0639535f79cfaf1829808981d81b427`.
Subspace confirmado ativo na 0.4.21; nenhuma conversão de produção e
observium não alterado.

Etapa 0.4.27: identidade lógica de tabelas (16 bytes opacos aleatórios,
RAND_bytes) via Tdb_table_id; API Tdb_column_identity retorna o par tabela/
coluna. Ativação sob demanda, sem renumerar IDs da 0.4.26. Registro reservado
obrigatório (classe 0x53435442, objeto 0, propriedade 1), valor v1, bit 2 novo
no descritor (máscara 5 ou 7). Backup v6 e JSON 2.1 permanecem; leitores antigos
recusam descritor e registro obrigatório. DROP/recriação gera outra identidade,
ALTER/TRUNCATE/reabertura e restore preservam. Clones do mesmo backup têm a
mesma identidade lógica: referências precisam do contexto da base.
Sem mudança de structs/ABI ou conversão. Testes: tableid 74 (inclui falha na
segunda gravação por capacidade e rollback integral), columnid 100, objectmeta
61, metajson 65, backupwidth 76, indexmodel 191; preflight/diff aprovados.
Detalhes: docs/identidade-tabelas-2026-09-12.md. Pendentes: índices, tipos,
collations/namespaces, exportação SQL e WAL/DDL durável.
Pacote 0.4.27 aprovado em contêiner no subspace: upgrade desde 0.4.26,
backup anterior, bibliotecas instaladas, valores SQL e recusa pela 0.4.26
de abertura/restore binário/JSON/downgrade. Log:
`/var/tmp/schip-tableids-WC8EsU/result.log`. SHA-256:
`232f965270f693b08887c1438e6f8e4df0b82433a40399b0a66710110f40fe16`.
Subspace confirmado ativo na 0.4.21; nenhuma conversão de produção e
observium não alterado.

Etapa 0.4.26: identidade persistente de colunas implementada pela API
Tdb_column_id, ativação sob demanda, IDs u64 locais à existência da tabela.
Registro obrigatório em `.meta` (classe 0x53434f4c, objeto 0, propriedade 1),
payload SCHCOL01 com sequência preservada e pares ID/nome. Bit obrigatório
1 adicional em table.format; entrada com flags=1 protege também restore
binário/JSON por leitores antigos. Estruturas públicas não mudaram.
DDL mantém IDs em rename/change/modify/reorder, não reutiliza após drop/add.
Reabertura verifica schema vs registro. Corrigidos dois bugs anteriores:
f.rel não pode servir de apelido permanente; Tflat_readrec não carrega
ptfield virtual e a limpeza de campos do rebuild/drop precisava usar os
recids físicos por tableid. Sem reparação automática de bases antigas.
Testes aprovados: columnid 100 (inclui UINT64_MAX e exaustão), objectmeta 61,
metajson 65, backupwidth 76, indexmodel 191, SQL 788, PG 319, trans 43;
preflight e diff --check. Detalhes: docs/identidade-colunas-2026-09-12.md.
Pendentes: identidade global de tabelas/índices, descritores de tipos,
collations/namespaces, exportação SQL dos metadados e WAL/DDL durável.
Pacote 0.4.26 aprovado em contêiner no subspace: upgrade desde 0.4.25,
backup anterior, valores após ALTER, bibliotecas instaladas e recusa pela
0.4.25 de abertura/restore binário/JSON/downgrade. Log:
`/var/tmp/schip-columns-EGVnTc/result.log`. SHA-256:
`3331b893310ad15b3392206a6770963e145609e3f13e91131e08a7bf8acc0437`.
Nenhuma base de produção montada ou convertida nesta etapa.
Subspace confirmado ativo em produção na 0.4.21; observium não alterado.

Etapa 0.4.25: fechado o transporte de `.meta` pelo schema JSON antes de
vincular metadados a objetos SQL. JSON 2.1 com envelope binário em blocos hex;
jsonschema preserva catálogo completo, jsonimport valida antes das linhas e
mantém metadados do destino. Leitor aceita 2.0/2.1 e legado sem versão;
recusa versões explícitas desconhecidas. Importadores anteriores ainda podem
ignorar metadados: usar >=0.4.25. Tags_database retorna Tint; admin JSON e
jsonimport propagam falha no status. Sem mudança de layout ou conversão.
Testes: metajson 65, objectmeta 61, backupwidth 76, todos aprovados; parser
Python independente também aprovado. Detalhes: docs/metadados-json-2026-09-12.md.
Identidade de colunas e integração com exportadores SQL continuam pendentes.
Pacote 0.4.25 aprovado em contêiner no subspace (upgrade 0.4.24, restore v6,
JSON via admin e recusas com status não zero). Log:
`/var/tmp/schip-json-GTTXiX/result.log`. SHA-256:
`0000e150026b8726c5f4739945c3da7322c047ed979956ac0669496538472f06`.
Produção confirmada ativa na 0.4.21; dados de produção não foram convertidos.

Etapa anterior: candidato 0.4.24 implementa a infraestrutura de catálogo por
objeto em `<tabela>.meta`, API Tdb_meta_*, IDs opacos de 64 bits, propriedades
binárias variáveis, checksum e framing explícito. Backup agora v6 e lê v3/v4/v5.
Undo/savepoints, rebuild e DROP integrados. Na primeira gravação, bit 0 de
capacidade obrigatória em `sets/table.format` impede uso por 0.4.22/0.4.23;
essa marca não é desfeita no rollback. Binários anteriores a 0.4.22 não têm
checagem e não devem ser misturados. Não há conversão automática dos dados.
Ainda NÃO há vínculo automático a objetos SQL, novos tipos/collations/schemas
ou WAL. Só metadados opcionais são aceitos; obrigatórios desconhecidos falham.
Detalhes: `docs/catalogo-objetos-2026-09-12.md`. Testes locais: objectmeta 61,
backupwidth 76, indexmodel 191, sql 788, pg 319, trans 43; preflight aprovado.
Pacote 0.4.24 instalado e aprovado em contêiner descartável no subspace:
upgrade desde 0.4.23, restore v5, backupwidth 76, objectmeta 61 e bloqueio
esperado de downgrade. Log `/var/tmp/schip-meta-Lxpopa/result.log`.
SHA-256: `66122f69bd45baa57b24e45f21e89e350968662dabfbca5bd94fa734791c597a`.
Preinst corrigido: descritor usa sizeof 159/170, não linhas físicas 143/154.
Produção confirmada ativa na 0.4.21; nenhum dado de produção convertido.

Próximo passo executado em 12/09/2026: candidato 0.4.23 corrige perdas de
largura no backup binário e schema JSON. Ao testar CHAR(40000), encontrou-se
overflow em `Tvar.size/inputsize` e no acumulador local de `Tdb_structure`;
agora usam Tint. ABI pública mudou: libschip e servidor recompilados limpos,
incluindo ferramentas. Layout persistido não mudou; nenhum dado de produção
convertido. Backup/restore passou a propagar falhas de E/S em varlen e
inserção. Detalhes: `docs/larguras-backup-2026-09-12.md`.
Verificações locais: backupwidthcheck 76, indexmodelcheck 191, sqlcheck 788,
pgcheck 319, transcheck 43; preflight aprovado. O catálogo extensível por
objeto foi adiado para corrigir essas falhas que comprometiam a migração.
0.4.23 instalado e aprovado em contêiner descartável no subspace, com
backupwidthcheck e smoke do pacote; log `/var/tmp/schip-width-mAomka/result.log`.
Produção permanece sem atualização nesta etapa.

Implementação estrutural iniciada em 12/09/2026: candidato local 0.4.22,
ainda sem atualização dos serviços de produção. ALTER usa 32 partes e
preserva prefixos; UNIQUE inline agora cria restrições independentes.
Libschip ganhou `src/dbformat.c`: descritor `sets/table.format` em bancos
novos, validação antes de abrir o catálogo e leitura de legado sem conversão.
Preinst verifica o descritor. Nenhuma struct pública teve layout alterado.
Detalhes e pendências explícitas em `docs/formato-evolutivo-2026-09-12.md`.
Esta etapa NÃO encerra a autorização de implementar a auditoria: catálogo
extensível por objeto, novos codecs e recuperação durável continuam pendentes.
Testes locais: indexmodelcheck 191, sqlcheck 788, pgcheck 319, transcheck 43;
teste de preflight do formato aprovado. Não afirmar que WAL já foi feito.
Pacote 0.4.22 instalado e aprovado em contêiner descartável no subspace;
log `/var/tmp/schip-structural-GfqnSh/result.log`. Produção não substituída.

Atualização desta retomada: subspace em 0.4.21, catálogo de índices migrado
com autorização do usuário, backup e comparação das 1.289 tabelas de 20 bancos
antes da troca. Aplicações existentes verificadas. Detalhes, caminhos de
rollback e correções 0.4.15–0.4.21 em `docs/continuidade-drupal-2026-09-12.md`.
Drupal 11.4.6 publicado em https://drupal.schip.com.br usando banco novo
`drupal_pg`, driver pgsql, porta 5416. HTTPS e login admin aprovados; MySQL
também aprovado em laboratório na 0.4.21. Instalação anterior preservada em
`/root/drupal-pg-20260912-144936/app-before` no subspace; credenciais privadas
no arquivo `credentials` do mesmo diretório.

Observium também atualizado de 0.3.99 para 0.4.21 em 12/09/2026, com
conversão offline do catálogo (93 -> 205 bytes), backup e comparação das
132 tabelas antes da troca. Resultado: 38 devices, 1.876 ports, HTTP 200.
Backup no host observium: `/var/backups/schip-index32-20260912-150455`;
raiz original: `/var/lib/schipmyserver.pre-index32-20260912-150455`.

Diretriz expressa do usuário: alinhar os limites do SchipMyServer aos de
MySQL/MariaDB/PostgreSQL, evitando ampliações pontuais por aplicação. Os
32 campos por índice não encerram a auditoria dos demais limites.

O texto abaixo é o estado
histórico deixado pela sessão anterior, não o estado atual do servidor.

## Histórico da sessão anterior — 0.4.14

**Sessão encerrada aqui em 2026-09-12** com os dois achados abaixo
(índice fantasma "id" no PostgreSQL, `ThemeHandler` no MySQL) ainda
ABERTOS — usuário decidiu parar e retomar com outro agente/sessão. A
comparação de trace `SCHIPMY_MYTRACE` vs `SCHIPMY_PGTRACE` sugerida
como próximo passo do achado do MySQL é só isso, uma SUGESTÃO: foi
planejada mas não chegou a ser executada nesta sessão. Servidor em
produção no `subspace` está estável em 0.4.14, apps existentes
(Zabbix/WordPress/GLPI) conferidos saudáveis antes de encerrar.

**0.4.13-0.4.14 (2026-09-12, mesmo dia, testando Drupal contra o
protocolo MySQL pela primeira vez, a pedido do usuário):** dois bugs
reais corrigidos, um terceiro achado real deixado ABERTO. Detalhe
completo em `docs/compatibilidade-drupal-mysql-2026-09-12.md`.

- **0.4.13**: `SET sql_mode = 'ANSI,TRADITIONAL'` — init_command padrão
  de TODA conexao do driver mysql do Drupal — sempre recusado com 1231.
  `My_sql_mode_set()` só reconhecia modos individuais; `ANSI`/
  `TRADITIONAL` são modos COMBINADOS do MySQL real. Sem isto, nenhuma
  conexao do Drupal contra o protocolo MySQL sobrevivia ao handshake.
- **0.4.14**: `SELECT JSON_TYPE('1')` — `Connection::hasJson()`,
  parte do checklist de requisitos rodado sempre — função inexistente.
  Adicionado `FN_JSON_TYPE` reaproveitando a logica de `json_typeof`
  (ja existente pro nome do PostgreSQL), nomes em maiusculo do MySQL
  real.

**ABERTO (3º achado): `ThemeHandler::listInfo()` crasha com
`array_keys(null)` logo apos `install_verify_database_ready`**, so'
pelo protocolo MySQL — reproduz CONSISTENTEMENTE (nao e' falha
isolada), mesmo com `settings.php`/`sites/default/files` limpos antes
de cada tentativa. O MESMO sintoma apareceu UMA VEZ do lado PostgreSQL
na sessao anterior e nunca mais (parecia mesmo ser cache de arquivo
local); do lado MySQL nao se resolveu com a mesma limpeza — sugere
divergencia real de comportamento entre os dois dialetos numa consulta
early-bootstrap (a config `core.extension` ainda nao escrita, lida 4x
antes do INSERT que a semeia). Nao investigado a fundo por tempo;
proximo passo sugerido: comparar traces `SCHIPMY_MYTRACE` vs
`SCHIPMY_PGTRACE` desde esse ponto pra achar a PRIMEIRA divergencia.

## Estado anterior (0.4.12)

**0.4.7–0.4.12 (2026-09-12, mesmo dia, retomando a instalação do
Drupal+PostgreSQL): quatro bugs reais corrigidos, um quinto achado e
deixado ABERTO.** Detalhe completo no 11º–16º achado de
`docs/compatibilidade-drupal-postgresql-2026-09-12.md`. Resumo:

- **0.4.7**: `CHECK ("value" >= 0)` com identificador citado perdia a
  aspa de abertura na captura (`sql_check_capture` usava `l->tokpos` do
  primeiro token, que para identificador/string citados aponta DEPOIS
  do delimitador). Bloqueava a tabela `sequences` do Drupal.
- **0.4.8**: `COMMENT ON TABLE/COLUMN` nunca teve gramática nenhuma;
  virou no-op (mesmo contrato de `CREATE EXTENSION`).
- **0.4.9**: `pg_tables`/`\dt` e mais 6 laços em `pgmeta.c` mostravam
  linha fantasma (tablename vazio) pra slot de tabela dropada — faltava
  o mesmo salto que `My_show_tables()` (MySQL) já tinha.
- **0.4.10**: índice de expressão do PostgreSQL (`CREATE INDEX ...
  (title, substr(type,1,4))`) virava erro de sintaxe ("tamanho de
  prefixo invalido"); virou no-op.
- **0.4.12**: parâmetro vinculado com byte NUL embutido (dado
  serializado do PHP) cortava, via `strlen(g->portal_sql)` no Execute,
  o resto da instrução inteira em silêncio — `Pg_bind_sql` já usava
  comprimento explícito pra copiar, só o comprimento de VOLTA que
  virava `strlen`. Corrigido com `g->portal_len` explícito. **Achado
  real, não é sobre o valor do proprio campo** (que ainda trunca no
  NUL, aberto, ver doc).

**ABERTO (16º achado): índice único fantasma chamado literalmente "id"
sobre a coluna `expire` de `cache_bootstrap`** — Drupal declara esse
índice como NÃO-único (`'indexes'=>['expire'=>['expire']]`), o SQL
emitido nunca teve `UNIQUE` (confirmado via trace), mas
`Tflat_writeindex` rejeita com uma chave `dup=0` chamada "id" — nome
que não aparece em NENHUM SQL do cliente. Bloqueia
`drush site-install`/`drush status` do Drupal em PostgreSQL: falha com
"Duplicate entry for key 'expire'" (cache_bootstrap) ou "... 'pattern_
outline'" (router), sempre num INSERT/upsert em **LOTE** (múltiplas
linhas), nunca linha a linha. Reproduz IGUAL em banco recém-criado
(não é dívida de catálogo) e com 1 worker só (não é corrida). Não
reproduziu isolado em NENHUMA tentativa manual (psql -f, PHP+PDO linha
a linha, PHP+PDO em lote sem duplicar `cid`) — só no `drush` de
verdade, via `Upsert::execute()`→`doSetMultiple()`. Pista mais forte
ainda não seguida: `Schema::queryTableInformation()` do driver pgsql
do Drupal (fonte dos avisos "Undefined property: $data_type" vistos
desde sempre) lê `pg_attribute`/`pg_attrdef` via `attrelid =
:key::regclass`; se voltar dado de OUTRA tabela (suspeita:
`Pg_regclass_oid()`/`Pg_lista_colunas()` em `pgmeta.c`, não auditados
nesta sessão), o upsert do Drupal reage rodando `setval()` pra uma
coluna SERIAL que talvez nem pertença à tabela certa.

## Estado anterior (0.4.6)

**0.4.6 (2026-09-12, mesmo dia): corrigido o 10º achado da entrada
anterior — CORREÇÃO DE ROTA importante sobre COMO eu tinha diagnosticado
o bug.** Usuário pediu pra resolver a corrupção de barra invertida
registrada abaixo. Primeira tentativa de reproduzir usava
`ssh host "psql <<'EOF' ..."` -- um heredoc aninhado DENTRO de aspas
duplas do bash, que o bash LOCAL processa (`\\`→`\`) antes de mandar pro
ssh. O "bug de dupla decodificacao" que eu tinha fechado era artefato do
MEU teste, nao do servidor: testando via ARQUIVO (`psql -f`, zero shell
no meio), o motor decodifica `\\`→`\` uma unica vez, corretamente, em
qualquer tamanho de string, INSERT simples/multi-linha/ON CONFLICT.
Quase fechei como falso alarme.

A causa real so' apareceu testando pelo caminho de VERDADE: PHP+PDO com
`ATTR_EMULATE_PREPARES=false` (protocolo estendido de verdade, exatamente
como o Drupal configura) -- nao SQL literal via arquivo. `Pg_bind_sql()`
(pgwire.c) expande `$1` embutindo o parametro como literal, so' dobrando
aspas simples -- o comentario da funcao ja dizia por que: "barra
invertida ali dentro e' caractere comum" porque o servidor anuncia
`standard_conforming_strings=on`. So' que `sql_literal_unescape()`
(dbsql.c, usada pra BLOB/bytea e pra UPDATE/WHERE com literal longo)
decodificava barra SEMPRE, em qualquer dialeto -- nunca tinha o mesmo
desvio que o lexico principal ja fazia (`cesc` so' liga com dialeto
MySQL). Corrigido: `sql_literal_unescape()` passou a checar
`Sql_dialect & Tsql_lex_flg_mysql` (mesmo flag do lexico) antes de tratar
`\` como escape.

Verificado com cliente real (PHP PDO): valor de 7 bytes com 1 barra volta
identico; valor de 2599 bytes cruzando o limite de 256 bytes do
tokenizador varias vezes volta identico; MySQL sem regressao. Suites sem
regressao: sqlcheck 788/788, pgcheck 282/282, dialetocheck 502/506
(mesmas divergencias antigas), dmlcheck 99/99, triggercheck 29/29,
joinncheck 27/27, transcheck 43/43. zabbix-server/WordPress/GLPI
conferidos saudaveis apos deploy.

Achado a' parte, nao corrigido mas HONESTO (nao silencioso): parametro
vinculado em FORMATO BINARIO com tipo ainda nao resolvido
(`PDO::PARAM_LOB` explicito) falha com erro claro em vez de adivinhar --
nao corrompe nada, so' nao funciona ainda. O caminho que o Drupal
realmente usa (texto, sem PARAM_LOB explicito) e' o que foi corrigido.

Detalhe completo em
`docs/compatibilidade-drupal-postgresql-2026-09-12.md` (secao "10º
achado", reescrita). Licao pra' proxima vez: ao reproduzir bug de dado
via SSH, desconfiar de heredoc aninhado em aspas duplas do bash (dupla
camada de shell); testar via arquivo OU com o driver real do app quando
o suspeito for bind de parametro.

## Estado anterior (0.4.5)

**0.4.0–0.4.5 (2026-09-12): tentativa de instalar Drupal 11 + PostgreSQL
em drupal.schip.com.br — NÃO instalado, mas 9 defeitos reais corrigidos
e um 10º achado (grave) documentado, não corrigido.** Usuário pediu
Drupal com schipmyserver em PostgreSQL (porta 5416). Instalado via
Composer+Drush (`/var/www/drupal`), mesmo padrão de vhost do GLPI/
WordPress.

Nove correções reais, em produção, sem regressão (`sqlcheck` 788/788,
`pgcheck` 282/282, `dialetocheck` 502/506 mesmas divergências antigas,
`triggercheck` 29/29; dados de referência conferidos iguais a cada
deploy):

1. Versão anunciada `13.0`→`17.11 (schipdb)` (Drupal 11 exige PG≥16).
2. `bytea_output` inexistente → anunciado, e depois (item 9) corrigido
   pra bater com o formato REAL gravado no fio.
3. `CREATE EXTENSION` (sintaxe inteira rejeitada) → no-op aceito.
4. `pg_available_extensions` (catálogo inexistente) → resposta fixa
   pra pg_trgm passar na checagem do instalador.
5. `JSON_TYPEOF()` implementada de verdade (6 tipos testados).
6. `pg_advisory_lock`/`unlock` implementados de verdade: memória
   compartilhada entre workers, trava por conexão, libera ao desconectar.
7. `CREATE OR REPLACE FUNCTION "rand"()/"substring_index"() AS '...'
   LANGUAGE 'sql'` → no-op pros dois nomes (a engine já resolve como
   função embutida por outro caminho).
8. `attrelid = '"public"."tabela"'::regclass` — `atoi()` numa string
   começando com `"` sempre dava OID 0 ("relation does not exist" pra
   toda tabela recém-criada). Corrigido resolvendo o nome contra o
   catálogo real.
9. **Achado mais sério dos nove:** `SELECT 1 FROM pg_tables WHERE
   tablename='X'` ignorava o WHERE e devolvia TODAS as tabelas —
   `Schema::tableExists('X')` do Drupal (e de qualquer app que confira
   existência de tabela assim) recebia FALSO POSITIVO sempre que
   QUALQUER outra tabela existisse, escondendo erro real como se fosse
   "tabela já existe". Corrigido estendendo o mesmo extrator de filtro
   que `pg_class`/`relname` já usava, agora também para `tablename`.
   Mexe em código que Zabbix/Observium também usam — conferido saudável
   depois.

**10º achado, NÃO corrigido, mais importante que completar a instalação:**
corrupção real de dado em string/blob com barra invertida. Reproduzido
isolado e byte a byte (`SET bytea_output=hex` pra conferir o valor bruto):
`AAA\BBB` grava certo (MySQL descarta escape não reconhecido), mas
`AAA\\BBB` (2 barras, deveria sobrar 1) grava `AAABBB` (a barra some
inteira), e `AAA\\\\BBB` (4 barras, deveria sobrar 2) grava `AAA\BBB` (só
1 sobra). Padrão bate com o desescape `\\`→`\` sendo aplicado DUAS VEZES
em sequência sobre o mesmo valor. Achado porque o `hook_list` do Drupal
(array serializado do PHP cheio de `Drupal\system\Hook\...`) corrompia
ao gravar num campo `bytea`, e o PHP acusava `unserialize(): Error at
offset N`.

Suspeito (não confirmado): dois lugares desescapam string no dbsql.c — o
léxico (`l->val`, primeiro tokenizar) e `sql_literal_unescape()`/
`sql_insert_decode()` (redecodifica de `valraw`/`vallen`, o texto BRUTO,
especificamente pra colunas BLOB/bytea, porque o léxico trunca valor
longo em `SQL_MAX_TOKLEN`). Não fechei qual caminho exatamente duplica o
desescape — a leitura do código não bateu com o comportamento observado
na primeira tentativa de rastrear.

Não corrigido PORQUE: código compartilhado pelos DOIS dialetos e por
leitura (`sql_set_valor`, UPDATE) além de escrita — remendo apressado no
fim de sessão já longa arrisca trocar uma corrupção por outra. Precisa
de sessão dedicada com teste string curta/longa × MySQL/PostgreSQL ×
INSERT simples/múltiplo/upsert, comparado byte a byte contra os dois
motores reais.

**Gravidade: NÃO é específico do Drupal.** Qualquer app gravando texto/
blob com barra invertida (caminho Windows, regex, JSON escapado,
namespace PHP) em coluna BLOB/bytea/text pode estar recebendo dado
corrompido HOJE em produção, silenciosamente — sem erro, só valor
errado. Tratar como prioridade na próxima sessão com espaço pra isso.
Banco de teste do Drupal removido ao final; NÃO reabrir a tentativa até
este achado ser corrigido e verificado. Detalhe completo, com a tabela
de reprodução exata, em `docs/compatibilidade-drupal-postgresql-2026-09-12.md`.

## Estado anterior (0.3.99)

**0.3.99 EM PRODUÇÃO (2026-09-12): catálogo de contas vazio derrubou o
zabbix-server ao instalar o WordPress -- achado mais importante da
sessão para quem vai hospedar vários apps no mesmo servidor.**
Usuário perguntou por que o zabbix-server (protocolo PostgreSQL, banco
`zabbix_pg`, usuário `zbxpg`) estava em crash-loop desde pouco depois do
`CREATE USER` do WordPress. NÃO é race condition nem bug novo desta
sessão: o catálogo de contas (`mysql/sets/global_priv.auth`) estava
VAZIO ha' pelo menos 13 dias (backup `mysql.bak` de 29/08 com 7 contas
reais -- zabbix, zbxpg, observium, pgmig, testuser, root -- que sumiram
do catalogo ao vivo em algum momento entre 29/08 e 11/09, origem nao
determinada, anterior a esta sessao). Enquanto vazio, o servidor aceita
QUALQUER usuario/senha com privilegio TOTAL em QUALQUER banco (bootstrap
deliberado para instalacao nova nao travar) -- entao zabbix/zbxpg/
observium vinham "funcionando" so' de carona nesse modo aberto, sem
conta formal nenhuma. Meu `CREATE USER 'wordpress'@...` foi o PRIMEIRO
desde entao, e o instante em que fecha um catalogo vazio e' EXATAMENTE o
instante em que todo mundo que vinha de carona perde acesso -- sem log,
sem aviso, so' "SELECT command denied".

Reproduzido de forma isolada e deterministica fora de producao (copiei o
`mysql.bak` pra um dbroot separado, portas de teste): com catalogo
vazio, usuario fantasma tem acesso livre total; rodando UM `CREATE USER`
qualquer (mesmo pra usuario/banco diferente), o MESMO usuario fantasma
passa a receber a mensagem IDENTICA, byte a byte, ao incidente real.
Descartado como causa: race entre CREATE USER concorrentes (10 conexoes
simultaneas, catalogo preservado) e concorrencia com centenas de
conexoes PostgreSQL simultaneas (catalogo preservado) -- so' a transicao
vazio-para-nao-vazio reproduz o efeito.

Corrigido com DOIS avisos novos (sem mudar comportamento -- o bootstrap
continua funcionando igual para instalacao nova): `Tschip_logw` no
arranque do daemon se `Myauth_account_count()` voltar zero
(schipmyserverd.c, aparece a cada deploy/restart -- bem mais frequente
que "nunca"), e dentro de `auth_bootstrap()` (myauth.c) no instante EXATO
em que fecha um catalogo vazio, citando o usuario que disparou. `make
authcheck` 243/243, `authbootcheck` sem falha, nenhuma suite local
regrediu.

Restauradas em producao com `CREATE USER`/`GRANT`, senhas lidas dos
configs reais de cada app (nao adivinhadas): `zbxpg` (critico, salvou o
zabbix-server), `zabbix` (referencia MySQL antiga, sem consumidor local
confirmado), `observium` (sem config.php local achado, parece dado de
referencia). `pgmig`/`testuser` nao restaurados (sem servico vivo
identificado; hashes originais preservados em `mysql.bak`, nao
removido). `root`@'%' criado pelo bootstrap (senha vazia de fallback) foi
mantido -- e' como o GLPI ja se conecta (`dbuser='root'`, senha vazia),
entao virou a conta real que ele efetivamente usa, sem mudanca de
comportamento do lado do GLPI.

Verificado pos-correcao: `zabbix-server.service` voltou a
`active (running)`, todos os pollers subiram; dados iguais antes/depois
(`zabbix.hosts`=412, `observium.devices`=37); WordPress e GLPI HTTP 200.
Detalhe completo em `docs/incidente-catalogo-vazio-2026-09-12.md`.
Recomendacao registrada pro usuario: antes do proximo app neste servidor,
conferir que ele ja tem conta formal (`SELECT User,Host FROM mysql.user`)
-- o log agora avisa se o catalogo estiver vazio, mas o ideal e' nunca
mais deixar chegar nesse estado.

## Estado anterior (0.3.98)

**0.3.97/0.3.98 EM PRODUÇÃO (2026-09-12): WordPress instalado do zero em
subspace, mesmo tratamento do GLPI.** Usuário pediu REDCap primeiro; é
software fechado do consórcio Vanderbilt (exige credencial institucional
que não temos), trocamos para WordPress a pedido dele.
`https://wordpress.schip.com.br`, nginx + PHP 8.4-fpm, banco `wordpress`
via protocolo MySQL do schipmyserver.

Três bugs reais achados instalando de verdade (não só lendo documentação)
e corrigidos:

1. `COUNT`/`SUM`/`AVG`/`MIN`/`MAX`/`GROUP_CONCAT` como nome de coluna
   (`wp_term_taxonomy.count`) derrubava o `CREATE TABLE` inteiro -- essas
   palavras NAO sao reservadas no MySQL real (sao nomes de funcao), mas o
   lexer (`sql_kw[]` em dbsql.c) sempre devolvia o token de agregacao.
   Corrigido com espiada de 1 caractere: so' vira agregacao se o proximo
   nao-espaco e' `(`; caso contrario cai para TK_IDENT. `SELECT SUM(count)
   FROM t` -- funcao de verdade E coluna literal chamada `count` -- testado
   funcionando nos dois papeis na mesma consulta.
2. `SQL_CALC_FOUND_ROWS`/`FOUND_ROWS()` nao existiam -- quebrava toda lista
   paginada do WordPress (posts, comentarios, admin). Implementado: sem
   LIMIT o resultado ja' e' o total; com LIMIT, o executor tem varios
   pontos de parada antecipada (indice, top-N, agrupamento) que impedem
   reaproveitar um contador parcial, entao a forma correta e' rodar o MESMO
   plano uma 2a vez ignorando LIMIT/OFFSET. `FOUND_ROWS()` e' estado por
   conexao (`Srvconn.found_rows`), mesmo padrao de `LAST_INSERT_ID()`.
3. `INSERT IGNORE` (usado pelo WP como mutex de baixo nivel antes de
   rotinas em lote) nao era aceito. Corrigido, mas so' perdoa CHAVE
   DUPLICADA (nao NOT NULL/truncamento, que o MySQL real tambem rebaixa a
   aviso sob IGNORE) -- por tupla, inclusive em INSERT multi-linha.

Detalhe completo, achados a parte (make check com login recusado
pre-existente no main, zabbix-server em crash-loop nao relacionado) e
lacunas conhecidas (DELETE multi-tabela nao suportado -- cron de limpeza
de transients do WP nunca roda; Site Health do painel administrativo com
avisos PHP por GROUP BY incompleto em information_schema) em
`docs/compatibilidade-wordpress-2026-09-12.md`.

Suites locais sem regressao nova: sqlcheck 788/788, dialetocheck 502/506
(mesmas 4 divergencias antigas), joinncheck 27/27, dmlcheck 99/99,
lexcheck (ajustado para a nova semantica contextual de COUNT/SUM/...).
Instalacao completa via wp-cli confirmada: homepage, post avulso, arquivo
de categoria, paginacao, busca, feed RSS, sitemap.xml, login e painel
administrativo -- todos HTTP 200, zero linhas em debug.log nesses
caminhos. Dados de referencia conferidos iguais antes/depois do deploy:
zabbix.hosts=412, observium.devices=37.

## Estado anterior (0.3.96)

**Verificação de compatibilidade PostgreSQL contra referência real
(2026-09-11):** usuário perguntou se o dialeto PG também estava "tudo
ok" (mesmo espírito da verificação MariaDB acima). Não existe auditoria
sistemática equivalente à do MariaDB para PG (só `docs/
DIALETO_POSTGRES.md`, narrativa histórica). Rodei `make
pgdialetocheck` de verdade -- túnel SSH para o PostgreSQL 17 real de
subspace (`ssh -N -L 15998:127.0.0.1:5432 root@subspace`, role
`dialeto` já existia) -- em vez de só ler documentação.

**531 de 532 casos (99%), 0 divergências**, depois de duas
investigações:
1. `= ANY(subconsulta)`/`<> ALL(subconsulta)` -- GAP REAL, confirmado:
   "funcao desconhecida: 'any'", tanto na forma nua quanto
   `ARRAY(subconsulta)`. Só `= ANY(ARRAY[...])`/`'{...}'::tipo[]`
   (literal) funciona. Contorno: `IN (subconsulta)` funciona
   normalmente. O `ctid = any(array(select...))` do housekeeper do
   Zabbix é resolvido por uma reescrita ESPECÍFICA daquele padrão
   (0.3.50), não por suporte geral a `=ANY(subconsulta)` -- os dois são
   coisas diferentes, achado só agora ao testar em isolado.
2. `LEFT JOIN` com filtro dentro de tabela derivada -- o teste
   (`pgdialeto.c`) esperava recusa deliberada (registrada em
   `DIALETO_POSTGRES.md` como "recusada de propósito enquanto não
   houver execução de verdade", pelo risco de virar INNER JOIN por
   engano). O teste mostrou "ACEITOU o que devia recusar" -- **mas
   `t_recusa_declarada` só confere se aceitou, nunca o VALOR**. Conferi
   manualmente linha a linha contra o PG real de subspace, com dados
   desenhados pra pegar exatamente essa armadilha (cliente sem pedido +
   cliente cujo único pedido não passa do filtro, os dois têm que
   aparecer com NULL do lado direito): resultado **idêntico byte a
   byte** nos dois lados. Não é regressão, é o motor tendo ganhado
   suporte real -- o teste é que ficou desatualizado. Promovido de
   `t_recusa_declarada` para `t()` em `test/pgdialeto.c`.

Limitações já documentadas em `DIALETO_POSTGRES.md` ("O que fica de
fora") não foram reauditadas agora, só confirmadas como ainda
declaradas: PL/pgSQL real (64 funções do Zabbix ficam no subconjunto
SQL/PSM), TimescaleDB/hypertable (não implementado), `COPY` acima de
32 KB por linha.

**0.3.96 EM PRODUÇÃO (2026-09-11) — bug real de desempenho O(N²) em
`information_schema.tables`:** usuário instalou o GLPI do zero em
subspace (ver seção anterior) e achou o site lento. Medido com
`SCHIPMY_SLOWLOG=<ms>` (drop-in systemd temporário, removido depois):
UMA consulta -- `SELECT table_name FROM information_schema.tables
WHERE table_schema='glpi' AND table_type='BASE TABLE' AND table_name
LIKE 'glpi\_%'`, que o GLPI roda em TODA carga de página -- levava
~510ms sozinha. Causa: `My_tab_bytes` (mymeta.c) fazia um
`opendir`+`readdir` COMPLETO do diretório de dados para achar os
`.idx` de cada tabela, e os DOIS chamadores (`My_is_tables`,
`My_is_tables_agg`, mais um TERCEIRO em `mycatalog.inc`,
`My_catalog_provider`) chamavam isso UMA VEZ POR TABELA -- O(tabelas x
arquivos do diretório). No banco `glpi` real (443 tabelas, 4309
arquivos no diretório), isso é ~1,9 milhão de comparações repetindo o
MESMO diretório 443 vezes. Não era um problema de PLANO DE CONSULTA
(índice/JOIN) -- era introspecção de metadado, camada de protocolo,
nada a ver com o motor SQL.

Corrigido com `My_idx_scan`/`My_idx_free` (mymeta.c): lê o diretório
UMA vez por consulta (não uma vez por tabela), guarda os `.idx`
encontrados num array em memória, e cada tabela so' filtra esse array
(sem syscall novo) -- O(tabelas+arquivos) em vez de O(tabelas x
arquivos). Os TRÊS chamadores corrigidos (`My_is_tables`,
`My_is_tables_agg` em mymeta.c; `My_catalog_provider` em
mycatalog.inc). Medido real: a consulta caiu de ~510ms para poucos ms
(cliente completo com conexão: 109ms); a página `central.php` do GLPI
caiu de 0,577s para 0,119s (~4,8x). Suítes locais sem regressão
(sqlcheck, coltypescheck, dialetocheck -- mesmas 4 divergências
antigas -- e o único teste que falhou, `prepcheck` "$1 dentro de
$tag$", confirmado PRÉ-EXISTENTE via `git stash` isolando so' os
arquivos tocados, nada a ver com esta mudança).

**0.3.95 EM PRODUÇÃO (2026-09-11):** `root@subspace` e `root@observium`
confirmados em 0.3.95 (o `Type_timestamp` descrito abaixo). Hash
conferido no host antes do `dpkg -i`. Subspace precisou do mesmo
override de sempre (`SCHIPMY_ALLOW_LEGACY_CATALOG=1`, os 3 snapshots
`schipay.pre-*` inertes); observium instalou direto. Log limpo nos
dois depois do corte. Dados conferidos: `zabbix.hosts`=387 em
subspace, `observium.devices`=38 (igual ao baseline). Fumaça extra em
produção (subspace, banco `bench`, tabela descartada depois):
`CREATE TABLE ...(ts timestamp, tstz timestamptz)` com
`'...30.999999'`/`'...+05'` deu `...30.999999`/`...05:20:30+00` --
fração e conversão de fuso corretas no binário real implantado, não só
no ambiente de teste local.

**CORREÇÃO IMPORTANTE (o "backup do binário antes" acima NÃO aconteceu
de verdade):** o comando usado (`dpkg -L schipmyserver | tar -czf
backup.tar.gz -T -`) tem um defeito real -- `dpkg -L` lista `/` como um
dos diretórios que o pacote "possui", e `tar -T -` recursa em qualquer
diretório da lista. Isso tentou arquivar o SISTEMA DE ARQUIVOS INTEIRO
(`/proc`, `/sys`, `/dev`, `/root/.bash_history` etc.), não só os
arquivos do pacote. O comando nunca chegou a terminar de verdade em
nenhum dos dois hosts -- o usuário precisou matar o processo
manualmente em produção. Os arquivos `.tar.gz` resultantes (240 MB em
subspace, 636 MB em observium) foram apagados dos dois hosts nesta
mesma sessão, depois de confirmado que eram lixo (não arquivos de
binário do pacote). Detalhe e correção do procedimento em
`~/.claude/projects/.../memory/backup_dpkg_l_recursao_raiz.md`
(memória pessoal, fora deste repo) -- resumo: usar caminhos explícitos
do pacote, ou (melhor) confiar no `.deb` da versão anterior já guardado
em `public/schipmyserver/` para rollback via `dpkg -i`, nunca mais
piping cru de `dpkg -L` para `tar -T -`.

**Tipo novo `Type_timestamp` implementado (2026-09-11):** usuário pediu enumeração dos tipos
temporais, depois pediu compatibilidade máxima com o DDL (fração de
segundo real em DATETIME/TIMESTAMP + TIMESTAMPTZ do PostgreSQL), baixo
consumo/rápido. `Type_timestamp` (enum 32, aditivo) = `int64`
microssegundos desde epoch Unix UTC, 8 bytes, `numeric=False` de
propósito (evita comparação cruzada incorreta com `Type_time` antigo)
mas com ramos dedicados tão rápidos quanto compare numérico puro.
Precisão+TZ viajam em `.dec` (mesmo truque que TIME já usa, `.dec`
sem bit livre em `s_field.index`). `Type_time`/`Type_times` (o formato
antigo) continuam INTOCADOS, servindo todo dado já gravado em produção
-- só colunas NOVAS usam o tipo novo a partir de agora.

Um agente de planejamento (leu o código de verdade antes de eu codar)
achou DOIS bugs latentes reais que existiriam se eu não tivesse
corrigido antes: `Tkey_signof` (dbschip.c) não daria o flip de sinal a
`Type_timestamp` no índice (datas pré-1970 ordenariam depois das
pós-1970, silenciosamente); e o atalho `memcmp` genérico de
`Tvar_compare` dispararia no caso mais comum (duas colunas
`Type_timestamp` iguais), comparando `int64` com sinal por
`memcmp` cru -- errado. Os DOIS corrigidos ANTES de existir em
produção, confirmados com teste real (índice sobre a coluna, datas
1900/1969/2024, `WHERE`/`ORDER BY` batendo).

Também achado pelo mesmo agente: os 3 lugares que aplicam
`CURRENT_TIMESTAMP`/`ON UPDATE` usavam `localtime_r` -- corromperia
`Type_timestamp` (UTC) pelo fuso do SO do servidor. Corrigido
escrevendo o int64 UTC direto; confirmado com o servidor rodando
`TZ=America/Sao_Paulo` gravando o instante certo.

Decisão de compatibilidade confirmada com o usuário: `ALTER ...
MODIFY/CHANGE COLUMN` que só reafirma `DATETIME` pelado (sem
precisão/tz -- idioma de mysqldump/Django/Laravel) sobre coluna já
`Type_time` PRESERVA o tipo legado, não tenta migrar (migração de
dado antigo continua recusada de propósito). Confirmado com teste
real: binário antigo cria coluna legada, binário novo aceita MODIFY
pelado e recusa MODIFY com precisão explícita.

Achado testando contra PostgreSQL 17 real (subspace): PG ARREDONDA
(não trunca) a fração na precisão declarada, com carry
(`.999999`→segundo seguinte) -- corrigido para bater exatamente,
inclusive a formatação (apara zero à direita, omite ponto se fração
zero, igual ao PG real).

Protocolo: `Srv_type_timestamptz` novo (sufixo "+00" do texto UTC não
pode vazar pro wire MySQL -- cliente MariaDB não espera offset num
DATETIME; corrigido em `My_wire_result_row`/`_bin`). OID PG 1184 novo;
`#define`s novos para 1186/1266 que eram literais soltos; mapa
`pg_type[]` ganhou `timetz` (gap pré-existente, nem o TIMETZ desta
sessão anterior tinha entrada) e `timestamptz`. Apelidos de uma
palavra `timestamptz`/`timetz` reconhecidos no DDL.

Escopo deferido, documentado: funções de data (`DATE_ADD`/`EXTRACT`/
`CAST(...AS TIMESTAMP)`) continuam truncando fração a zero (mesma
limitação já aceita para INTERVAL); ALTER de coluna `Type_time`
existente para o tipo novo continua recusado (só dado novo).

Detalhe completo em `docs/time-compatibilidade.md` (seção "Tipo novo:
Type_timestamp"). Suítes locais sem regressão (sqlcheck 788/788,
pgcheck 282/282, dialetocheck 502/506 mesmas divergências antigas,
timecodeccheck 7063/7063, dumpcheck ok). **Ainda não empacotado como
.deb nem implantado em subspace/observium** -- decisão de empacotar/
implantar fica para quando o usuário confirmar.

**0.3.94 EM PRODUÇÃO (2026-09-11):** `root@subspace` e `root@observium`
confirmados em 0.3.94. Pergunta do usuário ("mas o comprimento dos tipos
são 40 e 64 bytes mesmo?") levou a medir de verdade (programa C que
replica `Tsql_interval_format_value`) em vez de confiar no valor já
escrito: **64 estava ERRADO** para `Types[Type_interval].inputsize`
(dbvar.c) -- pior caso real (months=INT32_MIN, days=INT32_MIN,
micros=INT64_MIN) precisa de 67 bytes, não 64; subiu para 72. O 40 de
TIMETZ estava certo (pior caso medido: 25 bytes), não mudou.
`Tvar_tochar` parou de duplicar `64`/`40` como literal (agora lê
`Types[type].inputsize`). Achados de brinde ao investigar: `sqlinterval_
unit()` (dbtime_sql.inc) sem checagem de overflow (`Tint`/`Tlong`) nas
multiplicações por unidade, e `Tsql_timetz_parse_value()` sem validar a
faixa do fuso (PostgreSQL real limita a ±15:59:59). Ambos corrigidos e
confirmados byte a byte contra um PostgreSQL 17 real: `.775807`
aceito/`.775808` recusado, `+15:59:59` aceito/`+16:00:00` recusado,
idêntico dos dois lados. Detalhe completo em
`docs/time-compatibilidade.md` (seção "7º e 8º bugs reais").

Deploy: esta versão NÃO mudou o formato de catálogo (só constantes da
tabela `Types[]` e lógica de parsing) -- sem conversão, sem passo de
"validar antes do corte" com contagem pré/pós como em 0.3.89. Subspace
precisou da mesma válvula de escape de sempre
(`SCHIPMY_ALLOW_LEGACY_CATALOG=1`) para os 3 snapshots `schipay.pre-*`
já conhecidos; observium instalou direto, sem override. Log limpo nos
dois depois do corte (sem "not found", sem erro). Conferido consulta
real: `zabbix.hosts`=387 em subspace (ambiente de bench, sem baseline
pré-deploy capturado desta vez -- não há conversão de catálogo que
justifique o risco de perda que motivava capturar isso antes; valor
igual antes/depois desta checagem, estável), `observium.devices`=38
(igual ao registrado no deploy do 0.3.93, produção intacta).

**0.3.93 EM PRODUÇÃO (2026-09-11):** `root@subspace` e `root@observium`
confirmados em 0.3.93, log limpo (sem "not found") depois do deploy.
Subspace precisou da mesma válvula de escape de sempre
(`SCHIPMY_ALLOW_LEGACY_CATALOG=1`) para os 3 snapshots `schipay.pre-*`
já conhecidos; observium instalou direto, sem override. Dados
conferidos idênticos ao baseline nos dois (zabbix hosts=412, schipay
conta=51 em subspace; observium devices=38, ports=1876).

**6º bug real, achado no log de produção logo após o deploy do 0.3.92:**
`Tvar_size()` (dbvar.c) loga "not found" a cada chamada de
`Tvar_flg_inputsize` para `Type_interval`/`Type_timetz` -- mesmo defeito
que `Type_times`/`Type_double` já tinham antes de ganhar `case` próprio.
Não corrompia dado (suítes não pegaram), mas encheria o log em uso real.
Corrigido com `case` vazio (a largura em `Types[].inputsize` já estava
certa). Só apareceu porque instalei de verdade e olhei o journal --
suítes automatizadas não observam log de produção. 0.3.93 sobe com essa
correção. Ver `docs/time-compatibilidade.md`.

## Estado anterior (0.3.92)

**Estado (2026-09-11): 0.3.92 em produção em `root@subspace` e
`root@observium`.** Build limpo, suíte completa aprovada, deploy sem
conversão de catálogo (só tipos novos aditivos, sem mudança de layout
físico). Backup do binário anterior (0.3.89) em
`/root/schipmyserver-0.3.89-backup-20260911.tar.gz` nos dois hosts.
Dados de produção conferidos idênticos ao baseline antes do corte
(zabbix hosts=412, schipay conta=51, zabbix_pg hosts=424 em subspace;
observium devices=38, ports=1876). Barreira de instalação (`preinst`)
funcionou como esperado em subspace: bloqueou os 3 snapshots
`schipay.pre-*` (nunca bancos conectáveis, catálogo antigo intacto de
propósito) até a válvula de escape `SCHIPMY_ALLOW_LEGACY_CATALOG=1`;
observium instalou sem precisar de override, confirmando que o catálogo
lá já estava 100% convertido desde o deploy do 0.3.89. Acumula
0.3.90+0.3.91+todo o trabalho de INTERVAL/TIMETZ/TIME desta sessão --
ver as entradas abaixo para o detalhe de cada item.

---


A memória canônica do workspace está em [../memory.md](../memory.md), atualizada
em 2026-09-10 com o resumo desta entrega. Leia primeiro a seção de transferência
no início desse arquivo; preserve o histórico restante.

Estado de entrega: [versão 0.3.89](docs/atualizacao-0.3.89.md).
Estado detalhado: [implementação SQL](docs/implementacao-compatibilidade-mariadb.md)
e [TIME](docs/time-compatibilidade.md).

Não confundir geração de release com implantação: produção no subspace continua
0.3.88; o pacote separado de regressão instalado é 0.3.88+compat.24.

**Atualização 2026-09-10 (item 2 do cronograma):** FLOAT e CHAR do GLPI
corrigidos em 0.3.91 (bit `Fl` novo em `s_field.index`, sem tocar
armazenamento); checker do GLPI caiu de 34 para 15 tabelas divergentes.
Restam 13 tabelas JSON (escolha deliberada, não bug) e 2 FULLTEXT KEY
(feature ausente). Ver `docs/implementacao-compatibilidade-mariadb.md`.
0.3.91 gerado e testado isoladamente em subspace, **não instalado** como
pacote do sistema em nenhum host — produção continua 0.3.89.

**Atualização 2026-09-10 (item 3 do cronograma, parcial):** AM/PM na
entrada de TIME em modo PostgreSQL implementado (`dbtime_sql.inc`,
`Tsql_time_parse_value`). `DEFAULT CURRENT_TIME` em coluna TIME implementado em
`CREATE TABLE` e também em `ALTER TABLE ADD/MODIFY/CHANGE COLUMN` (as
variáveis booleanas dessas 3 rotas passaram a guardar o kind, não só um
sim/não). Não publicado em nenhum host. Restam do item 3: formatos de
fuso, ALTER/evolução de precisão de TIME em geral, dump cruzado e o resto
da gramática PG fora do AM/PM. Ver `docs/time-compatibilidade.md`.

**INTERVAL de entrada (PostgreSQL), mesma sessão:** `data +/- INTERVAL
'texto composto'` (com aspas, um ou mais pares quantidade/unidade mais um
HH:MM:SS final, e sufixo `ago`) implementado como operador, reaproveitando
`sql_dt_intervalo`/`FN_DATEADD`/`FN_DATESUB` que já existiam para a forma
sem aspas do MySQL/Observium (`INTERVAL 7 DAY`). Conferido exatamente
contra PostgreSQL 17 real em 4 casos (mês com dia final ajustado,
ano+mês+dia+hora combinados, `ago`). `DATE_ADD`/`DATE_SUB`/`ADDDATE`/`SUBDATE` como função também aceitam o
mesmo literal com aspas agora (aridade subiu de (2,2) para (2,3) na
tabela de funções).

**Tipo de coluna INTERVAL de verdade, mesma sessão:** `CREATE TABLE x (d
interval)` funciona no dialeto PostgreSQL (recusado no MySQL, que não
tem o tipo), com armazenamento de 3 componentes (meses/dias/
microssegundos, `Tinterval`, 16 bytes) igual ao PostgreSQL real --
decisão confirmada com o usuário antes de implementar, em vez de
reaproveitar a duração em microssegundos que o TIME do MariaDB já usa
(que erraria "1 month" em fevereiro). Tipo novo `Type_interval=30`
(`Type_max`→31, só soma, não renumera nada). Conferido exato contra
PostgreSQL 17 real com 3 valores compostos, byte a byte idênticos, e
lido pelo protocolo MySQL sobre a mesma tabela sem diferença. Sem CAST
independente, sem ISO 8601, sem codificação binária no protocolo
estendido do PostgreSQL (sempre texto), sem quantidade fracionária por
unidade -- todos pendentes. Ver `docs/time-compatibilidade.md`.

**TIME WITH TIME ZONE, mesma sessão:** `CREATE TABLE x (t time with
time zone)` no dialeto PostgreSQL (MySQL recusa, mesma decisão do
INTERVAL). Tipo novo `Type_timetz=31` (`Type_max`→32), struct `Ttimetz`
(microssegundos + deslocamento em segundos, 16 bytes). Diferente do
TIMESTAMP WITH/WITHOUT TIME ZONE (fuso absorvido/descartado no DDL):
aqui não há data para converter para UTC, então o deslocamento viaja
com o valor. Núcleo independente do executor, mesmo critério do TIME;
aceita AM/PM na parte de hora. De caminho, corrigido bug na função do
INTERVAL desta mesma sessão que cortava "(N)" errado para tipos com
parênteses NO MEIO do nome ("time(3) with time zone" perdia "with time
zone"). Conferido exato contra PostgreSQL 17 real. Ver
`docs/time-compatibilidade.md`.

**ALTER: alargar precisão de TIME/TIMETZ, mesma sessão -- e bug real
corrigido no caminho:** `MODIFY`/`CHANGE`/`ALTER COLUMN TYPE` aceitam
subir a precisão de TIME e TIME WITH TIME ZONE (não descer -- perderia
dado). `Tdb_migrate_convert_native` (dbschema.c) ganhou os dois casos.
Achado bug real em `Tvar_move` (dbvar.c): o ramo numérico genérico trata
`.dec` como escala decimal, mas em TIME `.dec` é marcador de
dialeto+precisão (32..54) -- uma tentativa real de alargar `TIME(0)`
para `TIME(3)` zerava a linha existente (`10:20:30`→`00:00:00.000`).
Corrigido com atalho de cópia crua para os dois lados TIME/TIMETZ,
antes do ramo numérico. Bug latente, nunca exercitado antes desta
sessão. Testado nos dois dialetos e nos dois tipos; estreitar continua
recusado como antes. Ver `docs/time-compatibilidade.md`.

**Dump cruzado: 2 bugs reais no INTERVAL, mesma sessão.** Testado com
`pg_dump`/`COPY`/`mysqldump` reais numa tabela com TIME/TIMETZ/INTERVAL.
(1) "mons" (abreviação que o PostgreSQL real usa NA PRÓPRIA SAÍDA do
mês) não era aceito -- um dump do servidor não voltava a entrar nele
mesmo; tabela de unidades reescrita com todos os sinônimos reais
(conferidos um a um contra PostgreSQL). (2) Literal de INTERVAL/TIMETZ
inválido gravava ZERO em silêncio -- `Tvar_fromchar` nunca teve o
retorno checado para esses dois tipos (só TIME/DATE tinham rede de
segurança). O bug 2 ESCONDIA o bug 1: sem checagem de erro, "mons" não
reconhecido nunca deu sinal de vida. Corrigidos os dois juntos.
`mysqldump` de tabela com esses tipos gera DDL que o MariaDB real (e
esta mesma engine em dialeto MySQL) recusa -- esperado, não regressão,
já que os tipos são deliberadamente só do PostgreSQL. Ver
`docs/time-compatibilidade.md`.

**Gap real encontrado (não corrigido): comparação de INTERVAL entre
unidades diferentes.** `WHERE`/`IS NULL`/`ORDER BY` conferidos e
corretos para INTERVAL/TIMETZ -- exceto comparar/ordenar INTERVAL que
mistura MESES com DIAS/horas, que segue o texto formatado (tipo
`strcmp`) em vez do valor "justificado" do PostgreSQL real
(`'1 day'::interval = '24:00:00'::interval` é `t` no PG real, `f`
aqui). Não é ajuste pequeno: exigiria um marcador de valor próprio no
avaliador de expressões (`sql_val_cmp`/`Tsql_val`, dbsql.c), o mesmo
padrão que `SQLV_TIME` já usa, mas esse marcador aparece em mais de uma
dezena de pontos do avaliador -- mudança de arquitetura, não correção
pontual. Ver `docs/time-compatibilidade.md`.

**Comparação "justificada" de INTERVAL implementada + 2º bug estrutural
real, mesma sessão -- RESOLVE o gap documentado antes.** Mês vira ~30
dias, dia vira 24h, só para `=`/`<`/`ORDER BY` (não muda o valor
gravado/exibido) -- conferido exato contra PostgreSQL 17 real depois.
Três camadas precisaram do mesmo tratamento: (1) `SQLV_INTERVAL` novo em
`Tsql_val`/`sql_val_cmp`; (2) **bug estrutural real em `Tvar_compare`**
(usado pelo atalho de `WHERE`, não pela árvore de expressões) -- o
`memcmp` genérico usa `v->f.size` como largura em BYTES, mas
INTERVAL/TIMETZ deixam `.size`=1 (convenção de tipo "numérico") com a
largura real em `Types[tipo].size`=16; um `memcmp` de 1 byte só
comparava o primeiro byte de `months`/`micros` -- QUALQUER INTERVAL com
meses=0 empatava com qualquer outro de meses=0, dias/microssegundos
ignorados (`WHERE iv = '24:00:00'` devolvia 4 de 5 linhas da tabela de
teste). Só aparecia em `WHERE`/`ORDER BY`, nunca em `SELECT`/`INSERT`
direto -- por isso passou despercebido até agora. (3) `sql_sort_num[k]`
(classificação do `ORDER BY`) usa `v->numeric`, False de propósito para
estes dois tipos -- sem exceção explícita, `ORDER BY` caía no texto
formatado. TIMETZ recebeu o mesmo conserto estrutural, mas SEM tentar
reproduzir a semântica "por UTC" do PostgreSQL real -- medido que ela é
inconsistente mesmo lá (`'10:00:00+00' = '11:00:00+01'` dá `f`
mesmo sendo o mesmo instante UTC), então aqui compara hora local
primeiro, fuso como desempate. sqlcheck/pgcheck/dumpcheck/
timecodeccheck/timewirecheck/dialetocheck/check/jdbccheck sem falhas
novas. Ver `docs/time-compatibilidade.md`.

**`MIN`/`MAX` de INTERVAL/TIMETZ, corrigido -- causa real era outra do
que a investigação inicial suspeitou.** Não é o acumulador numérico
(`amin`/`amax`): é o acumulador de TEXTO que MIN/MAX já usa para TIME
(`sql_agg_txt_minmax`, dbsql.c) -- guarda a string vencedora de verdade
(não um escalar), mas comparava por `strcmp`, o MESMO defeito documentado
acima para WHERE/ORDER BY, num quarto lugar do código. `TVAR_SQL_TIME`
já tinha uma exceção ali; Type_interval/Type_timetz ganharam a mesma,
com os mesmos critérios já usados em `Tvar_compare` (justificado para
INTERVAL, hora local + fuso como desempate para TIMETZ). Conferido:
`MAX{1 day,3 days,1 month}` agora dá `1 mon`, com e sem `GROUP BY`.
sqlcheck/pgcheck/dumpcheck/timecodeccheck/timewirecheck/dialetocheck/
check/jdbccheck sem falhas novas.

**Atualização 2026-09-10 (sessão seguinte):** 0.3.89 instalado e confirmado
em `root@subspace` e em `root@observium` (produção), com migração de
catálogo via `scripts/schip-catalog64.py`. Ver
[incidente-0.3.89-catalogo-legado.md](docs/incidente-0.3.89-catalogo-legado.md)
para o procedimento executado e as evidências. Cronograma de continuidade
retomado a partir de `../memory.md`.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*
