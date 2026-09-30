<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Dialeto PostgreSQL — decisões de arquitetura

**Atualização de 2026-09-06:** compat15 instalado no subspace. pgcheck passou
264 verificações locais; PREPARE e exportação/restauração foram repetidos
com o pacote instalado. Os marcos e números antigos abaixo são históricos;
o estado consolidado está na [auditoria](references/7585e95a-compat_audit.md).

Clientes validados: `psql`/libpq e o pgjdbc
(o driver do DBeaver) conectam por SCRAM-SHA-256, consultam pelo protocolo
simples e pelo estendido, introspectam (`\dt`, `\d`, `getTables`,
`getColumns`) e escrevem — na mesma instância que continua servindo MySQL,
sobre os mesmos dados e as mesmas contas. A matriz também cobre
`RETURNING`, `SERIAL`/`BIGSERIAL`, funções SQL simples, triggers e tipos
comuns de dump (`JSONB` e arrays como armazenamento textual).

```bash
SCHIPMY_PORT=3316 SCHIPMY_PG_PORT=5416 schipmyserverd -s segredo
psql "host=... port=5416 user=pg dbname=teste sslmode=disable" -c '\dt'

make pgcheck     # 264 verificacoes na validacao local do compat15
make jdbccheck   # 28 verificacoes contra o pgjdbc oficial
SCHIPMY_PGTRACE=1 schipmyserverd ...   # registra toda consulta recebida
```

**Limites registrados na versão inicial:** `\d+`, `CancelRequest`, parâmetro binário de
`numeric`/`date`/`timestamp`, operadores nativos de `JSONB`/array, advisory
locks reais e CTE recursiva genérica. Todos recusados com erro declarado, ou
respondidos como compatibilidade explícita quando o cliente só precisa de
catálogo vazio. Essa lista não descreve o estado completo do compat15:
CTE recursiva, LATERAL e operações JSON/arrays receberam implementações e
regressões posteriores, detalhadas na auditoria.

No compat15, NOT NULL explícito em INSERT/UPDATE retorna `23502`, PREPARE
aceita LIMIT/OFFSET parametrizados e information_schema.tables, e pg_dump
expande os padrões de `-t/-T` para OIDs. Atributos, defaults, índices e
triggers respeitam a seleção; COPY conserva schema e nomes citados.
`make pgdumpselectcheck` verifica inclusive restauração de CHECK NOT VALID.
Os demais provedores de catálogo continuam parciais; o provedor CHECK
permanece limitado a 256 restrições visíveis por consulta.

**Acrescentado depois (2026-08-28), com regressão em `make pgcheck`:** cast
posfixo `::`, concatenação `||`, `ILIKE`, `ON CONFLICT ... DO NOTHING|DO
UPDATE`, `DISTINCT ON (expr, ...)`, `LIKE` sensível a caixa e divisão inteira
truncando. Os detalhes de cada um estão nas seções 10.1 e 10.2 do
[MANUAL.md](MANUAL.md); o que importa aqui é o princípio que os quatro
primeiros seguem — **nenhum motor novo**:

- `::` vira o mesmo nó `FN_CAST` de `CAST(x AS tipo)`;
- `||` vira uma chamada de `concat()`, e a escolha entre concatenação (PG) e
  `OR` (MySQL) é do **lexer**, pelo dialeto da conexão;
- `ILIKE` é token próprio porque `LIKE` passou a diferenciar caixa **só** no
  dialeto PostgreSQL — a decisão sai do operador e do dialeto, em
  `sql_like_nocase()`;
- `ON CONFLICT` cai no upsert do `ON DUPLICATE KEY UPDATE`: `excluded` do
  PostgreSQL e o alias de `VALUES ... AS mvalues` do MySQL 8 designam a mesma
  tupla.

Duas divergências dessa etapa foram tratadas nos lotes de compatibilidade:
divisão por zero no dialeto PG informa `22012`, e o alvo de ON CONFLICT
passou a ser validado contra índice. A auditoria registra os casos cobertos
e os limites; essas correções não significam equivalência integral do dialeto.

Baseline no momento da decisão: `make check` = 20 verificações, 0 falhas
(commit `fdac6e0`, versão 0.1.22).

---

## 1. Um binário, não dois

Servir os dois protocolos a partir do **mesmo executável**, com dois listeners
(3316 e 5416 no pacote) no mesmo laço de eventos.

### O motivo que decide

`Myauth_resource_init()` (`src/myauth.c:696`) cria o contador de recursos com
`mmap(MAP_SHARED|MAP_ANONYMOUS)` **antes do fork**, com mutex
`PTHREAD_PROCESS_SHARED` e robusto. É assim que `MAX_USER_CONNECTIONS`,
`MAX_QUERIES_PER_HOUR` e `MAX_CONNECTIONS_PER_HOUR` valem para o servidor
inteiro em vez de por worker.

Dois daemons separados = dois mapeamentos anônimos independentes. Um usuário
com `MAX_USER_CONNECTIONS 10` passaria a abrir 10 pelo MySQL **e** 10 pelo
Postgres, sem erro em lugar nenhum. Consertar isso num modelo de 2 processos
exigiria trocar o `MAP_ANONYMOUS` por `shm_open` nomeado, com ciclo de vida
próprio — complexidade nova para resolver um problema criado pela separação.

Vale em menor grau para o cache de grants revalidado por `stat` e para o
`flock` do dbslot.

### O que é compartilhado (não é só a libschip)

A `libschip` é o piso, não o compartilhado. O que os dois protocolos dividem
são ~2500–3000 linhas **deste repositório**:

| Neutro | Linhas aprox. |
|---|---|
| Pre-fork, epoll, supervisão, SIGTERM, config, TLS ctx | ~1100 de `schipmyserverd.c` |
| Pool de dbslot + `flock` | ~150 |
| Armazenamento de contas, grants, roles, opções, TLS por conta | ~900 de `myauth.c` |
| Contador de recursos em shm | ~120 |
| Ponte de trigger/access/cancel com a engine | ~80 |
| Modo CLI (`mycli.c`) | 364, já é protocol-free |

Duplicar seria insustentável; extrair para uma `.a` compartilhada entre dois
binários dá o mesmo trabalho de refatoração **sem ganhar nada em troca**.

### Não embarcar o Postgres quando não se quer

`-DSCHIP_PG` no Makefile; o listener PostgreSQL só se registra se compilado e
se `SCHIPMY_PG_PORT` estiver definido. O listener MySQL segue a mesma regra:
se `SCHIPMY_PORT` estiver definido sobe MySQL; se `SCHIPMY_PG_PORT` estiver
definido sobe PostgreSQL; se as duas estiverem definidas, sobem os dois.

---

## 2. Camadas

```
                    libschip.so  (engine, SQL, storage)
                          ↑
        src/srv*.c   daemon, epoll, TLS, dbslot, contas, ACL, shm
                     conhece só Srv_wire, nunca My_* nem Pg_*
                       ↑                        ↑
        src/my*.c  (827+598+494+299)     src/pg*.c  (novo)
```

Acoplamento a remover: **66 chamadas** a `My_send_*`/`My_result_*` em
`schipmyserverd.c` e **18** em `myauth.c` na faixa de recursos/consulta
(linhas 700–1000). As outras 29 de `myauth.c` (>linha 1000) são o parser de
`CREATE USER`/`GRANT`/`SHOW GRANTS` — sintaxe MySQL, **permanecem** na camada
MySQL e não devem ser convertidas. O Postgres terá seu próprio `CREATE ROLE`
em `pgauth.c` sobre o mesmo armazenamento.

Divisão honesta de `myauth.c`: ~900 linhas neutras (storage + checks +
recursos) + ~550 MySQL (parser de DDL de usuário + plugins de handshake).

---

## 3. As três decisões de interface

### 3.1 Erro por identidade neutra, não por SQLSTATE

**Correção importante sobre a análise inicial:** o SQLSTATE *não* é moeda comum
entre os dois protocolos. O formato é o mesmo, os valores divergem em boa
parte das condições:

| Condição | MySQL | PostgreSQL |
|---|---|---|
| erro de sintaxe | 1064 / `42000` | `42601` |
| tabela inexistente | 1146 / `42S02` | `42P01` |
| banco inexistente | 1049 / `42000` | `3D000` |
| privilégio insuficiente | 1044 / `42000` | `42501` |
| senha inválida | 1045 / `28000` | `28P01` ✅ família igual |
| banco já existe | 1007 / `HY000` | `42P04` |
| recurso excedido | 1226 / `42000` | `53400` |
| não suportado | 1235 / `HY000` | `0A000` |

Passar SQLSTATE cru pela vtable espalharia valores MySQL no código neutro.
Também não serve mapear SQLSTATE→errno: a relação não é 1:1 (`42000` cobre
1064, 1044, 1235, 1049…) e clientes reais consultam `mysql_errno()`.

Portanto: **enum neutro de condição**, com tabela de tradução em cada camada.

```c
typedef enum {
    Srv_e_syntax, Srv_e_access_denied, Srv_e_db_access,
    Srv_e_unknown_db, Srv_e_no_db_selected, Srv_e_unknown_table,
    Srv_e_not_supported, Srv_e_db_exists, Srv_e_db_absent,
    Srv_e_resource_limit, Srv_e_unknown_var, Srv_e_internal,
    /* ... */
} Srv_errid;
```

Inventário real dos códigos hoje em uso (levantado do fonte, para dimensionar
o enum): 1235/HY000 (30 usos), 1044/42000 (9), 1064/42000 (11), 1142/42000
(4), 1396/HY000 (3), 1045/28000 (5), 1146/42S02 (3), 1049/42000 (3),
1959+1961/OP000 (3), 1008/HY000 (3), 1007, 1046/3D000, 1820, 1227, 1226,
1193, 1141, 1133.

### 3.2 Enum de tipo de coluna neutro

`Mycol.type` é `My_type_*` hoje. Vira `Srvcol` com `Srv_type_*`, e cada camada
mapeia (`My_type_long` de um lado, OID 23 do outro). `My_coltype()`
(`schipmyserverd.c:328`) — que traduz `Tvar` → coluna — passa a produzir o
tipo neutro.

Custo: zero no caminho quente. O tipo é calculado **uma vez por result set**
(no ramo de cabeçalho de `My_sqlrow`), não por linha.

### 3.3 Vtable de 5 a 7 funções

```c
typedef struct {
    Tint (*result_start)(Srvconn *, const Srvcol *, Tint ncols);
    Tint (*result_row)(Srvconn *, const Tchar **vals, const Tint *lens, Tint n);
    Tint (*result_end)(Srvconn *);
    Tint (*send_ok)(Srvconn *, Tulong affected, Tulong insert_id);
    Tint (*send_err)(Srvconn *, Srv_errid, const Tchar *fmt, ...);
} Srv_wire;
```

A superfície de emissão já é estreita — está só espalhada.

### 3.4 Struct de conexão

Manter **uma** struct (`Myconn` → renomear para `Srvconn`), com todos os
campos, ganhando um `const Srv_wire *wire`. Não fazer split base/derivada: o
churn de acesso a campo em todos os arquivos não paga. Campos MySQL-only
(`caps`, `seq`, `salt`) ficam inertes numa conexão PG.

**Fazer o rename `My_` → `Srv_` do núcleo neutro AGORA**, junto da extração,
antes de existir `pg*.c`. Depois é o dobro de churn, e fica-se com
`My_dbslot_open()` sendo chamado pelo servidor Postgres.

---

## 4. Plano de execução (cada passo compila)

| # | Passo | Estado |
|---|---|---|
| A | `srvwire.h`/`srvwire.c`: `Srv_errid`, `Srvcol`, `Srv_type_*`, `Srv_flg_*`, `Srv_wire`, fachada, `Srv_coltype` | **feito** (185+104 linhas) |
| B | `mywire.c`: vtable sobre os `My_*` + tabela errid→(errno,sqlstate). `c->wire = &My_wire` em `My_wconn_new` | **feito** (174 linhas) |
| C | Converter os pontos de `schipmyserverd.c` | **feito** — restam 0 em código |
| D | Converter os pontos neutros de `myauth.c` | **feito** — ver nota abaixo |
| E | Rename `My_` → `Srv_` no núcleo neutro | **feito** (389+/389−, rename puro) |
| F | Virtualizar entrada, handshake, despacho e estado por conexão | **feito** |
| G | `pgproto.c`/`pgwire.c`: v3, startup, SCRAM, simple query, segundo listener | **feito** |
| H | Protocolo estendido (`Parse`/`Bind`/`Describe`/`Execute`/`Sync`) | **feito** |
| I | Aspas duplas na engine + `pg_catalog` (`\dt`, `\d`, `\l`) | **feito** |
| J | pgjdbc: comandos de sessão + `DatabaseMetaData` | **feito** |
| K | Parâmetros em formato binário (JDBC em configuração padrão) | **feito** |
| L | Transações com estado no `ReadyForQuery` + statements nomeados | **feito** |
| M | TLS no listener PostgreSQL + `REQUIRE SSL` por conta | **feito** |
| N | Auditoria: política de conta aplicada nos dois protocolos | **feito** |
| O | Revisão e medição de impacto no desempenho MySQL | **feito** |

### Impacto no desempenho MySQL (passo O)

Requisito: a extensão não pode custar desempenho ao MySQL.

**Onde havia risco real:** a vtable acrescenta uma chamada indireta no
caminho **por linha** (`result_row`), o mais quente que existe.

Primeiro reduzimos o custo: metade das entradas da vtable eram repassadores
puros, com assinatura idêntica à função real. A assinatura foi escolhida
assim de propósito, então passaram a apontar **direto** em `My_result_row`,
`My_result_end`, `My_send_ok`, `My_pkt_read_step` e `Srv_net_flush*` — uma
camada de chamada a menos por linha.

**Medição.** O `benchschip` mede tempo de parede e tem dispersão de ±8% entre
execuções do **mesmo** binário — o sinal procurado (~1%) fica abaixo do
ruído, e rodadas sucessivas trocavam de sinal. Aumentar a carga 6× não
resolveu. `perf` exige privilégio de kernel indisponível.

O que decidiu foi medir **tempo de CPU do servidor** (`/proc/PID/stat`,
`utime+stime`) para uma carga fixa: exclui as lacunas de escalonamento e mede
só o trabalho.

```
ticks de CPU do servidor, 5 rodadas alternadas, 40.000 operações
  base: [916, 920, 925, 934, 970]  mediana 925
  novo: [905, 922, 928, 929, 1041] mediana 928   →  +0,32%
```

Dispersão interna de ~2–3% em cada série. **+0,32% é indistinguível de
zero**, e a rodada menos perturbada de cada série favorece o branch novo (905
contra 916). Registrando com precisão: isto demonstra **ausência de regressão
mensurável**, não uma melhora.

**Também corrigido na revisão:** `Bind` montava o SQL do portal num
`Tchar[65536]` de pilha — 64 KiB de quadro por Bind, mais uma cópia. Passou a
montar direto no buffer do portal, com o teto calculado dos parâmetros.

### pgjdbc (passo J) — `make jdbccheck`, 28/28

O driver que DBeaver e a maioria das ferramentas corporativas usam. Validado
com o pgjdbc 42.5.4 (já vinha na máquina, com o NetBeans).

**Dois achados que só um segundo cliente revelaria:**

**1. `SET` bloqueava a conexão inteira.** O pgjdbc manda
`SET extra_float_digits = 3` como *primeira* instrução, antes de qualquer
consulta; sem resposta ele aborta. Não havia nada disso no caminho do psql.
`Pg_sessao()` agora aceita `SET`/`RESET`/`DISCARD` e responde `SHOW` das
variáveis anunciadas — aceitar é a resposta correta, já que os valores que
importam foram anunciados como `ParameterStatus` no handshake.

**2. Os dois clientes fazem a MESMA pergunta e exigem respostas
diferentes.** O psql lê as colunas por **posição**, com rótulos próprios
(`Schema`, `Name`); o pgjdbc lê por **nome**, com os rótulos do JDBC
(`TABLE_NAME`, `TABLE_SCHEM`). Não há conjunto de nomes que sirva aos dois —
por isso `Pg_lista_tabelas` e `Pg_jdbc_tabelas` são funções separadas, e não
uma com nomes de compromisso.

O `getColumns()` é mais exigente ainda: o driver monta o `ResultSet` do JDBC a
partir das colunas **cruas** do catálogo (`nspname`, `relname`, `attname`,
`atttypid`…), e é do `atttypid` que sai o `java.sql.Types` — OID errado vira
conversão errada **sem erro visível**. O teste confere `getColumnType()` e
`getInt`/`getDouble` justamente por isso.

**`SCHIPMY_PGTRACE=1`** registra toda consulta recebida em stderr. Cada
cliente introspecta de um jeito, e a única forma honesta de descobrir o que
cada um manda é olhar — sem isso o trabalho vira adivinhação sobre o que o
driver "deveria" estar pedindo. Foi assim que as duas consultas do
`DatabaseMetaData` apareceram.

### Parâmetros em formato binário (passo K)

O `jdbccheck` agora roda com o pgjdbc em **configuração padrão** — sem
`binaryTransfer=false`. Nessa configuração o driver manda `int2`, `int4`,
`int8`, `float4` e `float8` em binário.

O `Parse` passou a guardar os **OIDs declarados** dos parâmetros: são a única
forma de decodificar: os bytes de um `int4` e de um `float4` têm o mesmo
tamanho e nada que os distinga. OID que ainda não sabemos decodificar (`numeric`
é um vetor de dígitos base-10000; `timestamp` conta microssegundos desde
2000-01-01) é recusado **nomeando o OID**, em vez de convertido errado.

Valor já tipado entra no SQL **sem aspas** — aspas obrigariam a engine a coagir
texto para número de volta, desfazendo o que o cliente já informou.

O teste confere o **valor de volta** em cada caso, não só ausência de exceção:
um binário decodificado errado não lança nada, devolve número trocado.

### Transações e statements nomeados (passo L)

O estado da transação vai no `ReadyForQuery` a cada rodada, e o driver
**acredita nele**. Enquanto ele nunca saísse de `I`, um JDBC com
`setAutoCommit(false)` concluía que a transação não tinha aberto.

`Srv_trans_begin`/`Srv_trans_end`/`Srv_trans_active` saíram de `My_trans` para
o núcleo neutro — inclusive a guarda de **slot compartilhado**, que não é
detalhe: `Tdb_open()` deduplica por nome dentro do processo, então duas
conexões do mesmo worker com o mesmo banco apontam para o **mesmo** `Tdb*`, e
`Tdb_begin`/`Tdb_commit` guardam o estado ali sem saber qual conexão pediu.
Deixar as duas abrirem transação faria uma commitar o trabalho da outra.

**Erro dentro de transação leva ao estado `E`, e aí tudo é recusado com
`25P02` até o fim do bloco.** Não é cosmético: sem isso a instrução seguinte
a um erro rodaria e seria aplicada no `COMMIT` — o cliente veria como
bem-sucedida uma transação que teve instrução falhando.

**Statements nomeados deixaram de ser opcionais.** O pgjdbc prepara os
próprios `BEGIN`/`COMMIT`/`ROLLBACK` como statements nomeados (`S_1`) para
reaproveitá-los, então sem eles nem `setAutoCommit(false)` funciona. Até 16
por conexão, além do sem nome.

**O SQL dos statements passou a ser alocado sob demanda.** Havia dois vetores
fixos de 8 KiB embutidos em `Pgstate`, e essa struct é multiplicada pelo
número de conexões **vivas** — com as 4000 conexões simultâneas que este
servidor sustenta, eram 64 MiB de memória parada, quase toda guardando
`BEGIN`.

**Etiqueta do `CommandComplete` sem contagem** para comandos que não movem
linhas. O PostgreSQL manda `BEGIN` e `SET` secos; `SET 0` faz um driver que
compara a etiqueta com a esperada não reconhecer o próprio comando.

### TLS e uma falha de segurança que a extensão criou (passo M)

`make pgtlscheck` — 5 verificações com o psql oficial.

O `SSLRequest` agora responde `S` quando há certificado configurado, e a
conexão sobe para TLS antes da startup message (não há upgrade no meio do
handshake como no MySQL — a decisão vem antes). `Srv_tls_accept()` é neutro;
depois dele, `Srv_io_read`/`Srv_io_write` usam o SSL sozinhos e nenhuma
camada acima precisa saber que a conexão é cifrada.

**O achado importante não foi o TLS, foi o que faltava junto com ele.**
`auth_tls_check()` era `static` em `myauth.c` e só o handshake MySQL a
chamava. Consequência: uma conta criada com `REQUIRE SSL` **entrava pela
porta 5432 em claro** — a exigência valia por porta, não por conta. Foi uma
falha de segurança introduzida pelo próprio listener novo, não um recurso
faltando.

Virou `Myauth_tls_check()`, chamada pelos dois protocolos **depois** de
autenticar (só aí se sabe com certeza qual conta casou). O teste cobre as
duas direções, inclusive que a conta segue recusada em claro no MySQL — para
a correção não mascarar uma regressão do outro lado.

### Auditoria da política de conta (passo N) — `make pgpolicycheck`

O `REQUIRE SSL` não estava sozinho. Auditando `Myauth_handshake()` inteiro,
**tudo** que ele aplicava depois da senha estava ausente no caminho
PostgreSQL. Cada item foi **reproduzido** antes de ser corrigido:

| Política | Antes, pela porta 5432 | Gravidade |
|---|---|---|
| `ACCOUNT LOCK` | **conta travada entrava e lia dados** | falha de segurança |
| padrão de host da conta | fixávamos `%`; `app@10.0.0.%` nunca casava, e com `app@%` junto vinham os grants **da conta errada** | falha de segurança |
| `MAX_QUERIES_PER_HOUR` etc. | ignorados — a mesma conta consultava sem teto | política contornada |
| expiração de senha | aceita | política contornada |
| timeout de instrução, papel padrão | não carregados | privilégio/limite errado |

Demonstração do primeiro, antes da correção: a conta `travado` recebia
`ERROR 1045 Access denied` no MySQL e **respondia com as linhas da tabela**
no PostgreSQL.

A causa é a mesma em todos: a política morava **dentro** de
`Myauth_handshake`, então valia por PORTA em vez de por CONTA no instante em
que um segundo protocolo passou a autenticar. Virou
`Myauth_account_find()` (resolve a conta pelo host e recusa travada) +
`Myauth_session_open()` (TLS, expiração, limites, timeout, papel padrão),
com **uma só implementação** que o handshake MySQL também passou a usar — não
uma cópia que voltaria a divergir.

Os limites por consulta (`Myauth_resource_query`) entraram nos dois
despachantes, no mesmo ponto lógico.

**Lição que vale registrar:** estender um servidor com um segundo protocolo
não é só escrever o protocolo novo. Toda política que morava no caminho do
protocolo antigo silenciosamente deixa de valer — e some sem erro nenhum,
que é o pior modo de falhar.

### Aspas duplas e dialeto por conexão (passo I)

O `\dt` do psql morria em `caractere inesperado: '"'`: a engine só conhecia
crase. Isso bloqueia **qualquer** cliente PostgreSQL, não só o `\dt` — todos
citam identificador assim.

Na engine (`dbsql.c`): `Tsql_lex_flg_ansi_quotes` e
`Tsql_dialect_set()`/`Tsql_dialect_get()`, no mesmo padrão de
`Tsql_cancel_set`/`Tsql_access_set` — quem chama arma o contexto antes de cada
instrução. **Default inalterado** (`Tsql_lex_flg_mysql`): quem nunca chamar não
percebe diferença, e `dialetocheck` seguiu em 102/105.

No servidor, `Srv_wire.sql_dialect` leva o dialeto do protocolo até
`Srv_sql_run`. Resultado: `"coluna"` é identificador para o cliente
PostgreSQL e string para o MySQL, **na mesma instância, ao mesmo tempo**.

### `PREPARE` de SQL e `Parse` de protocolo: UM namespace

O comando `PREPARE` (2026-09-02) foi implementado **dentro do motor**, em
`dbsql.c`, junto do `CALL` e pela mesma razão: as duas portas ganham de uma
vez, e o SQL dinâmico passa a valer dentro de rotina armazenada. O motor
alcança o registro por gancho (`Tsql_prep_hook`), do jeito que já faz com as
variáveis de sessão — o registro é da **conexão**, não do motor, senão o
`PREPARE` de uma conexão apareceria no `EXECUTE` de outra do mesmo worker.

A decisão que importa aqui é qual registro cada protocolo entrega ao gancho, e
ela é **oposta nos dois**, seguindo cada original:

- **PostgreSQL: um namespace só.** `Pg_prep_set/get/del` operam sobre o mesmo
  `Pgstate.stmts[]` do `Parse`. Então `DEALLOCATE` derruba o statement que o
  driver criou, `PQexecPrepared` acha o nome criado por `PREPARE`, e
  `pg_prepared_statements` lista os dois — exatamente como no PostgreSQL. Dois
  registros separados seriam divergência **silenciosa** até um driver tropeçar
  nela. Como o namespace é um só, criar de novo um nome já existente também é
  erro, tanto via `PREPARE` quanto via `Parse`. `Pgstmt.from_sql` é a única
  marca que os distingue, e existe só para a coluna homônima do catálogo.
- **MySQL: dois namespaces.** `Myprep` é um vetor à parte do `Mystmt` dos
  `COM_STMT_*` — lá o statement de protocolo tem id numérico e o de SQL tem
  nome, e `DEALLOCATE PREPARE` não alcança o do driver. Juntá-los faria um
  `DEALLOCATE` do shell derrubar o statement que o driver está reusando.

`pg_prepared_statements` é a **única** vista de `pgmeta.c` que respeita a lista
de colunas pedida, e não por capricho: as outras respondem a consultas que o
psql e o pgjdbc emitem sempre iguais, e podem devolver forma fixa. Esta é
escrita por gente, a lista varia, e devolver 8 colunas para quem pediu 3 faz
quem lê por **posição** receber o valor da coluna errada — calado. Item que
não seja um nome da vista (expressão, função, `*`) devolve a forma inteira.

A etiqueta do `CommandComplete` do `EXECUTE` é a do comando **preparado**
(`SELECT 3`, não `EXECUTE 3`), resolvida em `Pg_verbo` lendo o corpo do
registro: um driver que compara `PQcmdStatus` não reconheceria a outra.

**O `EXECUTE` é expandido na camada de PROTOCOLO, não no motor.** Isso não
estava no desenho original e foi o levantamento de gramática que o exigiu:
`information_schema` e `pg_catalog` são respondidos por `pgmeta.c`, **acima**
do motor, então um `EXECUTE` resolvido lá dentro nunca os alcançaria — e
consulta de catálogo preparada é exatamente o que uma ferramenta de
introspecção faz. No `case Pg_msg_query` a troca é por **substituição** de
`sql`/`sqllen`, não por recursão: aquele bloco tem uma dúzia de `return`, e
reentrar nele exigiria extraí-lo inteiro, com o risco de duplicar o
`ReadyForQuery` no caminho. A posse do texto expandido fica em
`Pgstate.prep_exp`, como `portal_sql`, pela mesma razão — uma local teria de
ser liberada em cada um daqueles `return`.

**Duas colisões de sentinela custaram caro e estão documentadas no código.**
`Ok`, `My_intro_no` e "não era um EXECUTE" valem todos **zero**. Um
interceptador que devolvesse `Ok` no caso tratado era lido como "não tratei", e
o despachante executava o comando **outra vez** — duas respostas para um
pacote. Aconteceu duas vezes: em `My_prep_exec` (resolvido devolvendo
`My_intro_yes`) e na própria `Tsql_prep_expand` (resolvido devolvendo `1`, e
nunca `Ok`). É a mesma armadilha de `Srv_err` que a nota de `myintro.h`
registra, e o sintoma não aparece no comando que falha: aparece no **seguinte**,
que recebe a resposta do anterior. O teste que a trava executa três `SELECT`
depois do `EXECUTE` e confere o último.

**O parâmetro do `EXECUTE` pode ser expressão**, como no PostgreSQL. A lista
inteira vai para o motor como `SELECT <lista>` e a linha volta pelo callback —
um segundo avaliador aqui divergiria do dele na primeira função acrescentada.
O callback tem a ordem `(ctx, ncols, NOMES, var, VALORES)`: trocar os dois
últimos não dá erro nenhum, faz `EXECUTE p (20 + 21)` receber o **nome** da
coluna como valor, que vira literal de texto e converte para 20 no cast —
resultado 21 em vez de 42, calado.

Regressão em `make prepcheck` (65 verificações nas duas portas).

### `pg_catalog`: por que interceptar, e o que isso custa

A consulta do `\dt` precisaria, para executar de verdade: `LEFT JOIN` triplo,
`CASE relkind WHEN`, `IN ('r','p','')`, o operador de regex `!~`,
`pg_get_userbyid()` e `pg_table_is_visible()`. Depois de resolver as aspas
duplas, o bloqueio seguinte foi `CASE expr WHEN` (a engine só tem
`CASE WHEN cond`). Catálogo real continua sendo projeto de engine.

`pgmeta.c` reconhece a consulta pelas **relações que ela toca**, não pelo texto
— a lista de colunas do `\dt` muda entre versões do psql, o `FROM
pg_catalog.pg_class` não muda.

Duas armadilhas que custaram caro e estão cobertas por teste:

**O contrato é posicional.** O psql lê as colunas por índice. O `\d` é uma
conversa de 3 passos: resolver nome → `(oid, nspname, relname)`; características
da relação → 15 colunas; colunas → 7 colunas. Um matcher largo respondeu a
*lista de tabelas* para o passo 1, e o psql seguiu usando `"public"` como se
fosse um OID.

**Consultas de complemento também citam `pg_class`.** "De quem esta tabela
herda?" faz `FROM pg_class c, pg_inherits i`. Testar `pg_class` primeiro
devolvia a lista de tabelas e o psql exibia **"Herda de: public"** — informação
inventada a partir da primeira coluna da resposta errada. Por isso os
complementos (`pg_inherits`, `pg_policy`, `pg_trigger`, `pg_constraint`,
`pg_rewrite`, `pg_index`) são testados **antes**.

**Resultado vazio é a resposta certa, não um remendo.** A tabela realmente não
tem políticas nem herança — e é seguro sem acertar o formato, porque o psql só
lê valor quando há linha (`PQntuples(res) > 0` antes de qualquer
`PQgetvalue`). O que ainda não é modelado vai para o log em vez de sumir.

Funcionam hoje: `\dt`, `\d <tabela>`, `\l`, `version()`,
`current_database()`, `current_schema()`. Fora: índices, defaults e chaves no
`\d` (a SchipDB não guarda expressão de default), e `\d+`.

### Protocolo estendido (passo H)

É o caminho que pgjdbc, Npgsql e psycopg3 usam **por padrão** — sem ele não
existe JDBC nem DBeaver. Validado por `PQexecParams`, que manda exatamente a
mesma sequência.

Três decisões:

**`Describe` não responde nada para consulta que devolve linhas.** Não sabemos
as colunas antes de executar — a engine só as revela no callback de linha. Mas
a `RowDescription` que o `Execute` emite chega antes de qualquer `DataRow`, e o
cliente a consome como resposta do `Describe`, que é exatamente o que ele
esperava. Para o que não devolve linhas, `NoData` é a resposta certa. Testado
contra a libpq nos dois casos.

**Parâmetros viram literal no SQL.** A engine não conhece `$1`; o `Bind`
substitui, como o `My_stmt_bind` já faz do lado MySQL. Texto entre aspas
simples com `'` duplicada — o único escape necessário porque anunciamos
`standard_conforming_strings=on`. `$10` é lido antes de `$1`: sem consumir
todos os dígitos, um portal com dez parâmetros trocaria `$10` por
"«valor de $1»0".

**Erro no lote descarta até o `Sync`.** É o que o PostgreSQL faz, e não é
cosmético: sem isso, um `Bind` que falhou seria seguido do `Execute` do mesmo
lote e a consulta rodaria com o **portal anterior** — resultado errado, sem
erro visível.

O protocolo estendido inclui statements preparados nomeados ou anônimos e
parâmetros binários para os tipos já mapeados (`bool`, inteiros, floats e
tipos textuais). `numeric`, `date` e `timestamp` binários seguem fora por
enquanto, com erro declarado.

### `SELECT` sem `FROM` e o health check dos pools

O parser da engine exige `FROM` ("FROM esperado", em `dbsql.c`), então
`SELECT 1` respondia erro de sintaxe no dialeto PostgreSQL. O lado MySQL
escapava porque `myintro.c` intercepta a forma antes de a engine ver a
consulta; o lado PostgreSQL não tinha equivalente.

Não é conformidade cosmética: `SELECT 1` é o `connectionTestQuery` padrão do
HikariCP e o health check usual de pool e balanceador, disparado **antes** da
primeira consulta útil. Um pool JDBC apontado para a porta PostgreSQL descartava
toda conexão que abria.

**A forma é compartilhada, o vocabulário não** (`srvsel.c`). O que os dois
dialetos têm em comum é a estrutura — lista separada por vírgula, alias
opcional, `LIMIT` no fim, uma linha de resposta. O que difere é o
vocabulário (`@@autocommit` e `database()` contra `current_catalog` e
`pg_backend_pid()`) e até o rótulo default da coluna: o MySQL repete o texto
do item, o PostgreSQL usa `?column?` para literal e o nome da função sem os
parênteses. Por isso a forma virou um avaliador neutro e cada dialeto entra
com um resolvedor de item.

**O item tem de casar inteiro.** Reconhecer "quase" faz `SELECT 1 FROM itens`
responder uma linha inventada no lugar da consulta de verdade — erro que o
cliente não tem como notar. Como o `FROM` fica sempre grudado no último item
da lista, exigir casamento completo é o que faz consulta de catálogo cair
fora sozinha. É também por isso que o avaliador roda **antes** das
interceptações de `pg_catalog`, que casam por substring: `SELECT version(),
current_database()` batia na primeira e devolvia uma coluna para uma pergunta
de duas.

**Consulta vazia no protocolo estendido.** `Connection.isValid()` do pgjdbc —
o que o pool chama de fato — manda uma consulta vazia, e só o caminho simples
respondia `EmptyQueryResponse`; pelo estendido ela chegava à engine como "db
ou sql inválido". Os dois caminhos passaram a usar o mesmo teste. O teste do
libpq sozinho não pegaria isso, porque ele usa o caminho simples: a
verificação vive em `PgJdbcTest.java`.

### `SHOW x` e `current_setting('x')`: uma tabela, não duas

São a mesma pergunta — o PostgreSQL define a função como o equivalente do
comando — e duas listas divergiriam na primeira vez que alguém acrescentasse
um parâmetro de um lado só. O `SHOW` guardava a sua na forma de uma cadeia de
`if`; virou tabela, e `current_setting()` lê dela.

O nome canônico fica numa coluna separada porque o rótulo da coluna do `SHOW`
tem a maiusculação do parâmetro (`DateStyle`, `TimeZone`) enquanto a consulta
chega como o cliente escreveu.

Parâmetro fora da lista responde string vazia nos dois, e não erro. O
PostgreSQL erraria na forma de um argumento e devolveria NULL na de dois; o
que importa aqui é os dois caminhos concordarem, e a escolha já estava feita
e documentada do lado do `SHOW`.

**A vírgula do segundo argumento obrigou a reescrever o divisor da lista.**
`strtok_r(",")` cortava `current_setting('a', true)` no meio do argumento — e,
já que estava lá, cortava `'a,b'` no meio do literal. O divisor passou a
contar aspas e parênteses, e o mesmo cuidado foi para a varredura do `LIMIT`
final e a do alias `AS`, que também casavam dentro de string (`'x as y'`).

Junto saiu um defeito latente que valia para os dois dialetos: a lista era
truncada em 16 itens em silêncio, o que responderia uma consulta de 17
colunas com 16. Agora lista longa demais não é interceptada e segue para a
engine.

### `Tsock_listen()` corrigido na libschiphttp

A função virou multi-porta (tabela de até 8), e `Tsock_open()` passou a
consultar a mesma tabela. Compatível com quem usa uma porta só — `argus` e
`ereisma` chamam uma vez cada, e a chamada segue idempotente. O que deixou de
existir é o fechamento implícito de um listener que ninguém pediu para fechar.

**O daemon continua com o `Srv_tcp_listen()` local mesmo assim.**
`libschiphttp.so` é compartilhada e versionada à parte: um binário novo rodando
contra uma `.so` antiga voltaria a perder o listener MySQL em silêncio — a
porta simplesmente recusaria conexão, sem erro em lugar nenhum. Vinte linhas
compram independência de qual versão está instalada.

### O que o marco 1 entrega (passo G)

`src/pgproto.c` (enquadramento, startup, SASL) e `src/pgwire.c` (vtable,
result set, despacho), mais o listener PostgreSQL ativado por `SCHIPMY_PG_PORT`
ou `-P <porta>`.

Validado por `make pgcheck` — **80 verificações contra a libpq oficial**,
pelo mesmo motivo que o `mytest.c` existe do lado MySQL: quem fala do outro
lado não é o nosso código. Cobre SCRAM, o fallback legado, OIDs de tipo
(`int4=23`, `text=25`, `float8=701`), `PQcmdTuples`, SQLSTATE, sobrevivência
da conexão a um erro, transações, `pg_catalog`, rotinas, triggers,
`RETURNING` e tipos comuns de dump como `JSONB`/arrays.

Três achados durante a implementação:

**1. `Tsock_listen()` da libschiphttp é singleton de UMA porta.** Ela guarda
`server_listen_fd`/`server_listen_port` globais e a segunda chamada com outra
porta **fecha a primeira** (`schiphttp.c:302`). Era o que fazia o listener
MySQL sumir assim que o do PostgreSQL subia — a porta PG aceitava, a MySQL
recusava.
Resolvido com um `Srv_tcp_listen()` local, sem tocar na lib compartilhada
(usada também por argus e ereisma). O motivo original do singleton — todos os
workers dividirem um fd criado antes do fork — continua valendo de graça.

**2. `EVP_DecodeBlock` escreve sempre múltiplos de 3.** Uma chave de 32 bytes
vem de 44 caracteres base64 e ocupa **33** bytes na saída. Decodificar direto
num buffer de 32 seria estouro de um byte na pilha; a guarda de tamanho pegou,
mas então rejeitava toda chave válida. Corrigido nos dois pontos
(`auth_b64d`, `Pg_b64d`) decodificando num rascunho e copiando o comprimento
real. **O `scramcheck` pegou o bug** assim que `auth_scram_verify_clear`
passou a usar o parser compartilhado.

**3. SQLSTATE de erro da engine é sempre `42601`.** Tabela inexistente
deveria ser `42P01`. A engine devolve uma string de erro e o servidor a mapeia
para `Srv_e_syntax` sem classificar. Vale um passo próprio: reconhecer as
condições no texto de `rs->error` e escolher a condição neutra certa.

Suíte de validação: `make check` (libmariadb oficial, 20), `authcheck` (243),
`transwirecheck` (31), `stmtcheck` (10, protocolo binário), `coltypescheck`
(56, tipos de coluna), `qcheck` (9, `information_schema`), `dialetocheck`,
`createdbcheck`, `socketcheck`. **Todos idênticos ao baseline após A–D.**

### O que a implementação revelou

**1. `myauth.c` tinha 1 ponto neutro, não 18.** A estimativa vinha de contar
chamadas na faixa de linhas 700–1000. Inspecionando uma a uma, quase todas são
`FLUSH USER_RESOURCES`, `FLUSH PRIVILEGES` e `SET ROLE` — sintaxe MySQL, que
por desenho **permanece** na camada MySQL. O único genuinamente neutro é o
limite de recursos em `Myauth_resource_query()`, que roda em toda consulta
independente de protocolo. Heurística por faixa de linha superestimou.

**2. `My_err_not_supported` (1235) era emitido com dois SQLSTATEs.** `HY000`
em 23 pontos que reportam falha *operacional* ("database is in use",
"transação aberta") e `42000` em 5 que recusam um *recurso*. São duas
condições distintas no mesmo número. A divisão virou
`Srv_e_internal`/`Srv_e_not_supported`, reproduzindo byte a byte o que cada
ponto emitia. **Pendência registrada em `mywire.c`:** `Srv_e_internal`
deveria ser 1105 (`ER_UNKNOWN_ERROR`), não 1235 — mudar isso exige teste
próprio e não cabia numa refatoração.

**3. `My_ncols` era código morto** (escrito, nunca lido). Removido; o estado
equivalente que a linha binária precisa passou a viver em `My_wire_cols`
(mywire.c), na camada que sabe traduzir tipo.

**5. A vtable inicialmente cobria só a SAÍDA — corrigido no passo F.** O
desenho original tratou a costura como "emissão". Mas o laço de eventos
neutro chamava enquadramento MySQL direto (`My_pkt_read_step`,
`My_net_flush_step`, o handshake e o despacho por `My_com_*`) — e nada disso
serve para PostgreSQL, cujo enquadramento é 1 byte de tipo + 4 de tamanho
big-endian sem sequence id, com startup message no lugar do Handshake v10.

O passo F acrescentou sete entradas: `conn_init`/`conn_free`, `read_step`,
`flush_step`, `flush`, `handshake` e `dispatch`. Junto vieram:

- **`Srv_io_again`/`Srv_ioevent` mudaram de `myproto.h` para `srvwire.h`.**
  São o contrato entre o laço e *qualquer* enquadramento incremental, não
  algo do MySQL.
- **Os prepared statements saíram do envelope do laço.** `Srv_wconn.stmts`
  (um `Mystmts`) virou `Srvconn.proto`, alocado por `conn_init`. `COM_STMT_*`
  nunca foi assunto do laço de eventos, e o `Parse`/`Bind` do PostgreSQL
  guarda outra coisa.
- **`Srv_config`** (versão, senha) preenchida no arranque antes do fork: é
  como a camada de protocolo alcança configuração sem ler estáticas do
  daemon.

**6. O listener PostgreSQL saiu do modo protótipo.** O ponto que faltava era
propagar o protocolo escolhido por quem aceitou a conexão até `Srv_wconn_new()`.
Hoje a conexão já nasce com a `Srv_wire` correta e o handshake/dispatch passam
pela vtable; MySQL e PostgreSQL convivem no mesmo worker.

Também segue MySQL o contador de conexões (`My_intro_connection_open/close`),
que alimenta `SHOW STATUS`. Contar é neutro; expor por `SHOW STATUS` não.

**4. FKs pelo DDL SQL (corrigido em 2026-08-13):** a primeira implementação
tentava promover cada `FOREIGN KEY` simples a `Pt/Lt`, e por isso recusava uma
segunda FK da mesma tabela filha para o mesmo pai. O executor agora segue o
`myimport`: mantém a coluna SQL e cria/reaproveita seu índice não único. A
declaração, naquela etapa, era validada sem enforcement/cascata. Isso foi
superado: a 0.5.5 impõe as FKs e usa listas agrupadas para as elegíveis, com
slots fixos de 16 bytes em até dois arquivos por tabela, sem `.ready`.
As colunas mantêm seus valores SQL e FKs compostas usam o caminho anterior.
`createdbcheck` cobre duas FKs para o mesmo pai. Estado atual e validação em
[atualizacao-0.5.5.md](atualizacao-0.5.5.md).

**Não** mover código entre arquivos (`schipmyserverd.c` → `srvmain.c`) nesta
fase: é churn que torna o diff irrevisável sem benefício funcional. A costura
é o que importa, não a contagem de arquivos.

---

## 5. Estimativa do Postgres em si (depois da extração)

| Marco | Prazo |
|---|---|
| `psql` conecta, `SELECT`/`INSERT`, `\dt`, `\d tabela` | 3–5 semanas |
| pgjdbc / DBeaver / Grafana | +4–6 semanas |
| Paridade com a matriz 96/96 do MySQL | +2–3 meses |

Em linhas: ~1000 (`pgproto.c`) + ~250 (SCRAM) + 2500–3500 (catálogo) + ~400 na
engine.

### Pontos que não têm paralelo no MySQL

- **Extended query protocol obrigatório** (`Parse`/`Bind`/`Describe`/`Execute`/
  `Sync`/`Close`). O pgjdbc usa para tudo por padrão — não dá para entregar
  "simple query só" e dizer que JDBC funciona.
- **`ReadyForQuery` com estado de transação** (`I`/`T`/`E`). O estado `E` —
  erro dentro de transação, tudo rejeitado até `ROLLBACK` — não existe hoje.
- **`ParameterStatus` no startup** (`server_version`, `client_encoding`,
  `standard_conforming_strings`, `integer_datetimes`, `DateStyle`); clientes
  fazem gating de feature no `server_version`.
- TLS por `SSLRequest` (código 80877103) antes do startup, não upgrade no meio
  do handshake. `CancelRequest` em conexão separada com secret key.

### Credencial: DECIDIDO E IMPLEMENTADO

Critério do Eurico: **o que for mais compatível com clientes futuros.**

**SCRAM-SHA-256 como método principal, `password` em claro (sobre TLS) como
fallback — os dois conferidos contra o mesmo verificador.**

Por que essa combinação:

| Método | Suporte de cliente | Decisão |
|---|---|---|
| SCRAM-SHA-256 | libpq 10+, pgjdbc 42.2+, Npgsql 4+, psycopg 2.8+, pgx, node-postgres 8+ — tudo de 2018 em diante | **principal** |
| `password` (claro) | universal, inclusive clientes exóticos e antigos | **fallback, só sobre TLS** |
| `md5` | universal, mas descontinuado no PostgreSQL e a caminho da remoção | **descartado** |

O `md5` foi descartado por um motivo concreto além da obsolescência: sua
derivação é `md5(senha ‖ usuário)`, incompatível com a do SCRAM. Suportá-lo
exigiria um **terceiro** verificador armazenado, para um método que os
clientes estão abandonando.

Já o `password` em claro **não precisa de armazenamento próprio**: recebendo
a senha, o servidor refaz a derivação e compara. Um verificador serve aos
dois métodos.

#### Zero migração — a peça que resolve o problema

O verificador SCRAM não deriva do `SHA1(SHA1(senha))` do MySQL, como
registrado antes. Mas a recíproca não era necessária: **o hash do MySQL serve
para conferir uma senha em claro que chegou por outro protocolo.**

`Myauth_password_clear()` tenta, nesta ordem:

1. verificador SCRAM, quando a conta tem;
2. `SHA1(SHA1(senha))` do `mysql_native_password`, que **toda conta já tem**.

Consequência: nenhuma conta existente precisa ser recriada. Uma conta antiga
entra por cliente PostgreSQL pelo método `password` sobre TLS, e ganha SCRAM
assim que a senha for redefinida uma vez. Contas com `IDENTIFIED BY PASSWORD
'<hash>'` ou plugin `ed25519` nunca têm senha em claro e ficam sem
verificador — seguem pelo fallback.

#### Onde fica

Arquivo lateral `mysql/sets/account_scram.auth`, no mesmo padrão de
`account_tls`, `account_option` e `account_auth_string`. **Não** um campo em
`Myauth_rec`: acrescentar campo àquela struct muda o `sizeof`, o `auth_read()`
passa a desalinhar e — com o `version` batendo — toda conta existente sumiria
silenciosamente. O padrão lateral não tem esse risco.

Formato textual do próprio PostgreSQL, inspecionável:
`SCRAM-SHA-256$4096:<sal b64>$<StoredKey b64>:<ServerKey b64>`.

#### Validação

`make scramcheck` — 29 verificações. A derivação é conferida contra o **vetor
publicado na RFC 7677 §3** (usuário `user`, senha `pencil`, sal
`W22ZaJ0SNY7soEsUEjb6gQ==`, 4096 iterações); StoredKey e ServerKey batem
exatamente. O teste inclui `src/myauth.c` em vez de linkar, porque a derivação
é estática e testar uma cópia não provaria nada sobre o que roda em produção.

Cobre ainda: ida e volta com sal novo a cada chamada, senha errada recusada,
verificador malformado (mecanismo errado, separador ausente, iterações zero ou
negativas, StoredKey curto), as duas trilhas de `Myauth_password_clear` e o
caso da conta **sem senha** — sem tratamento explícito, `auth_hash("")` casaria
com o `stage2` zerado e qualquer string entraria.

### `pg_catalog` é 60% do esforço

`SHOW TABLES` do MySQL é string fixa casada por prefixo em `mymeta.c`. O
equivalente PG é o psql mandando uma consulta de 40 linhas que **precisa
executar**: `JOIN` sobre `pg_class`/`pg_namespace`/`pg_attribute`/`pg_index`/
`pg_attrdef`, casts `::regclass`, `attnum = ANY(indkey)`, `pg_get_expr()`,
`format_type()`, `pg_table_is_visible()`.

Dois caminhos, escolher conscientemente:
- **Catálogo real** (tabelas `pg_*` que a engine consulta): genérico, mas exige
  joins de 5 vias, subconsultas correlacionadas, tipos array e funções de
  catálogo — provavelmente além do `dbsql.c` hoje.
- **Fingerprint por cliente**: frágil por versão, mas é o que `myintro.c`/
  `mymeta.c` já fazem para o MySQL e entrega o 80% rápido.

### Dialeto na engine (`dbsql.c`, 6953 linhas)

O gancho já existe: `Tsql_lex_flg_mysql`, usado em **um único lugar**
(escape de barra invertida, `dbsql.c:237`).

Léxico a acrescentar sob flag PG:
- `"identificador"` — hoje **só existe crase** (`dbsql.c:203`); aspas duplas
  não são tratadas.
- `$1` como placeholder, `::` como cast, `E'...'`, `||` como concatenação
  (o `||` sequer é lexado hoje — não há conflito com o `OR`, é só adicionar).

Semântica, mais incômoda, hoje deliberadamente MySQL: divisão por zero devolve
`NULL` (PG é erro), comparação texto×número é numérica (PG é erro de tipo),
booleano não é tipo de primeira classe. Vira flag de sessão atravessando o
avaliador de expressões.

### A favor

O Postgres **não tem `USE`** — o banco é escolhido no startup message e não
muda. Todo o `My_use_database`/troca de dbslot desaparece: resolve uma vez e
congela.

---

## 6. Migrar um banco inteiro de PostgreSQL

A receita canônica, sem ferramenta intermediária:

```bash
pg_dump -d meubanco | psql "host=servidor port=5416 user=app dbname=destino"
```

Medido em 2026-08-29 contra o PostgreSQL 17 do mesmo host, com o esquema real
do **Zabbix 7.4 para PostgreSQL — 207 tabelas, 195.557 linhas**:

| | resultado |
|---|---|
| Tabelas criadas | **207 de 207** |
| Linhas | **195.410 de 195.557** |
| Tabelas com contagem divergente | **1** (`images`, ver abaixo) |

### O que precisou existir, e não era óbvio

- **`COPY … FROM stdin` sobre TLS travava a conexão.** O `epoll` deste
  servidor é por **borda** e enxerga o socket, não o OpenSSL: um registro TLS
  traz vários `CopyData` de uma vez, e o que sobra depois do primeiro fica no
  buffer da biblioteca, invisível para o kernel. Voltar ao `epoll_wait()`
  nessa situação é dormir para sempre. Só aparece com cliente que **enfileira**
  sem esperar resposta — e é exatamente o que o `psql` faz ao carregar um
  `COPY`. Como `psql` e `pg_dump` negociam TLS por padrão em TCP, **toda**
  importação real parava na primeira tabela com dados. Sem TLS o mesmo dump
  entrava inteiro, e era por isso que a suíte não via o defeito.
- **Campo vazio no `COPY` sumia.** O `INSERT` gerado era dimensionado pelo
  tamanho da LINHA, mas cada campo ganha duas aspas e uma vírgula — três bytes
  de saída para **zero** de entrada num campo vazio. A partir de uma dúzia de
  colunas vazias o SQL era truncado em silêncio e a linha recusada. Num dump
  do PostgreSQL isso é o caso comum: o `host_inventory` do Zabbix tem 72
  colunas, quase todas vazias.
- **Uma linha grande demais matava a conexão.** O limite textual da engine
  (32 KB por literal escalar) fazia `Pg_copy_linha` devolver erro, e o
  despachante fechava a conexão: uma imagem PNG em hexa na 40ª das 187 linhas
  levava junto as **49 tabelas seguintes**, vazias e sem aviso. Depois a linha
  passou a ser pulada com aviso no fim do COPY; desde a 0.4.61 o teto do
  literal não existe mais e a linha entra inteira (medido com 50 MiB), até o
  limite de mensagem de 1 GiB.
- **`bytea`** era recusado — é o único tipo binário do PostgreSQL, e sem ele
  qualquer esquema com imagem, hash ou payload perdia a tabela inteira.
- **`numeric(20)`** era recusado por um teto de 18 dígitos que **não existia
  na engine**: `Tvar_size` já escolhe 16 bytes a partir de 20 dígitos, e o
  formatador e o leitor de texto já tratavam esse caso. O PostgreSQL não tem
  inteiro sem sinal, então quem precisa de um id de 64 bits sem sinal declara
  `numeric(20)` — e o Zabbix declara. O teto foi para 38 dígitos.

### O que ainda não passa

| | quantas | natureza |
|---|---|---|
| Corpo em **PL/pgSQL** | 64 funções | limitação declarada: só `LANGUAGE sql` |
| Linha de `COPY` acima de 32 KB | 147 linhas de `images` | **resolvido em 0.4.61**: o teto do literal caiu, a linha entra inteira |

### A volta: `pg_dump` daqui para o PostgreSQL

Também medida, sobre o mesmo banco. O `pg_dump` completa (19 MB, 207 tabelas,
527 índices, 64 índices únicos) e o `psql` recarrega **206 das 207 tabelas**,
com **195.410 linhas — as mesmas que entraram**.

Precisou existir para isso:

- **Chaves próprias no `pg_dump`.** O código exigia `t.type & Indexed`, e
  tabela criada por SQL é `Flat|Nullmap`: o dump saía **sem índice nenhum**, e
  o banco recarregado ficava sem unicidade e sem plano de acesso.
- **Lista de colunas larga.** Os 900 bytes de colunas do `host_inventory`
  estouravam um buffer de 512, e o `pg_dump` **abortava o dump inteiro** ali.
- **`numeric(p,s)` com a precisão**, não `numeric` pelado — senão a volta
  rebaixava a coluna ao padrão de 10 dígitos.
- **`reltablespace` vazio**, não `"0"`: o `pg_dump` o consome como nome e
  repetia `SET default_tablespace = "0"`, que o PostgreSQL recusa na volta.

Duas coisas ainda não voltam:

- **Os gatilhos** saem na forma deste motor (`CREATE TRIGGER … FOR EACH ROW
  <corpo>`), que é a do MySQL; o PostgreSQL exige `EXECUTE FUNCTION` sobre uma
  função separada. São 66 erros de sintaxe no `psql`, e nenhum dado perdido.
  Note que a **entrada** deixou de ser o problema em 0.3.78 (as duas grafias
  carregam); o que falta é a **saída** do dump emitir a forma do PostgreSQL.
- **Coluna com `nextval`**: o `pg_dump` embute o `DEFAULT nextval(…)` no
  `CREATE TABLE` e emite o `CREATE SEQUENCE` **depois**, em ordem alfabética
  — a tabela falha por a sequência ainda não existir. Uma tabela por sequência
  declarada (uma, no esquema do Zabbix). Contornável movendo o bloco
  `CREATE SEQUENCE` para antes no arquivo.

Verificado por `make pgdumpcheck`, que passou a rodar **sobre TLS**
(`sslmode=require`) e a carregar uma tabela larga de campos vazios — os dois
defeitos que a suíte anterior, sem TLS e com tabelas estreitas, não via.

---

### A volta: o `pg_dump` DESTE servidor restaurando no PostgreSQL (0.4.66)

A ida já funcionava; a volta não. Medido com as mesmas bases, em 2026-09-15:

| base | resultado |
|---|---|
| Drupal (PG 17 → schip → PG 17) | dump do original e da base restaurada **idênticos** (esquema e dados) |
| Zabbix (207 tabelas) | 0 erros na restauração; contagens iguais em todas |
| WordPress, GLPI e Observium, criadas pela porta MySQL | `pg_dump` restaura no PostgreSQL 17 sem erro |

O que faltava: o modelo de índice (`schip32`) vazava em toda tabela e em todo
índice; a coluna `AUTO_INCREMENT` não tinha as dependências de `pg_depend`, e o
`DEFAULT nextval()` saía antes da sequência; `pg_proc` respondia vazio, então
**nenhuma rotina saía no backup** e os gatilhos que as chamam ficavam órfãos;
as linhas de gatilho saíam fora da ordem de tabela, e o pg_dump abortava com
`unrecognized table OID`; identificador com maiúscula saía sem aspas; nome de
índice repetido entre tabelas (legítimo no MySQL) quebrava no PostgreSQL, que
os exige únicos no esquema. Cobertura: `make backupcheck`.

Na entrada, duas recusas que descartavam dados em silêncio: `LINK` era palavra
reservada e matava a coluna `link` do Drupal, e **coluna com nome que este
motor reserva mas o PostgreSQL não** (`key`, `drop`, `set`, `index`) era
descartada pelo `CREATE TABLE` sem erro nenhum.

## 7. Zabbix rodando sobre o protocolo PostgreSQL

Feito no `subspace` em 2026-08-29: `zabbix-server-pgsql` no lugar do
`-mysql`, banco `zabbix_pg` no schipmyserver, frontend em PHP/pgsql. **O
servidor sobe, coleta e o frontend opera** — dois hosts monitorados, valores
entrando em `history`/`history_uint`, agente disponível.

Onze coisas precisaram existir para isso, e nenhuma era óbvia de fora:

**Carga do esquema** (`server.sql.gz` oficial, 207 tabelas)

1. **`decode('<hexa>','hex')` como valor de INSERT** — é como o PostgreSQL
   grava binário. As 187 imagens do catálogo usavam isso e, como o script roda
   dentro de um `START TRANSACTION`, o primeiro erro abortava a carga
   **inteira**: zero hosts, zero itens, sem nada explicando por quê.
2. **`E'...'`** (escape string). O `E` virava identificador e o INSERT contava
   um valor a menos.
3. **`CREATE TRIGGER … EXECUTE PROCEDURE fn()` era aceito** com a função
   PL/pgSQL ausente. O gatilho existia sem poder rodar e **todo** INSERT na
   tabela falhava. Passou a ser recusado na criação — e desde 0.3.78 a função
   PL/pgSQL pode existir de verdade, então o caminho normal é ela ser criada
   antes e o gatilho resolver para o corpo dela.
4. **FK para a própria tabela** (`master_itemid REFERENCES items(itemid)`):
   a verificação roda um SELECT no pai, e reentrar na tabela com uma escrita
   em curso reabre o índice — o `Tschiptree_map_init` acha o índice sujo (está
   sujo porque o INSERT ainda não terminou), **zera a lista de deletados**, e
   o INSERT grava por cima da linha lida. Sintoma: "Duplicate entry" com o pai
   existindo; medido também derrubando o worker com SIGSEGV. Auto-referência
   deixou de ser imposta no INSERT, que é como os outros motores tratam o caso
   (diferido). 11.113 dos 18.742 itens não entravam por isso.

**O servidor subir**

5. **`information_schema` na porta PostgreSQL.** O código vivia em `mymeta.c`
   falando o fio do MySQL; na porta PG a consulta escapava para a engine, que
   lia `information_schema.tables` como `<banco>.<tabela>`. Os emissores
   passaram para a camada neutra e servem as duas portas. A primeira coisa que
   o Zabbix faz é perguntar se `dbversion` existe.
6. **`information_schema.columns` filtrando por `COLUMN_NAME`** — sem isso a
   pergunta "a coluna X existe?" respondia SIM para qualquer nome.
7. **Literal na lista do SELECT**: `SELECT 1 FROM …` devolvia coluna vazia.
8. **`EXTRACT(<campo> FROM <expr>)`** — sintaxe própria, com `FROM` dentro dos
   parênteses. `extract(epoch from now())` é como o Zabbix lê a hora.
9. **Expressão constante como valor de INSERT**, na primeira tupla e nas
   seguintes: `cast(extract(epoch from now()) as int)` registra o nó de HA, e
   `UPPER(…)` grava `item_rtname` com uma tupla por item.
10. **`ORDER BY … NULLS FIRST|LAST`** — consumido; aqui o nulo já ordena como
    menor valor, que é `NULLS FIRST` no ASC.
11. **`pg_type` e `pg_extension`.** A extensão pgsql do PHP monta o mapa de
    tipos com `select oid,typname from pg_type` **dentro da transação** do
    login: recusar abortava a transação, e com `pg_pconnect` a conexão
    envenenada voltava do pool a cada requisição — o login nunca mais
    funcionava. `pg_extension` vazio é a verdade (não há extensão), e o
    servidor perguntava por TimescaleDB a cada arranque.

**Coluna sem qualificação e lista `IN`** (achados pelo frontend)

- `... FROM hosts_templates ht, hosts h WHERE ht.hostid=h.hostid AND flags IN
  (0,4)`: `flags` sem qualificador só era procurado na tabela do FROM. Agora
  procura nas demais e acusa ambiguidade quando há mais de uma.
- **A lista do `IN` é um texto separado por vírgula, e a vírgula não era
  escapada.** `key_ IN ('vfs.file.cksum[/etc/passwd,sha256]')` devolvia ZERO
  enquanto `key_ = '…'` devolvia a linha — chave de item comum do Zabbix. O
  efeito era o frontend recusar a vinculação do template com "Incorrect item
  key provided for trigger expression", **sem erro de SQL nenhum**.

### O que a migração real cobrou depois (2026-08-29, tarde)

Trazer a configuração antiga (12 hosts, um template próprio, Telegram, uma
ação) e depois **apagar** o que o esquema novo trouxe de brinde exercitou o
caminho de escrita como nenhuma suíte tinha exercitado. Três defeitos, todos
de resposta **silenciosamente errada** — nenhum devolvia erro:

1. **`IN` sobre coluna indexada em `UPDATE`/`DELETE` só valia para o PRIMEIRO
   valor da lista.** `sql_collect_recids` semeava o índice com um valor só e
   parava ao sair dele; o `SELECT` já fazia uma rodada por valor, a coleta de
   escrita não. `DELETE FROM item_tag WHERE itemid IN (a,b,c)` apagava as
   linhas de `a`, **respondia sucesso**, e o erro aparecia longe dali: uma
   recusa de chave estrangeira ao apagar `items`.

2. **`JOIN … ON CAST(c.value AS BIGINT)=t.triggerid` era recusado** com "ON
   so' aceita igualdade". O Zabbix usa essa forma para checar se alguma ação
   referencia os gatilhos de um host — sem ela o `host.delete` não completa.
   O `CAST` é consumido e a junção usa a coluna: quem concilia texto e número
   é `Tvar_compare`, a mesma coerção que faz `key_ = '900545'` casar com uma
   coluna `bigint`.

3. **Índice sujo continuava sendo servido.** Quando uma sessão morre no meio
   de uma alteração, o `Tschiptree_map_init` zerava a lista de deletados e
   seguia — o arquivo volta a aceitar escrita, mas o conteúdo não volta a ser
   verdadeiro. Medido no `functions_2` de um Zabbix real: a busca exata
   **perdia** uma linha viva e a varredura por faixa devolvia outra **duas
   vezes**. Agora `Tdb_openfile` recria o índice a partir dos dados quando o
   encontra sujo — índice é dado derivado, e uma releitura depois de uma queda
   é barata perto de responder errado em silêncio.

### O painel "System information" (2026-08-29, noite)

Três consultas do painel caíam em respostas de **outra** pergunta. O valor
estava certo; o **nome da coluna** é que não estava — e é pelo nome que o PHP
lê:

| pergunta | o que voltava | efeito |
|---|---|---|
| `SELECT pg_encoding_to_char(encoding) db_charset FROM pg_database WHERE datname=…` | a forma do `\l`: `Name\|Owner\|Encoding` | `Undefined array key "db_charset"` a cada carga da página |
| `SELECT oid FROM pg_namespace WHERE nspname='public'` | vazio, coluna `?column?` | o oid do schema seguia indefinido para a consulta seguinte |
| a junção `pg_attribute`/`pg_class`/`pg_collation` por colação | o despejo genérico de `pg_attribute`: **1.503 linhas** | aviso falso de "Unsupported charset or collation for tables" |

O apelido da primeira vem do SQL (com ou sem `AS`), porque é o cliente que o
escolhe. A terceira responde **vazio com a coluna `table_name`**, que é a
verdade: aqui não há colação por coluna.

O casamento da segunda é pelo **começo** do comando, não por substring: a
mesma sub-seleção aparece aninhada em perguntas do `pg_dump`
(`… WHERE p.pronamespace != (SELECT oid FROM pg_namespace WHERE
nspname='pg_catalog')`) e no `\df`, e um casamento solto roubava essas
respostas — a suíte pegou as três na hora.

> O aviso **`Locale for language "en_US" is not found`** que aparece junto
> não é do servidor: é o `en_US.UTF-8` ausente no sistema. `locale-gen` e
> reiniciar o `php-fpm`.

### A coluna que o gatilho mantinha (2026-08-30)

Digitar `s` no filtro de host de **Monitoramento → Dados recentes** devolvia
só `Zabbix server`. O frontend não pergunta `UPPER(h.name)`; pergunta uma
**coluna**:

```sql
SELECT h.hostid,h.name FROM hosts h
 WHERE h.flags IN (0,4) AND h.status IN (0,1)
   AND ((h.name_upper LIKE '%S%' ESCAPE '!')) LIMIT 1000
```

`hosts.name_upper` é um cache de `upper(name)` que o **esquema mantém por
gatilho**. Dos 65 gatilhos do esquema PostgreSQL do Zabbix, 63 são
`changelog_*` (sincronia com proxy — inertes sem proxy, e é por isso que a
ausência deles nunca apareceu) e **2 mantêm essa coluna**. Só a linha semente
`Zabbix server`, que vem com `name_upper` escrito no próprio `INSERT` do
esquema, tinha valor; os 12 hosts migrados nasceram com a coluna vazia.

A diferença é de forma, não de capacidade — e os dois esquemas do mesmo
Zabbix mostram isso lado a lado:

| esquema | como declara | aqui |
|---|---|---|
| MySQL | `CREATE TRIGGER … FOR EACH ROW SET NEW.name_upper = UPPER(NEW.name)` — corpo **inline** | **executa** (foi por isso que a base MySQL antiga nunca teve o problema) |
| PostgreSQL | `CREATE TRIGGER … EXECUTE FUNCTION hosts_name_upper_upper()` — corpo numa função PL/pgSQL | **executa** desde 0.3.78 |

> **Resolvido em 0.3.78.** Esta tabela descrevia o estado anterior, em que a
> função PL/pgSQL não era criada, o gatilho que a referencia era recusado, e a
> coluna simplesmente nunca era preenchida. Hoje as duas grafias funcionam.
> Recusar o gatilho cuja função **não existe** continua certo — guardar um
> gatilho sem poder rodá-lo quebra todo INSERT na tabela.

**Conserto aplicado à base existente** — preencher a coluna e declarar os dois
gatilhos na forma inline, que o motor executa e que vale nas **duas** portas
porque o gatilho vive na engine:

```sql
UPDATE hosts SET name_upper = UPPER(name) WHERE name_upper = '';
CREATE TRIGGER hosts_name_upper_insert BEFORE INSERT ON hosts
  FOR EACH ROW SET NEW.name_upper = UPPER(NEW.name);
CREATE TRIGGER hosts_name_upper_update BEFORE UPDATE ON hosts
  FOR EACH ROW SET NEW.name_upper = UPPER(NEW.name);
```

O `pgcheck` passou a afirmar a propriedade que sustenta o conserto: gatilho
criado na porta MySQL dispara em `INSERT` e `UPDATE` que chegam pela porta
PostgreSQL, e a coluna derivada acompanha.

### `COUNT(DISTINCT <expressão>)`: onde guardar sem inflar o acumulador

`COUNT(DISTINCT coluna)` já funcionava — o conjunto de distintos é indexado
pela **coluna do SELECT**. Com expressão, o agregado vive na árvore e tem
outro espaço de índice: o **slot** (`fn`), até `SQL_MAX_AGGN`.

O óbvio seria vetores dedicados por slot, e é a escolha **errada** aqui: o
acumulador é replicado **por grupo** e multiplicado por `SQL_MAX_GROUP_ROWS`
(4096). O próprio header avisa disso, e custaria alguns MB em toda consulta
que agrupa — para um recurso que poucas usam.

Os slots passaram a ocupar o **topo do espaço de colunas**
(`SQL_AGG_DIST_BASE = SQL_MAX_COLS − SQL_MAX_AGGN`), sem estrutura nova. A
colisão só existiria numa consulta com mais de 160 colunas que **também**
usasse `DISTINCT` numa expressão — e esse caso é **recusado com mensagem** na
criação do nó, em vez de contar errado em silêncio.

> É o mesmo princípio que aparece em toda esta série: **quando a escolha é
> entre um limite declarado e um erro silencioso, o limite ganha.**

Medido na base real: `COUNT(DISTINCT LENGTH(host))` sobre `hosts` = 43.

### `EXCEPT` e `INTERSECT`, e a tabela ordenada que quase passou batido

Os dois operadores de conjunto saíram **sem estrutura nova**: o conjunto de
chaves vistas já existia para o `UNION` sem `ALL`. O que muda é a **ordem e o
papel** das metades — o lado direito roda primeiro apenas **coletando**
chaves, e o esquerdo decide linha a linha se emite.

- **`EXCEPT`**: sai o que *não* está do outro lado; a chave é guardada ao
  sair, o que também descarta repetida do próprio lado esquerdo.
- **`INTERSECT`**: sai o que *está* do outro lado, uma vez só — um segundo
  conjunto guarda o que já saiu, porque o primeiro está ocupado com o lado
  direito.

> **O tropeço vale mais que o recurso.** Acrescentei as duas palavras no
> **fim** da tabela de palavras-chave. A tabela é **ordenada, para busca
> binária** — e o comentário logo acima dela diz isso. O `UNION` parou de ser
> reconhecido e o `dialetocheck` caiu de **485 para 457**: vinte e oito casos
> de uma vez, em consultas que nada tinham a ver com operador de conjunto.
>
> A suíte pegou na primeira execução. Sem ela, isso ia para o servidor — e o
> sintoma (consultas aleatórias falhando) não apontaria para uma tabela de
> palavras-chave. Reinseridas em ordem, com uma verificação de que a tabela
> inteira continua ordenada.

Medido na base real do Zabbix: `hosts EXCEPT items` devolve 51 hosts sem item.

### 99%: as últimas lacunas de parser

Mais quatro fechadas, nenhuma tocando o dialeto MySQL — que fica em 485/485 em
todas elas.

| lacuna | classe | conserto |
|---|---|---|
| nome de tabela em MAIÚSCULA | discordam | tentativa extra em minúscula, só no PG |
| `BETWEEN x AND NULL` | concordam | é nulo nos dois, logo nenhuma linha passa; recusar a sintaxe derrubava a consulta inteira |
| `HAVING SUM(valor * 2)` | concordam | o parser da condição não recebe o plano, então guarda o **texto cru** e a resolução compila |
| `IS [NOT] DISTINCT FROM` | aditiva | montada com os nós que já existem |

O `IS DISTINCT FROM` não precisou de nó novo: é exatamente

```
(a <> b) OR ((a IS NULL) <> (b IS NULL))
```

Com um lado nulo, `a <> b` dá nulo (falso no contexto booleano) e o segundo
termo decide; com os dois nulos, ambos dão falso; com os dois preenchidos, o
primeiro decide. Montar com o que já existe evita um segundo avaliador que só
teria como divergir.

> **Um tropeço que vale registrar:** a primeira versão testava `DISTINCT` como
> identificador, e ele é **palavra-chave** — exatamente o erro que eu já tinha
> cometido com o `ALL` do `<> ALL(…)`. O caso continuou reprovando até eu
> promover o `falta()` para `t()` e **ler a mensagem** em vez de supor. O
> `falta()` esconde o erro de propósito, para não poluir a saída; quando um
> conserto "não pega", promover é o primeiro passo.

### Como fechar lacuna sem estragar o outro dialeto

Toda lacuna cai em uma de três classes, e a classe decide o conserto. Errar a
classificação é o jeito de quebrar o dialeto que estava bom.

**1. Sintaxe que só um lado escreve → ADITIVO, risco zero.**
Acrescentar uma grafia nova não muda nenhuma consulta existente. Foi o caso
dos operadores `~`/`~*`/`!~`, do literal `DATE '…'`, de `SUBSTRING(x FROM n)`
e de `= ANY(…)`. O `~` nem motor novo precisou: é o `REGEXP` que já existia.

**2. Comportamento em que as referências CONCORDAM e nós divergimos → é
defeito nosso, conserta para os dois.**
`AVG` truncando, `LENGTH` por byte, `UPPER` sem acento, `WHERE a = b`
comparando com texto, `ORDER BY` de data que não ordenava. Aqui não há dialeto
a escolher — o `dialetocheck` confirma que o MySQL melhora junto.

**3. Comportamento em que as referências DISCORDAM → chave de dialeto.**
`LENGTH` (byte no MySQL, caractere no PG), `CONCAT` com nulo, ordem padrão dos
nulos, divisão inteira, `LIKE` sensível a caixa, `data + inteiro`. O motor já
tem o interruptor (`Sql_dialect & Tsql_lex_flg_mysql`) e cada uso ganha uma
função com nome próprio, para o comentário explicar **qual** referência quer
o quê.

> **A regra que evitou o pior erro:** quando dá para consertar por
> **tentativa extra** em vez de **transformação**, escolha a tentativa. O nome
> de tabela em maiúscula é o exemplo: o PostgreSQL dobra o identificador para
> minúscula, mas dobrar sempre quebraria uma tabela criada com aspas e
> maiúscula de verdade. Buscar primeiro pelo nome exato e só depois pela forma
> minúscula não muda **nenhuma** consulta que já funcionava — em nenhum dos
> dois dialetos.

E a rede de segurança é sempre a mesma: **`dialetocheck` em 485/485 antes e
depois**, em toda mudança. Foi ele que pegou o conserto do `CONCAT` vazando
para o operador `||`.

### Fechando as lacunas rastreadas: o alarme `NOVO!` funcionando

Depois de sete ampliações, a vez de atacar a **lista de lacunas** que a suíte
vinha rastreando. Oito fechadas de uma vez, e **todas avisaram sozinhas** com
`NOVO!` — que é exatamente para isso que o alarme existe:

```
NOVO!  operador ~          passou a funcionar: promova para t()
NOVO!  operador ~*         passou a funcionar: promova para t()
NOVO!  operador !~         passou a funcionar: promova para t()
NOVO!  classe de caracteres  passou a funcionar: promova para t()
NOVO!  ancora de fim         passou a funcionar: promova para t()
NOVO!  ORDER BY com CASE     passou a funcionar: promova para t()
```

| lacuna | conserto |
|---|---|
| `~`, `~*`, `!~`, `!~*` | o `~` é o **mesmo motor** do `REGEXP`/`RLIKE` que já existia; `~*` acrescenta `REG_ICASE`, e as formas negadas viram o operador positivo com `is_not`. O `!` só valia para `!=`, então `!~` morria em "caractere inesperado" |
| `ORDER BY 1` / `GROUP BY 1` | posição ordinal: a primeira coluna do SELECT, não a constante 1. A lista de colunas já está montada quando essas cláusulas são lidas |
| `ORDER BY -id`, `ORDER BY CASE …` | o parser exigia **identificador** no primeiro token antes de considerar expressão |

**A suíte foi de 96% para 98%** sem que nenhuma ampliação de corpus fosse
necessária — só fechando o que ela já apontava.

Restam 9, todas declaradas: `BETWEEN` com extremo nulo, `HAVING` sobre
agregado de expressão, `COUNT(DISTINCT expr)`, aritmética na chave do `ON`,
`IS DISTINCT FROM`, `EXCEPT`, `INTERSECT`, agregado sobre tabela derivada, e o
identificador sem aspas em maiúscula.

### Corpus em 502 casos: o texto acentuado saía cortado ao meio

Sétima ampliação: 462 → **502 casos**. A aposta desta rodada foi explícita: se
`LENGTH` e `UPPER` eram por byte, **o resto das funções de texto também
seria**. Eram — **oito divergências de uma vez**, todas em texto acentuado, e
as duas referências concordam entre si, então era defeito nosso nos dois
dialetos, não escolha de collation.

| função | dava | devia dar |
|---|---|---|
| `SUBSTRING('ação' FROM 1 FOR 4)` | `aç` + meio caractere | `ação` |
| `LEFT('ação',3)` | `aç` | `açã` |
| `RIGHT('ação',2)` | meio caractere + `o` | `ão` |
| `POSITION('ão' IN 'ação')` | 4 | 3 |
| `REVERSE('ação')` | bytes embaralhados | `oãça` |
| `LPAD('ão',4,'x')` | `xão` | `xxão` |
| `'ação' LIKE 'a__o'` | falso | verdadeiro |

Algumas não devolviam apenas o pedaço errado: **cortavam o caractere ao meio,
e o resultado nem era UTF-8 válido**. `REVERSE` embaralhava os bytes de dentro
de cada caractere.

Junto veio `CAST` com precisão e escala: só um número era aceito, e
`NUMERIC(12,8)` — a forma que o PostgreSQL escreve — morria na vírgula. Agora
a escala também **vale**: `CAST(10.0/3 AS NUMERIC(12,6))` sai com seis casas,
arredondado.

> A lição de método é a mais útil daqui: **um defeito encontrado é uma pista
> sobre onde procurar o próximo.** `LENGTH` por byte foi achado na terceira
> ampliação; procurar deliberadamente a mesma causa em funções vizinhas, três
> rodadas depois, rendeu oito.

### Corpus em 462 casos: `AVG` truncava, e um conserto que vazou

Sexta ampliação: 411 → **462 casos**, de novo escolhendo as áreas pelo risco —
escrita com condição complexa (`OR`, `NOT`, parênteses, coluna a coluna,
subconsulta correlata, `NOT EXISTS`), precedência booleana misturada, e
agregação sobre junção externa. **96%, zero divergências.**

**Essas três famílias passaram inteiras.** O caminho de escrita, que já tinha
dado vários defeitos, aguentou tudo o que joguei nele. Os dois achados foram
em agregação e em função de texto.

| defeito | natureza |
|---|---|
| `AVG` truncava na escala da coluna | `soma/contagem` em inteiro escalado: média de 100.50, 250.25 e 11.25 dava **120.66**, e as duas referências dão 120.666667 — que a duas casas é **120.67** |
| `CONCAT` com nulo | MySQL anula, PostgreSQL **pula** o nulo — as referências discordam, virou chave de dialeto |

O erro do `AVG` só aparecia **depois**, num `ROUND(AVG(x),2)`: a média sozinha
saía com duas casas e parecia certa.

> **Um conserto que vazou, e o corpus pegou.** `a || b` é montado como um nó
> `FN_CONCAT`, então a primeira versão do conserto de `CONCAT` mudou também o
> operador — e `cidade || 'x'` com cidade nula passou a devolver `'x'` em vez
> de nulo. O operador anula nos **dois** dialetos; só a função difere. Quem
> pegou foi um caso que já estava no corpus desde a terceira ampliação. O nó
> passou a carregar a marca `||` em `campo`, e o avaliador distingue a origem.

### Corpus em 411 casos: `WHERE a = b` comparava com o texto "b"

Quinta ampliação: 346 → **411 casos**, e desta vez as áreas foram escolhidas
de propósito entre as que costumam quebrar — lógica de três valores, colisão
de nome em junção, expressão em `GROUP BY`, coerção de tipos, negativos. Dois
defeitos, os dois silenciosos. **96%, zero divergências.**

> **Identificador sem qualificação do lado direito virava literal de texto.**
> `WHERE a = b` comparava a coluna `a` contra a string `"b"`. Medido:
> `id = id` devolvia **zero** linhas e `id <> id` devolvia **todas** — o
> oposto do certo, numa coluna `NOT NULL`, sem erro nenhum.
>
> Qualificar (`c.id = c.id`) sempre funcionou, e era isso que escondia o
> defeito: quem escreve com apelido nunca via.

> **Texto tinha duas ordens.** `sql_val_cmp` dobrava a caixa antes de
> comparar — o único lugar do motor que ignorava maiúscula. Discordava da
> comparação coluna-a-literal (`Tvar_compare`), da chave de ordenação
> (`strcmp`), do `MIN`/`MAX` de texto e da collation que o servidor
> **anuncia** (`utf8mb4_bin`).
>
> O sintoma só aparecia quando a condição caía na árvore de expressões em vez
> do atalho de `where[]`: `WHERE cidade = 'x'` respondia certo **sozinho** e
> errado com um `AND 1=1` do lado, porque a constante empurrava a avaliação
> para o outro caminho. **Duas respostas para a mesma pergunta, decididas por
> um detalhe de plano.**

Achar o segundo levou seis rodadas de diagnóstico, e o caminho é instrutivo:
a primeira hipótese (case-insensitive) foi **refutada** por uma sonda isolada,
a segunda (dados divergentes entre os dois lados) foi refutada por três casos
novos que comparam o conteúdo, e só a terceira — o mesmo `=` respondendo
diferente conforme o plano — sobreviveu. Os casos de diagnóstico ficaram no
corpus: são exatamente a regressão do defeito.

### Corpus em 346 casos: nenhum defeito novo, e uma escolha explicitada

Quarta ampliação: 294 → **346 casos** (nulo em agrupamento e conjunto,
subconsulta sem linhas e aninhada em dois níveis, mexer na própria chave
primária, data em agregação e agrupamento, cem linhas para ordenação e
agrupamento com volume, `LIKE` e comparação de texto). **96%, zero
divergências.**

Pela primeira vez uma ampliação **não achou defeito de motor**. Achou duas
outras coisas:

1. **Um erro meu no teste.** A carga de cem linhas usava `generate_series`,
   que é do PostgreSQL — oito casos reprovaram em cascata por causa da carga,
   não do motor. Um teste que usa recurso de um só lado não compara nada.
2. **Uma escolha de arquitetura que estava implícita.** `'Ana' > 'a'` é
   verdadeiro nas duas referências (MariaDB `utf8mb4_uca1400_ai_ci`,
   PostgreSQL `pt_BR.UTF-8`) e falso aqui, porque a **collation é binária** —
   que é o que o servidor anuncia (`utf8mb4_bin`).

   Não é defeito: é o único jeito de a comparação concordar com o que o
   `ORDER BY` do mesmo campo faz, porque **os índices são construídos na ordem
   binária**. Trocar a collation implicaria reindexar tudo e mudar a
   codificação de chave — decisão de arquitetura, não conserto. Fica
   registrada como divergência declarada, com alarme se algum dia mudar.

O que a rodada confirmou funcionando: nulo forma um grupo só no `GROUP BY` e
um valor no `DISTINCT`; subconsulta escalar sem linhas devolve nulo; `UPDATE`
da própria chave primária preserva a contagem; `DISTINCT`, `HAVING`, `ORDER
BY` e paginação sobre cem linhas.

### Corpus em 294 casos: uma consulta que TRAVAVA (2026-08-30)

Terceira ampliação: 245 → **294 casos** (transação com erro, upsert,
operadores de regex, aritmética de data, limites, identificadores,
subconsulta com comparador, ordenação por apelido). Nota caiu para 93%;
fechadas as lacunas, **96% com zero divergências**.

O achado desta rodada é o pior de todos os que a medição já produziu, porque
não é resposta errada — é **ausência de resposta**:

> `SELECT id FROM c WHERE v > (SELECT MIN(v) FROM c)` **travava a conexão.**
> `SQLN_SUB` é avaliado POR LINHA; quando a subconsulta varre a MESMA tabela
> do laço externo, os dois compartilham o cursor do `Tflat`, a varredura
> interna o rebobina e a externa recomeça para sempre. Com agregado do lado
> de fora não travava: respondia **zero**.
>
> O `IN (SELECT …)` nunca teve o problema porque resolve a subconsulta dentro
> do `sql_resolve`, **antes** de qualquer varredura. A escalar passou a fazer
> o mesmo: quem não depende da linha de fora vira literal no plano.

Os outros dois:

| defeito | causa |
|---|---|
| `SELECT DISTINCT <expressão>` devolvia **uma** linha | `if(!col->v) continue` — coluna calculada não tem `Tvar`, ficava fora da chave, todas as linhas empatavam |
| `DATE '2026-03-15' + 1` = **2027**, `DATE − DATE` = **0** | o texto ISO passava por `atof`, que para no primeiro traço |

A aritmética de data errava nos **dois** dialetos — as duas referências
concordam que a diferença é 14 dias. `data − data` dá dias nos dois; `data ±
inteiro` dá **data** no PostgreSQL e **número compacto** no MySQL, então
seguiu a chave de dialeto. E `EXTRACT(EPOCH FROM <data>)` conta meia-noite
**UTC**: `mktime` devolvia o epoch deslocado do fuso da máquina.

Aberto e rastreado: operadores de regex (`~`, `~*`, `!~`), identificador sem
aspas em maiúscula (o PostgreSQL dobra para minúscula), `ORDER BY` com `CASE`,
`IS DISTINCT FROM`, `EXCEPT`, `INTERSECT`, agregado sobre tabela derivada, e o
booleano `t`/`f`.

### Corpus em 245 casos, e a suíte que não reprova por lacuna declarada

Segunda ampliação: 175 → **245 casos** (conjuntos, mais formas de junção,
propagação de nulos, `CASE`, agregação com `ORDER BY`, `RETURNING`, restrições
de DDL, tipos nos limites, mais texto). Caiu para 96%; fechadas as lacunas,
**98%**, com o MySQL em **485/485**.

| lacuna | conserto |
|---|---|
| padrão de `NULLS` sem cláusula | era divergência declarada, virou **chave por dialeto**: nulo é o MAIOR valor no PostgreSQL e o MENOR no MySQL |
| `MD5` | função, pelo OpenSSL que a lib já usa |
| `CASE x WHEN a THEN …` | forma de busca por valor; cada ramo vira `x = a` sobre o mesmo nó, que o pool compartilha |

**A suíte agora sai com `rc=0`.** As quatro lacunas que restam são
registradas com `falta()` — não reprovam, e **avisam com `NOVO!` quando
fecharem**, que é quando o caso deve virar `t()`. As duas divergências de
booleano viram `diverge()`, com o mesmo alarme. É a mecânica que o
`dialetocheck` já usa e que já disparou sozinha mais de uma vez.

Sem isso o alvo ficaria permanentemente vermelho e sairia da rotina — e
suíte que ninguém roda não mede nada.

Aberto e declarado: `IS DISTINCT FROM`, `EXCEPT`, `INTERSECT`, agregado sobre
tabela derivada, e o booleano que o PostgreSQL imprime como `t`/`f` e o MySQL
como `1`/`0`.

### Corpus ampliado: 76 → 175 casos (2026-08-30)

O primeiro corpus tinha 76 casos e marcava 100%. Ampliado para **175** —
números e arredondamento, texto, datas, ordenação, subconsultas, agregação,
lógica, transações, mais formas de escrita e DDL — o número caiu para **94%**,
que é exatamente o motivo de ampliar. Fechadas as lacunas: **99%, zero
divergências**, com o MySQL em **485/485**.

O achado mais grave não era sintaxe:

> **`ORDER BY` sobre coluna DATE não ordenava.** Devolvia a ordem de
> varredura, sem erro. `sql_sort_num[k] = v->numeric` classificava a data como
> numérica — ela é, na forma compacta interna —, mas `sql_val_de_col` grava a
> chave como **texto ISO** de propósito. O comparador lia `.i`/`.u`, que
> ninguém preencheu: **todas as linhas empatavam**. Só aparecia quando a ordem
> física já não era a cronológica — por exemplo depois de apagar e reinserir.
> Foi assim que o corpus o pegou: a família de escrita roda antes da de datas.

O resto:

| lacuna | natureza |
|---|---|
| `MAX`/`MIN` de data devolvia `20260402` | mesma raiz: acumulador numérico para um valor guardado como texto |
| `NULLS LAST` era consumido e **ignorado** | ordem errada em silêncio; agora imposto, e sem inversão pelo DESC |
| `LTRIM`/`RTRIM` ausentes | função |
| `DATE '2026-03-15'` (literal tipado) | é um CAST, e virou o mesmo nó |
| `UPPER('ação')` dava `AçãO` | **defeito nosso nos dois dialetos** — MariaDB e PostgreSQL dão `AÇÃO` |
| `LENGTH('ação')` | 6 no MySQL (bytes), 4 no PostgreSQL (caracteres) — **as referências discordam entre si**, então é chave por dialeto, como a divisão inteira e o `LIKE` |

Aberto: `IS DISTINCT FROM` (1 caso), que pede nó próprio no avaliador; e
`UPPER`/`LOWER` só cobrem o bloco Latin-1 do UTF-8, que é onde moram os
acentos do português — fora dele o caractere sai como entrou, limitação
declarada em vez de tabela de caixa incompleta.

### Tabela derivada no JOIN: equivalência, não materialização

`JOIN (SELECT …) x ON …` passou a funcionar. Não há tabela temporária nem
resultado intermediário — a engine continua sem saber consultar um —, e sim a
equivalência exata da forma comum, aplicada por **reescrita de texto**, que é
a mesma técnica que a CTE já usa:

```sql
JOIN (SELECT <cols> FROM t WHERE <c>) x ON <j>
  ==  JOIN t x ON <j>  …  WHERE (<c com as colunas prefixadas por x>)
```

O filtro interno sai qualificado: `p.valor > 20` vira `x.valor > 20`, e a
troca é feita sobre o **texto cru de cada token** — literais, sinais e
espaçamento saem byte a byte como entraram, só o identificador de coluna ganha
o prefixo.

**O que é recusado, e por quê** (nunca aceito e ignorado):

| forma | motivo |
|---|---|
| `DISTINCT`, `GROUP BY`, `HAVING`, `ORDER BY`, `LIMIT`, `UNION`, `JOIN` por dentro | mudam a **cardinalidade**; a junção direta não é equivalente |
| `WHERE` por dentro num `LEFT`/`RIGHT JOIN` | levar o filtro para fora transformaria a junção externa em **interna** — o erro clássico dessa reescrita |
| `FROM` interno que não seja uma tabela simples | fora da equivalência |

Divergência declarada: como `x` vira apelido da tabela real, uma coluna que a
subconsulta **não** projetou continua visível por `x.`. Isso aceita consulta
que o PostgreSQL recusaria — laxidão, não resposta errada.

O `pgdialetocheck` afirma as duas metades: seis formas suportadas comparadas
com o PostgreSQL (inclusive filtro dentro, dentro-e-fora, e qualificador
interno) e **quatro recusas**, que reprovam se algum dia passarem a ser
aceitas. O `observiumquerycheck` compara a derivada com a junção direta
equivalente — duas afirmações, não uma: um literal sozinho provaria só que a
resposta não mudou, e o defeito que isto guarda era responder o total da
tabela sozinha, um número estável e errado.

> Medido na base real do Zabbix: a forma derivada e a direta dão **19.228**.
> A versão defeituosa dava 425 — o total de `hosts`, sem filtrar nada.

### O índice que não guardava a linha: UNIQUE composto com nulo (2026-08-31)

O sintoma foi uma violação de chave estrangeira ao apagar hosts:

```
Cannot delete or update a parent row: a foreign key constraint fails
(`item_discovery`, CONSTRAINT `c_item_discovery_3` FOREIGN KEY (`lldruleid`)
 REFERENCES `items` (`itemid`))
```

A recusa em si estava **certa** — as duas referências declaram essa FK sem
cascata, e havia mesmo 49 linhas apontando para as regras. A pergunta era por
que o Zabbix não as tinha apagado antes.

#### A medida que abriu o caso

Criando um item e uma linha filha na mesma base, e apagando o item:

| passo | resultado |
|---|---|
| a linha filha existe (pela PK) | 1 |
| `DELETE FROM items WHERE itemid=…` | DELETE 1 |
| a linha filha sumiu? | **1 — sobreviveu** |
| o mesmo DELETE da cascata, à mão | **DELETE 0** |

A cascata não estava quebrada: **a busca por `itemid` é que não achava a
linha.** Confirmado em produção, só com leitura:

| linha | `WHERE itemid = X` | `WHERE itemid + 0 = X` |
|---|---|---|
| `parent_itemid` **NULO** | **0** | 1 |
| `parent_itemid` preenchido | 1 | 1 |

E o `EXPLAIN` apontou o índice: `item_discovery_1`, que é
**UNIQUE (itemid, parent_itemid)** — com `parent_itemid` nulo em **8.077 das
8.154 linhas**.

#### A causa

Em `dbflat.c`, um índice UNIQUE **não guarda** a linha cuja chave tem campo
nulo (`Tkey_hasnull`). Isso é deliberado e correto para a *unicidade* — é o
que permite vários nulos num UNIQUE. Mas torna o índice **incompleto para
busca**: sondar por ele perde exatamente essas linhas, sem erro.

O caminho de `ORDER BY` em `sql_choose_scan_on()` já tinha essa guarda, com o
comentário explicando o problema. **Faltava no caminho de sondagem** — o que o
`WHERE` usa.

`sql_key_indexa_tudo()` responde se o índice guarda toda linha, e vale para
**todos** os campos da chave, não só o comparado: basta um nulável adiante
para a linha faltar. O `sql_find_key()` passou a **preferir** um índice
completo — `item_discovery.itemid` tem o UNIQUE do Zabbix (incompleto) e o
índice da própria FK (completo), então a sondagem continua indexada.

> **Superado em 0.5.10-1~uniquenull1 (27/09/2026).** A guarda deixava o UNIQUE
> anulável sempre fora do plano. No GLPI, 55 de 161 UNIQUE estavam nessa
> situação, e um ranking do dashboard passou de 16 s. Agora esse índice é uma
> árvore com recid (`Tkey.unico`), a linha NULL entra, e a unicidade é
> conferida na escrita (`Tkey_put`). `sql_key_indexa_tudo()` não existe mais.

#### O rastro que isso deixou

Toda cascata `ON DELETE CASCADE` sobre uma tabela nessa forma apagava **zero
linhas em silêncio**. Restaram 25 linhas órfãs em `item_discovery` — linhas
cujo `itemid` já não existe, um estado que a FK deveria tornar impossível. E
qualquer consulta do Zabbix que filtrasse `item_discovery.itemid` voltava
vazia, o que explica a exclusão de host travar: o Zabbix concluía que não
havia protótipo dependente e não os apagava antes.

Corpus: seis casos novos em cada dialeto — busca e `DELETE` por coluna cuja
chave composta tem nulo. **532/532 no PostgreSQL, 502/502 no MySQL.**

**A lição:** um índice que não contém todas as linhas não é uma otimização, é
uma resposta errada esperando um plano que o escolha. A guarda tem de estar em
todo caminho que sonda, não só no que ordena.

### 1 regra de 3: `DISTINCT` ignorava as colunas do `*` (2026-08-31)

O host dizia **3 regras de descoberta** na aba e listava **1**. Duas hipóteses
minhas falharam antes desta — e o que resolveu não foi reproduzir o sintoma,
foi **capturar a consulta**.

`SCHIPMY_PGTRACE=1` no serviço, uma recarga da página, e o SQL apareceu:

```sql
SELECT DISTINCT i.*, ir.state, COALESCE(ir.error,'') AS error
  FROM hosts h, items i LEFT JOIN item_rtdata ir ON i.itemid=ir.itemid
 WHERE i.flags IN (1,5) AND i.hostid=999907 AND h.hostid=i.hostid
   AND h.status<>3
 ORDER BY i.name LIMIT 1001
```

Medido na mesma base, na hora:

| consulta | linhas |
|---|---|
| a consulta exata da página | **1** |
| a mesma **sem** `DISTINCT` | 3 |
| `SELECT DISTINCT i.*` | **1** |
| `SELECT DISTINCT i.itemid, i.name` | 3 |

`sql_distinct_key()` montava a chave percorrendo as colunas do `SELECT`, e uma
coluna `*` não tem `Tvar` — caía no mesmo `continue` que já tinha derrubado as
colunas calculadas antes (o comentário sobre isso estava lá, três linhas
acima). Sobrava na chave só o que fosse nomeado: `ir.state` valia `0` e o
`error` valia `''` nas três linhas, então as três empatavam e sobrava uma.

**As colunas do `*` entram por hash, não por texto.** `items` tem 55 colunas;
o texto delas não cabe nos 512 bytes da chave e seria cortado — e chave cortada
volta a empatar linhas diferentes, que é exatamente o defeito que se está
corrigindo. É o mesmo FNV-1a do `GROUP BY`, alimentado campo a campo.

#### Um falso positivo que o próprio corpus pegou

O caso de teste que escrevi usava `LEFT JOIN … ON p.id = -1`, e o motor
recusou: a detecção de aritmética no `ON` (entregue no mesmo dia) tomava o
sinal do literal por operação. Sinal só é aritmética depois de um **operando**
— identificador, número, texto ou `)`. Corrigido junto; sem isso, todo
`LEFT JOIN` com literal negativo no `ON` era recusado por engano.

Corpus: **524/524 no PostgreSQL, 494/494 no MySQL.**

**A lição de método, de novo:** duas hipóteses plausíveis e medidas — o cast do
`ANY` (6.290 recusas reais) e a estrela com colunas extras (perda real) —
estavam certas como defeitos e **erradas como causa deste sintoma**. O que
fechou foi o trace. Corrigir defeito real não é o mesmo que explicar o sintoma
relatado, e vale dizer qual dos dois se está fazendo.

### 6.290 recusas por um cast: `= ANY(ARRAY[...]::bigint[])` (2026-08-30)

O sintoma foi um host que dizia ter **3 regras de descoberta e listava 1**.

O motor não estava errado sobre os dados: `COUNT` dizia 3 e a listagem trazia
as 3, em todas as formas de junção que a página poderia montar. O erro estava
em outro lugar — no log do servidor:

```
6290  funcao desconhecida: 'any'      (usuario='zbxpg', num único dia)
```

A forma recusada é a que o Zabbix usa para **lista de IDs** no PostgreSQL:

```sql
WHERE itemid = ANY(ARRAY[1,2,3]::bigint[])
```

Sem o cast, funcionava. Com o cast, não. O parser já consumia `ARRAY[...]`,
mas não o `::bigint[]` pendurado no fim: o fecho do `ANY(` não casava, a
condição caía no parser de expressões e o cliente recebia
**`funcao desconhecida: 'ANY'`** — um erro que não aponta para o cast, e por
isso a causa ficou escondida atrás do sintoma errado.

`sql_pula_cast_vetor()` consome o cast nas três formas: `ARRAY[...]`,
`ARRAY(...)` e o literal `'{1,2,3}'`. O tipo não muda o conjunto de valores —
é embalagem que o PostgreSQL exige para saber que array construir.

Cobertos e medidos contra o PostgreSQL real: `::bigint[]`, `'{...}'::bigint[]`,
`<> ALL(ARRAY[...]::int[])` e o cast com tamanho (`::numeric(10,2)[]`).

Corpus: **521/521 no PostgreSQL.**

**A lição de método:** o erro que chega ao cliente pode apontar para o lugar
errado. `funcao desconhecida: 'ANY'` fez parecer que faltava a função `ANY` —
que existia e funcionava. O que revelou a causa foi **contar as recusas no log
do servidor**, não reproduzir o sintoma.

### `SELECT i.*, ir.state` perdia metade da lista (2026-08-30)

O sintoma chegou pelo frontend, não pelo banco:

```
Undefined array key "state"  [host_discovery.php → configuration.host.discovery.list.php:300]
Undefined array key "error"  [... :333]
```

A API do Zabbix pede `API_OUTPUT_EXTEND`, que gera

```sql
SELECT i.*, ir.state, ir.error
  FROM items i LEFT JOIN item_rtdata ir ON ir.itemid=i.itemid
```

O servidor devolvia **55 colunas, todas de `items`**. `ir.state` e `ir.error`
sumiam — sem erro, sem aviso. O PHP recebia a linha sem essas chaves e
reclamava de chave inexistente.

**A causa eram duas, no mesmo lugar.** Em `sql_cb_cols_ex()`:

- um `*` na **primeira** posição expandia e fazia `return` — tudo depois dele
  era ignorado;
- um `*` em posição **posterior** caía no `if(!col->v) continue` — o `*` é que
  sumia.

Ou seja: `*` e qualquer outro item **nunca coexistiam**, e nos dois sentidos a
perda era silenciosa. Medido:

| consulta | antes | depois |
|---|---|---|
| `SELECT a.*, b.st, b.err` | `id\|nome` | `id\|nome\|st\|err` |
| `SELECT b.st, a.*` | `st` | `st\|id\|nome` |
| `SELECT a.*, b.*` | `id\|nome` | `id\|nome\|id\|st\|err` |

O mesmo defeito estava nos **dois** caminhos de emissão, o de callback (que
serve os dois protocolos) e o JSON. Os dois foram corrigidos: o `*` passou a
expandir **no lugar**, como mais um item da lista.

#### O segundo defeito, que só apareceu depois de corrigir o primeiro

Com `SELECT a.*, 1 AS k` a expressão saía **0**. A emissão casava *posição da
saída* com *coluna do plano* (`p->cols[i]`) — o que só funciona enquanto nada
expande. Depois do `*`, a posição 2 da saída procurava `cols[2]`, que não
existe, e emitia 0.

`Tsql_plan` ganhou `cb_col[]`: de qual coluna do plano veio cada posição da
saída. Como é struct pública da libschip, exige `make clean && make` nos dois
lados — a regra do CLAUDE.md vale aqui.

Corpus: seis casos novos no PostgreSQL e quatro no MySQL, incluindo a forma
exata do Zabbix (`LEFT JOIN` sem par do outro lado). **517/517 e 492/492.**

### O housekeeper volta a apagar: `ctid = any(array(...))` (2026-08-30)

O housekeeper do Zabbix apaga em lotes assim:

```sql
DELETE FROM history WHERE itemid=N AND ctid = any(array(
    SELECT ctid FROM history WHERE itemid=N LIMIT 5000))
```

`ctid` é o endereço físico da linha no PostgreSQL. **O Zabbix não quer o
endereço** — quer apagar até *n* linhas que casem com a condição. O `ctid` está
ali só porque o PostgreSQL não aceita `LIMIT` em `DELETE`. E isso o motor já
fazia:

```sql
DELETE FROM history WHERE itemid=N LIMIT 5000
```

Então a reescrita é essa, e a equivalência **é conferida, não suposta**: a
tabela de dentro tem de ser a de fora, e a condição de dentro tem de ser a de
fora. Qualquer diferença e a consulta segue para a recusa de sempre — nunca
para um `DELETE` que apaga outra coisa. Medido no laboratório: com tabela
interna diferente, ou condição interna diferente, a resposta é o erro antigo e
**nenhuma linha some**.

Isso **não implementa `ctid`**. Nenhuma outra forma de `ctid` passa a
funcionar; as duas referências continuam divergindo nisso. É um caminho fechado
para uma consulta específica, com a prova junto.

As quatro formas que o Zabbix emite estão cobertas e medidas: condição simples
(`history`, `trends`), três `AND` encadeados (`problem`), comparação por `<`
(`sessions`), e sem condição nenhuma. O corpus afirma o **valor** contra o
PostgreSQL real, não a aceitação: apagar 2 de 5 tem de deixar 3 nos dois.

**Em produção:** antes, cada ciclo do housekeeper acumulava falhas; agora um
ciclo forçado completa em 0,019 s com **zero** falhas de `ctid`. Ele apaga 0
linhas porque nada passou da retenção ainda — a base tem cerca de um dia e
`hk_history_global=0`, então vale a retenção de cada item. O que estava
quebrado era o comando; ele agora é aceito e apaga o conjunto certo.

Corpus: **511/511 no PostgreSQL.**

### Os dois últimos: agregado sobre derivada e aritmética no ON (2026-08-30)

Os dois casos que faltavam para fechar o corpus, e a mesma decisão nos dois:
**equivalência, não maquinaria nova.**

`SELECT MAX(s) FROM (SELECT ... ) z` — o agregado externo é **acumulável linha
a linha**, e as linhas da derivada já passam pelo callback. Não precisa de
tabela temporária: `MIN/MAX/SUM/AVG/COUNT` somam no caminho. O que continua
fora é o que exige *reconsultar* o resultado intermediário — juntar com a
derivada, `ORDER BY` sobre ela, `GROUP BY` externo.

`JOIN ... ON a.id = b.id + 0` — a junção casa coluna com coluna, que é o que
permite usar índice; com chave calculada não há chave para posicionar. Mas a
equivalência é exata:

```
A JOIN B ON <e>   ==   A CROSS JOIN B WHERE (<e>)
```

`CROSS JOIN` e não vírgula: a junção por vírgula **exige** igualdade
coluna-a-coluna no WHERE para ligar as tabelas, e uma chave calculada não é
isso. `CROSS JOIN` diz ao planejador, sem mentir, o que a consulta é: produto
filtrado. `LEFT/RIGHT JOIN` é recusado com motivo — levar a condição para o
WHERE transformaria a junção externa em interna.

Corpus: **504/504 no PostgreSQL, 488/488 no MySQL.**

#### O defeito que quase passou: o `;` no fim

As duas reescritas montam SQL novo colando *o resto da consulta* e depois um
`WHERE`. Se o texto termina em `;`, o `WHERE` sai **depois** do terminador — e
o motor responde a consulta sem ele. Produto cartesiano, **sem erro nenhum**.

Medido no Zabbix real:

| consulta | resposta |
|---|---|
| `... JOIN items i ON h.hostid = i.hostid + 0` | 17.172 (certo) |
| a mesma, com `;` no fim | 6.645.564 = 387 × 17.172 |

O corpus não pegou porque a suíte envia consultas **sem** terminador — e o
`psql -c` do usuário envia com. Dois testes que não se distinguiam em nada
exceto um caractere davam respostas diferentes por um fator de 387.

A correção é na origem: `sql_len_sem_terminador()` corta `;` e espaço à direita
antes de qualquer reescrita. E cada reescrita ganhou **caso próprio com `;`**
nos dois corpora, porque o que não está no corpus volta.

Vale registrar de onde veio: a reescrita da tabela derivada, entregue antes
nesta mesma sessão, tinha o mesmo defeito e ninguém tinha notado. Ele só
apareceu porque uma verificação contra dado real usou `;` por acaso.

### Medindo o dialeto: `pgdialetocheck` (2026-08-30)

O dialeto MySQL tinha número — `dialetocheck`, 484 casos contra um MariaDB de
verdade. O PostgreSQL **não tinha**, e "100% do dialeto" era opinião. Agora
tem espelho: `test/pgdialeto.c` roda o mesmo SQL contra o schipmyserver e
contra um **PostgreSQL real**, e compara a RESPOSTA, não a ausência de erro.

Quatro veredictos, iguais aos do `dialetocheck`: `ok`, `FALTA` (o PostgreSQL
aceita e nós não), `DIFERE` (os dois aceitam e discordam — pior que faltar) e
`??` (nem o PostgreSQL aceita, então o caso é meu erro).

A referência é externa e o alvo **pula limpo** quando ela não responde. Nesta
máquina não há servidor PostgreSQL (só cliente), então o caminho é um túnel:

```bash
ssh -N -L 15998:127.0.0.1:5432 root@<host> &
make pgdialetocheck
```

**Primeira medida: 88% (59 de 67).** Depois de fechar as lacunas: **98%**,
com zero divergências.

| lacuna | conserto |
|---|---|
| `SUBSTRING(x FROM n FOR m)` | sintaxe com palavra-chave no lugar da vírgula; a forma com vírgula segue valendo |
| `POSITION(a IN b)` | é o `LOCATE` do MySQL, até na ordem dos argumentos — só o nome e a sintaxe mudam |
| `= ANY(...)` e `<> ALL(...)` | são `IN` e `NOT IN` escritos de outro jeito; `ARRAY[...]`, `ARRAY(...)` e `'{...}'` são embalagens da mesma lista |
| `1.9::int` dava 1 | **divergia dos DOIS dialetos**: PostgreSQL e MariaDB dão 2 |

Duas coisas que só a medição mostra:

1. **`= ANY` era a peça que faltava para o housekeeper.** Fechado o `= ANY`,
   o que resta para o `ctid = any(array(select ...))` é o `ctid`.
2. **Havia um teste afirmando o próprio defeito.** O `pgcheck` exigia
   `10.5::int = 10`. Perguntei às duas referências e elas concordam entre si:
   10.5 → 11, 11.5 → 12, −10.5 → −11 (meio afastado do zero). O teste não
   media o dialeto, media o truncamento do motor — e teste que afirma o
   defeito é pior que teste ausente, porque o **defende**.

Falta 1 caso: tabela derivada no `JOIN`, recusada de propósito enquanto não
houver execução de verdade.

### O erro vazio, de verdade: duas respostas para o mesmo comando

A seção abaixo achou uma causa real, mas **não era a principal**. O erro
continuou. O que fechou o caso foi reproduzir sob concorrência, que é a
condição que a tela de painel do Zabbix cria (cada widget é uma requisição, e
cada requisição abre a sua conexão):

```
$ hammer.sh 40 15          # 40 conexoes, 15 rodadas cada
tentativas: 600
falhas: 22
  21 tipo de mensagem 0x5a chegou do servidor enquanto estava ocioso
  20 tipo de mensagem 0x43 chegou do servidor enquanto estava ocioso
```

`0x43` é `CommandComplete` e `0x5a` é `ReadyForQuery` — o par que uma consulta
bem-sucedida emite. A libpq estava recebendo **uma resposta inteira a mais**.

Quando o banco já tem dono, o worker **estaciona** o pacote inteiro e o
reapresenta no fim da transação alheia — a resposta sai lá. Mas o
`pgwire.c` nunca consultava `trans_espera`: emitia o `ReadyForQuery` na hora
**e** a resposta completa na reapresentação. O lado MySQL nunca teve o defeito
porque devolve `My_intro_yes` antes de escrever qualquer coisa.

A conexão ficava deslocada e morria sem mensagem. Daí `[BEGIN] []`.

Três consertos, do mais para o menos importante:

1. **`Pg_send_ready` não escreve com a conexão estacionada.** Guarda única,
   cobre todos os caminhos do protocolo simples. → 78 falhas caíram para 2.
2. **Estacionar também quando o dono é LOCAL** (`Tdb_intrans`), não só quando
   é de outro processo: perder o CAS para outra conexão do mesmo worker
   também tem quem acorde. → 2 falhas caíram para **0 em 600**.
3. **Erro do MySQL escrito em conexão PostgreSQL.** Três lugares em código
   compartilhado — o prazo da espera (`1205`), a consulta cancelada (`1317`)
   e a falha de fsync (`1030`) — chamavam `My_send_err` direto. Numa conexão
   PG isso despeja um pacote MySQL no meio do fluxo. Agora passam pela camada
   neutra, com `Srv_e_lock_timeout` (55P03), `Srv_e_query_canceled` (57014) e
   `Srv_e_disk_sync` (58030).

O `pgcheck` ganhou a regressão: com o banco tomado por outra conexão, o
`BEGIN` disputado é enviado **assíncrono** (síncrono o teste travaria a si
mesmo), e afirma-se que ele deu **UMA** resposta e que as duas conexões
seguem alinhadas depois.

> Sobra 1 recusa em 1.200 tentativas com 60 conexões: `nao foi possivel
> iniciar transacao`, erro honesto e com texto. É o limite real de **uma
> transação de escrita por vez**, não dessincronia.

### `Error in query [BEGIN] []` — a primeira causa (2026-08-30)

O frontend falhava no primeiro comando da requisição com **erro vazio**:

```
Error in query [BEGIN] []
```

Vazio é o dado importante. O Zabbix conecta com `pg_connect()` — **não**
persistente —, então a conexão nasceu naquela requisição; e `pg_last_error()`
sem texto quer dizer que a conexão morreu antes de qualquer resposta, não que
o servidor recusou.

A causa estava na condição que estaciona um `BEGIN` disputado:

```c
if(_db_erro_cod == Tdb_err_reclock || Tdb_trans_foreign(db) != 0) {
    c->trans_espera = True;
```

Estacionar tira o socket do epoll e espera o **fim da transação alheia**.
Isso funciona para `Tdb_trans_foreign`: o COMMIT do dono acorda a fila. Não
funciona para `Tdb_err_reclock` — trava de **registro** —, porque ninguém
emite fim-de-transação por uma trava de registro. A conexão ficava fora do
epoll até o prazo de 50 s (`SCHIPMY_LOCK_WAIT`), que é mais que o tempo de
requisição do PHP: o cliente desistia antes e a conexão caía. O mesmo
acontecia com o `zabbix_server`, que registrava
`SSL connection has been closed unexpectedly`.

Só transação alheia estaciona. Trava de registro recusa na hora, com
mensagem — pior desempenho sob disputa, e muito melhor diagnóstico do que um
erro sem texto.

> **Reiniciar o `schipmyserverd` derruba as conexões abertas**, e a requisição
> em curso do frontend falha uma vez. Recarregar a página basta; não é o mesmo
> defeito.

### A coluna "Nome" em branco: o pool de expressões (2026-08-30)

Em **Dados recentes**, com um host escolhido, a coluna `Nome` vinha vazia em
todas as linhas — as etiquetas apareciam, o nome não.

O nome exibido não sai de `items.name`. Sai de `item_rtname.name_resolved`,
por `LEFT JOIN ... USING (itemid)` embrulhado em `COALESCE(...,'')`. A tabela
tinha **467 linhas para 663 itens**; para o host da tela, 46 de 71. Sem linha,
o `COALESCE` devolve `''` — nome em branco, sem erro nenhum.

O frontend grava essa tabela com **uma tupla por item e `UPPER(...)` em cada
uma**:

```sql
INSERT INTO item_rtname (itemid,name_resolved,name_resolved_upper)
VALUES (1,'a',upper('a')),(2,'b',upper('b')), ...
```

O pool de nós de expressão (`SQL_MAX_NOS`, 1024) é do **plano inteiro**, e
cada `upper('...')` custa 2 nós. Os nós nunca eram devolvidos entre tuplas,
então a tupla **513** esgotava o pool e o comando falhava. Reproduzido: um
INSERT de 3.000 tuplas parava em `tupla 513`.

Pior que a falha: a **mensagem mentia**. O laço de valores quebrava com o erro
verdadeiro em `r->error`, e logo abaixo `if(l->cur!=TK_RPAREN)` sobrescrevia
com `')' esperado na tupla 513` — erro de sintaxe apontando uma tupla que
estava perfeita.

Dois consertos:

1. **Devolver os nós depois de avaliar.** A expressão em `VALUES` é constante
   e vira valor na hora; ninguém aponta para os nós dela. `p->nnos` volta ao
   que era antes de cada tupla. Medido: 3.000 tuplas entram inteiras.
2. **Não sobrescrever o erro real** — `if(!r->ok) break;` antes da checagem do
   `)`.

Regressão no `observiumquerycheck`: 600 tuplas com `UPPER()` em cada uma, com
afirmação de que a de índice 512 (a 513ª) tem o valor certo.

> As linhas que faltavam foram preenchidas na base existente a partir de
> `items.name`. Itens criados daqui em diante entram pelo caminho corrigido.

### O housekeeper nunca rodou (2026-08-30)

Achado no log enquanto eu perseguia outra coisa: **6.290 falhas acumuladas**,
uma rajada de ~630 a cada ciclo, desde a migração. Histórico, tendências e
eventos nunca foram expurgados — o banco só crescia.

```
executing housekeeper
[Z3005] query failed: PGRES_FATAL_ERROR:ERROR: funcao desconhecida: 'any'   (x629)
```

O SQL está no binário do `zabbix_server`:

```sql
delete from %s where %s and ctid = any(array(select ctid from %s where %s limit %d))
```

Nada disso é gratuito: `ctid` é o identificador **físico** de linha do
PostgreSQL, e `= any(array(subconsulta))` existe só porque o PostgreSQL não
aceita `LIMIT` num `DELETE`. É a forma que o Zabbix usa para apagar em lotes
de `MaxHousekeeperDelete` linhas.

O mesmo binário carrega a forma sem lote — `delete from %s where %s` — e é
ela que o Zabbix emite quando o lote é desligado:

```ini
MaxHousekeeperDelete=0
```

Com isso o ciclo passa a rodar limpo (medido: 1.671 linhas em 0,075 s, zero
falhas). **Esta linha é obrigatória para o Zabbix sobre este motor**, e o
padrão do arquivo de configuração (5000) é justamente o que não funciona.

> **Como conferir numa instalação:**
> `grep -c "funcao desconhecida" /var/log/zabbix/zabbix_server.log`
> deve ser 0. O housekeeper falha em silêncio para o operador — nada na
> interface diz que o expurgo não acontece.

Fechar isso no motor pede três coisas que compõem: `= ANY(...)`/`<> ALL(...)`
como `IN`/`NOT IN`, `array(...)` como embalagem, e `ctid` como pseudocoluna de
identidade de linha (o `recid` daqui). As duas primeiras são baratas; a
terceira é o trabalho de verdade. Enquanto não existirem, `MaxHousekeeperDelete=0`
é a configuração correta, não um contorno temporário.

### Fechado em 0.3.78: instalação nova já não repete o problema

O conserto descrito acima era da **base**, não do motor, e por isso um Zabbix
instalado do zero voltava a nascer com `name_upper` vazio.

O motor passou a aceitar `CREATE FUNCTION … LANGUAGE plpgsql` e
`CREATE TRIGGER … EXECUTE FUNCTION f()`, resolvendo pelo corpo guardado. Não
foi preciso implementar linguagem nova: o corpo das funções de gatilho do
PostgreSQL já **é** `BEGIN <comandos> END`, que é o SQL/PSM que o
interpretador daqui fala; faltava a grafia. O esquema oficial 7.4 carrega sem
filtro — 207 tabelas, 64 funções, 65 gatilhos, zero erros — e `make
zbxtriggercheck DUMP=<esquema>` é a regressão.

Isso liga os 63 gatilhos de `changelog` junto, o que é fiel ao PostgreSQL real
e é justamente o que a sincronização incremental do Zabbix 7.4 exige (ver
`docs/ZABBIX_CHANGELOG_TRIGGERS.md`).

### Aberto, e com a evidência mais fraca do que eu escrevi antes

**Correção de uma afirmação anterior deste documento.** Eu havia registrado
que `dbschip-admin -o index` "não reconstrói", como defeito aberto. Reexaminado
num laboratório controlado, o que dá para sustentar é menos que isso:

- **`-o index` termina em 0,084 s** sobre uma tabela de 200 mil linhas com
  três índices somando 8,5 MB. Ler 13,8 MB de dados e reescrever 8,5 MB de
  índice não acontece nesse tempo — ele quase certamente **não** faz uma
  reconstrução completa.
- **Não consegui construir um caso em que isso importe.** Guardei o `.idx`,
  inseri linhas novas, devolvi o arquivo antigo por cima — e a consulta pelo
  índice (`EXPLAIN` confirma `key: gk`) **continuou achando as linhas novas**.
  Um índice comprovadamente atrasado não produziu resposta errada.
- O episódio original de índice corrompido **foi real e medido** (contagem e
  listagem do mesmo `WHERE` discordavam), mas o arquivo que preservei já não
  reproduz o efeito contra os dados de hoje, que mudaram desde então.

Então: a suspeita sobre o tempo permanece, a conclusão sobre o efeito não se
sustenta com a evidência que tenho. O procedimento de reparo recomendado
continua sendo **apagar o `.idx` e reabrir** — não porque `-o index` esteja
provadamente quebrado, mas porque o caminho de recriação na abertura é o único
cujo funcionamento eu medi diretamente.

### O que fica de fora

| | natureza |
|---|---|
| 64 funções **PL/pgSQL** e os 65 gatilhos `changelog` que dependem delas | limitação declarada; o Zabbix os usa para sincronizar configuração com **proxy** |
| **TimescaleDB / hypertable** | não implementado; `pg_extension` devolve vazio de propósito. O levantamento do terreno, com números medidos e ordem de entrega, está em [HYPERTABLE.md](HYPERTABLE.md) |
| ~~Linha de `COPY` acima de 32 KB~~ | resolvido em 0.4.61 (limite agora é a mensagem de 1 GiB) |
| Erro de **sintaxe** no meio de uma mensagem com várias instruções | o PostgreSQL recusa a mensagem inteira antes de executar; aqui as instruções anteriores respondem (a transação implícita desfaz o que gravaram). Ver `docs/zabbix-alertas-2026-09-15.md` |
| `ALTER`/`DROP`/`RENAME` dentro de transação | viram fronteira: confirmam o DML anterior (no PostgreSQL seria desfeito); antes o ROLLBACK destruía o banco |
| FK **auto-referenciada** não é imposta no INSERT | ver o item 4 |

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*
