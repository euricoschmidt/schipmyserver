> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Verificação independente do MSSQL/TDS — 2026-09-23

> **Entregue na 0.5.7** (23/09/2026). As versões `0.5.6~auditN` citadas
> abaixo foram builds de trabalho e nunca foram liberadas; tudo o que elas
> carregavam está no pacote `schipmyserver_0.5.7_amd64.deb`. Ver
> [atualizacao-0.5.7.md](atualizacao-0.5.7.md).

Feita com o **cliente real da Microsoft** (`sqlcmd`, o Go-based moderno) contra
uma instância isolada no `root@subspace`, com a `0.5.6~audit6` instalada. A
suíte própria (`make mssqlcheck`, 107 testes em 11 famílias, e `make tdscheck`)
passa integralmente — mas teste da casa só prova o que foi implementado, e o
objetivo aqui era outro: descobrir o que um cliente de verdade encontra.

## Veredito

A base está sólida. O protocolo TDS 7.4 conversa com o `sqlcmd` real sem
remendo, leitura e escrita estão corretas, transações funcionam e um erro não
desloca a conexão. O que falta é dialeto, não protocolo — com **uma exceção
séria**, que é um defeito de dado silencioso.

## O que foi verificado funcionando

Handshake e conexão com `sqlcmd` real; `@@VERSION` responde.

| categoria | verificado |
|---|---|
| Consultas | `TOP n`, `OFFSET/FETCH`, `ORDER BY`, `WHERE`, `GROUP BY`+agregados, `LIKE`, `IN`, `BETWEEN`, `JOIN`, subconsulta escalar, `CASE` |
| Escrita | `INSERT`, `UPDATE`, `DELETE`, `CREATE TABLE`, `DROP TABLE` — todos com valor conferido |
| Transações | `BEGIN TRANSACTION`/`COMMIT`/`ROLLBACK` |
| Sintaxe T-SQL | `[colchetes]`, CTE (`WITH`), janela (`ROW_NUMBER() OVER`), `IDENTITY(1,1)` |
| Funções | `ISNULL`, `LEN`, `SUBSTRING`, `CAST`, `YEAR`, `COALESCE`, `CONCAT`, `IIF`, `CHARINDEX`, `GETDATE` |
| Catálogo | `sys.tables`, `sys.columns`, `INFORMATION_SCHEMA.TABLES`, `INFORMATION_SCHEMA.COLUMNS`, `DB_NAME()` |
| Robustez | erro de tabela inexistente não desloca a conexão; a consulta seguinte responde certo |

> Nota de método: uma primeira rodada acusou falha em todas as escritas. Era
> **erro meu** — o escape do shell transformava `'texto'` em `"texto"`, que em
> T-SQL é identificador, não literal. Refeito com arquivo `.sql` e `GO`, tudo
> passou. Registro porque o modo de errar é fácil de repetir.

## Defeitos encontrados

### 1. ~~`+` faz soma numérica onde T-SQL concatena~~ — **CORRIGIDO** (`0.5.6~audit7`)

Em T-SQL o `+` é o **único** operador de concatenação (`||` não existe lá).
Estava caindo na aritmética:

| expressão | antes | agora | SQL Server |
|---|---|---|---|
| `'a'+'b'` | `0` | `ab` | `ab` |
| `UPPER('ab')+LOWER('CD')` | `0` | `ABcd` | `ABcd` |
| `nome+'-x'` | `0` | `disco-x` | `disco-x` |
| **`'5'+'5'`** | **`10`** | `55` | `55` |
| `1+1` | `2` | `2` | `2` |
| `'5'+5` | `10` | `10` | `10` |
| `'a'+NULL` | NULL | NULL | NULL |

Confirmado com o `sqlcmd` real depois do deploy.

**Como foi feito.** Marca de dialeto nova, `Tsql_lex_flg_plus_concat`, ligada
só por `tdswire.c`. A decisão é por **tipo dos operandos**, em tempo de
avaliação, e não no lexer como o `||` (`Tsql_lex_flg_pipes_concat`): concatena
quando os dois lados são texto; com um lado numérico o SQL Server converte o
outro e soma, que é o que o caminho antigo já fazia. As portas MySQL e
PostgreSQL não ligam a marca e ficaram idênticas — verificado na mesma
instância (`'a'+'b'` → `0` no MySQL, `||` intacto no PG).

**A armadilha que quase me enganou.** A primeira versão mexia só no avaliador.
Com ela, `'5'+'5'` já devolvia `55` — mas `'a'+'b'` devolvia `0`. A
concatenação estava certa; o que estragava era o **tipo declarado da coluna de
saída**: `sql_expr_type()` classificava qualquer `+` como numérico, e o
resultado textual era convertido de volta. `"ab"` virava `0` e **`"55"`
sobrevivia por coincidência**, porque converter `"55"` para número dá 55. Um
teste feito só com dígitos teria dado a correção por completa. Foi preciso
corrigir os dois lados.

Cobertura: 9 verificações novas em `test/mssqldialeto.c` — incluindo os casos
numéricos, para provar que a regra é por tipo e não por sintaxe.
`make mssqlcheck`: **116 testes em 12 famílias, 0 falhas**.

### 2. ~~Lote devolve só o primeiro result set~~ — **CORRIGIDO** (`0.5.6~audit8`)

`SELECT 1; SELECT 2` devolvia só o `1`; `INSERT ...; SELECT ...` devolvia só o
"1 row affected". A porta TDS executava o texto inteiro como **uma** instrução.
Agora, com o `sqlcmd` real:

```
SELECT 1; SELECT 2                      -> 1  |  2            (2 result sets)
SELECT id,nome FROM itens; SELECT COUNT(*) -> 2 linhas | 2     (2 result sets)
INSERT ...; SELECT ...; DELETE ...      -> 1 afetada | novo | 1 afetada
```

**Como foi feito.** A divisão reusa `Srv_lote_fim`/`Srv_lote_branco` de
`srvwire.c` — os **mesmos** que as portas MySQL e PostgreSQL já usavam, então
aspas, colchetes e comentários são tratados num lugar só. O enquadramento usa
o campo `in_batch` de `Tdsstate`, que **já existia declarado e nunca era
usado**: com ele ligado, o `DONE` sai como `DONE_MORE` e o pacote fecha com
`STATUS_NORMAL` em vez de `EOM`, de modo que todos os result sets viajam numa
mensagem só — que é como o SQL Server responde. Só a última instrução manda
`DONE_FINAL` + `EOM` e esvazia a rede.

Erro **para** o lote, como no MySQL: o que já rodou fica. Para isso a porta TDS
passou a incrementar `c->erros_enviados`, o que `My_send_err` e `Pg_send_err`
já faziam e ela não — o contador não valia nada aqui.

**Correção no próprio teste.** `tds_read_result()` lia **um** pacote TDS. Um
lote sai em vários (os do meio com `STATUS_NORMAL`, só o último com `EOM`),
então o segundo result set ficava no socket e a verificação seguinte lia a
sobra e se perdia. Agora lê até o `EOM`, e a struct conta `nresults` pelos
tokens `COLMETADATA`.

Cobertura: 11 verificações novas, incluindo `;` dentro de literal e de
comentário, `;;`, `;` no fim, escrita seguida de leitura e erro no meio do
lote. `make mssqlcheck`: **127 testes em 13 famílias, 0 falhas**.

### 3. ~~`CREATE DATABASE` não funciona pela porta MSSQL~~ — **CORRIGIDO** (`0.5.6~audit10`)

Respondia `Msg 50000 ... No database selected`: criar um banco exigia um banco
já selecionado. Com o `sqlcmd` real, sem banco nenhum na conexão:

```
CREATE DATABASE lojas                       -> ok
USE lojas; CREATE TABLE cli(...); INSERT     -> ok
SELECT id, nome + ' (cliente)' FROM cli      -> 1  Ana (cliente)
DROP DATABASE lojas; CREATE DATABASE lojas   -> ok
```

**Como foi feito.** O despachante do MySQL já rodava `CREATE`/`DROP DATABASE`
**antes** de `Srv_opendb()`, justamente por isso; a porta TDS ia direto ao
`Srv_opendb` e esbarrava. Em vez de duplicar o parser e a checagem de
privilégio em `tdswire.c`, `My_create_database`/`My_drop_database` ganharam um
ponto de entrada neutro (`Srv_db_ddl`, em `srvwire.h`) — o `Srv_erro_meta` de
dentro já sai pela vtable do protocolo que estiver atendendo.

**Dois buracos do meu próprio lote apareceram aqui**, e é o que faz esta
correção valer mais do que parece:

- **`USE` dentro de um lote fechava a resposta.** O caminho do `USE` mandava
  `DONE_FINAL` + `EOM` + flush ignorando o `in_batch`, então em
  `USE banco; SELECT ...` o result set do `SELECT` ficava órfão no socket e
  **deslocava a leitura da instrução seguinte**. O sintoma foi enganoso: o erro
  de uma verificação aparecia na verificação seguinte.
- **`SET` no começo engolia o lote inteiro.** `Tds_is_set_command()` era
  aplicado ao texto **inteiro** da mensagem no despachante, então
  `SET NOCOUNT ON; SELECT 1` respondia só um OK e descartava o resto **em
  silêncio**. Passou a ser avaliado por instrução, dentro de
  `Tds_exec_query()`.

Cobertura: 12 verificações novas. `make mssqlcheck`: **151 testes em 15
famílias, 0 falhas**.

> Nota de método: a primeira versão do teste conferia a criação por
> `SELECT name FROM sys.databases WHERE name = '...'` — e **passava pelo motivo
> errado**. `sys.databases` ignora o `WHERE` (item 5), então qualquer consulta
> a ela devolve linhas. A verificação foi refeita por `USE` + `DB_NAME()`, e a
> remoção por um `CREATE` que volta a ser aceito.

### 4. ~~`USE <banco inexistente>` falha em silêncio~~ — **CORRIGIDO** (`0.5.6~audit15`)

O `USE` copiava o nome para `c->db` e anunciava a troca. Banco inexistente não
dava erro algum e a conexão seguia como se tivesse trocado. `Srv_opendb()`
também não pegava depois: a conferência dele só roda quando o banco é
**herdado do default**, não quando o `USE` já preencheu `c->db`.

Agora, com o `sqlcmd` real:

```
USE nao_existe
Msg 911, Level 16, State 1, Server schipmyserver, Line 1
Database 'nao_existe' does not exist. Make sure that the name is entered correctly.
```

E a conexão **não** troca: `DB_NAME()` continua no banco anterior.

**Número, severidade e texto vêm da documentação da Microsoft**
([MSSQLSERVER_911](https://learn.microsoft.com/en-us/archive/msdn-technet-forums/81f41e84-e762-4c07-b8a8-24b76e1694ca)),
não de escolha minha. Em particular **não** é o `4060` do mapeamento neutro de
`Srv_e_unknown_db`: aquele é o erro de *login* ("Cannot open database
requested by the login"), de outro momento. O `Srv_errid` neutro não distingue
os dois contextos, então o número correto tem de sair do próprio handler do
`USE`.

Junto, o `USE` passou a exigir que o banco seja **visível para a conta** — a
mesma regra que o `USE` da porta MySQL já aplicava via `Srv_database_check()`,
e que aqui estava ausente. Texto e número são os documentados
([MSSQLSERVER_916](https://learn.microsoft.com/en-us/sql/relational-databases/errors-events/mssqlserver-916-database-engine-error)):
*"The server principal "%.\*ls" is not able to access the database "%.\*ls"
under the current security context."* A severidade 14 é a que este servidor já
usa para negar acesso (mapeamento de `Srv_e_db_access`).

Cobertura: 6 verificações, incluindo o número do erro, o texto e a prova de
que a conexão não trocou de banco. `make mssqlcheck`: **175 testes em 17
famílias, 0 falhas**.

### 5. ~~`sys.databases` não lista os bancos reais e ignora o `WHERE`~~ — **CORRIGIDO** (`0.5.6~audit11`)

`Tds_sys_databases()` emitia os quatro de sistema (`master`, `tempdb`, `model`,
`msdb`) **mais o banco atual da conexão**, e nada além — um banco criado e não
conectado não aparecia. Pior, o `WHERE` era **ignorado**: quem perguntava "o
banco x existe?" recebia sempre a lista inteira, ou seja, sempre "sim".

Com o `sqlcmd` real:

```
SELECT name FROM sys.databases                            -> master tempdb model msdb rh mysql vendas
SELECT name FROM sys.databases WHERE name = 'vendas'      -> vendas
SELECT name FROM sys.databases WHERE name = 'inexistente' -> (vazio)
SELECT name, database_id FROM sys.databases WHERE name='rh'-> rh  5  2026-01-01 00:00:00
DROP DATABASE rh; SELECT ... WHERE name = 'rh'            -> (vazio)
```

**Como foi feito.** A varredura passou a ser a **mesma** do `SHOW DATABASES`:
`My_show_databases` foi refatorado para um enumerador compartilhado,
`Srv_each_database` (em `srvwire.h`), que aplica o mesmo critério de
existência (o diretório `sets`) e a mesma regra de visibilidade
(`Myauth_visible`). Duas varreduras separadas só teriam como divergir sobre
quais bancos existem — e divergiam.

**Limites que ficam, declarados:**

- Só o predicado `name = '...'` é entendido (com `[name]` e com o literal
  `N'...'`). Um `WHERE` sobre outra coluna continua **não** sendo aplicado e a
  lista sai inteira, como antes — aqui não há um executor de SQL, a resposta é
  montada à mão.
- A **lista de colunas também não é honrada**: o handler emite 1 coluna
  (`name`) ou 3 (`name`, `database_id`, `create_date`), então
  `SELECT name, database_id` devolve 3 colunas. É o comportamento anterior,
  que eu não mexi.
- `create_date` continua sendo uma data inventada.

Cobertura: 7 verificações novas, incluindo banco que existe, banco que não
existe, banco **que não é o atual** (o caso que o código antigo não atendia),
o literal `N'...'` e a lista sem `WHERE`. `make mssqlcheck`: **158 testes em
15 famílias, 0 falhas**.

### 6. ~~`@@VERSION` volta com centenas de espaços~~ — **eu diagnostiquei errado**

**O servidor nunca mandou esses espaços.** `BIGVARCHAR` é de comprimento
variável: só os bytes reais viajam. O que existe é metadado impreciso — toda
coluna de texto é declarada com o máximo do tipo (`8000`), e o `sqlcmd`
dimensiona a exibição pela largura declarada. O "afogado em espaços" era o
cliente formatando, não o servidor enchendo.

Tentei declarar a largura real da coluna (`0.5.6~audit12`). O `@@VERSION` foi
de 7948 para 76 caracteres de linha — e **quebrou o cliente**:

```
SELECT curto + longo FROM t
runtime error: slice bounds out of range [:403] with capacity 255
```

O comprimento declarado é um **teto que o servidor se compromete a respeitar**,
e o de uma coluna **sintetizada** é um chute: `sql_cb_synth()` põe 255 em
`Type_char`, mas `curto + longo` gera 403 bytes. O `sqlcmd` aloca 255 e aborta.

**Revertido em `0.5.6~audit13`**, com o porquê no código para não ser tentado
de novo. Trocar cosmética por resposta inválida é mau negócio.

O conserto de verdade é o **motor declarar o tamanho certo da coluna de
expressão** — hoje `Type_char` sintetizado é sempre 255, independentemente dos
operandos. Feito isso, a largura declarada passa a ser confiável e esta linha
pode mudar. É item de motor, como os outros dois.

> Verificado que a coluna **real** nunca esteve em risco: `varchar(500)` com
> 400 bytes exibe os 400. O problema era só a coluna sintetizada.

### 7. ~~Funções ausentes de uso corrente~~ — **CORRIGIDAS** (`0.5.6~audit9`)

| função | antes | agora |
|---|---|---|
| `DATEDIFF(parte, d1, d2)` | só a forma de 2 args do MySQL | aceita a de 3 do T-SQL |
| `DATEADD(parte, n, data)` | não existia | aceita |
| `CONVERT(tipo, expr [, estilo])` | não existia | aceita |
| `OBJECT_ID('x')` | não existe | **continua faltando** — ver abaixo |

Com o `sqlcmd` real:

```
SELECT DATEDIFF(day, '2026-01-01', '2026-01-11')            -> 10
SELECT CONVERT(VARCHAR(10), DATEADD(month, 3, '2026-01-15')) -> 2026-04-15 00:00:00
SELECT CONVERT(VARCHAR, 7) + ' unidades'                     -> 7 unidades
SELECT DATEDIFF(year, '2020-06-01', GETDATE())               -> 6
```

**Como foi feito.** Marca de dialeto `Tsql_lex_flg_tsql`, ligada por
`tdswire.c`. No T-SQL a **parte de data vem primeiro**, ordem inversa das
formas do MySQL — e é justamente por ela que se distinguem as duas:
`sql_tsql_datepart()` reconhece `year/month/day/hour/...` e as abreviações
(`yy`, `mm`, `dd`, `hh`, `mi`, `ss`). Primeiro argumento que não é parte de
data cai na forma do MySQL, que continua valendo na mesma conexão. É a mesma
desambiguação que o próprio SQL Server faz.

Sem código novo de conversão: `DATEDIFF` do T-SQL vira `FN_TIMESTAMPDIFF`
(mesma ordem, mesmo sinal), `DATEADD` vira `FN_DATEADD` com os argumentos
trocados, e `CONVERT` vira `FN_CAST`. O **estilo** do `CONVERT` é aceito e
**ignorado** de propósito: ele escolhe formato de exibição de data, e aqui quem
decide o texto é o tipo da coluna — recusá-lo pararia o script inteiro por
causa de formatação.

Cobertura: 12 verificações novas. `make mssqlcheck`: **139 testes em 14
famílias, 0 falhas**.

**`OBJECT_ID` ficou de fora**, e de propósito: seu uso corrente é
`IF OBJECT_ID('x') IS NOT NULL DROP TABLE x`, e o `IF` não é suportado (item 8).
Implementá-la sozinha não destravaria o idioma que a torna útil.

### 7b. Achado novo: `CAST(x AS CHAR(n))` não trunca — **é de motor**

Perseguindo `CONVERT(VARCHAR(10), <data>)`, que devolveu a data inteira em vez
de truncar em 10, descobri que a causa não é o `CONVERT`:

| expressão | schipmyserver | MariaDB 11.8.6 real |
|---|---|---|
| `CAST(NOW() AS CHAR(10))` | `2026-09-23 08:58:20` | `2026-09-23` |
| `CAST('abcdefghijklm' AS CHAR(5))` | `abcdefghijklm` | `abcde` |

O comprimento declarado do `CAST` é **ignorado**. Atinge as **três portas**, e
enfraquece justamente o idioma mais comum do `CONVERT` em T-SQL
(`CONVERT(VARCHAR(10), data)` para tirar a hora). Não foi introduzido por esta
alteração — é anterior, e está fora da fila do MSSQL pelo mesmo motivo do
`IDENTITY`: é item de motor.

### 8. `MERGE`, `DECLARE @var`, `EXEC` / `sp_executesql`

Recusados, e o documento já os declara fora de escopo — o que é uma decisão
defensável para um motor relacional. Vale só um alerta sobre
**`sp_executesql`**: é por ele que o `SqlClient` do .NET manda consulta
parametrizada. Sem ele, aplicação .NET com parâmetros não roda. Se houver
intenção de atender .NET, esse é o item de maior alcance da lista.

## Defeito de motor, não do MSSQL: `IDENTITY` não reinicia no `DROP TABLE`

Apareceu aqui, mas **não é do TDS** — reproduz igual na porta MySQL:

```
CREATE TABLE tseq(id INT IDENTITY(1,1) ...); INSERT x2   -> ids 1, 2
DROP TABLE tseq
CREATE TABLE tseq(id INT IDENTITY(1,1) ...); INSERT      -> id 3
```

MariaDB 11.8.6 real, mesma sequência: **1**. O contador sobrevive ao `DROP` e
continua de onde parou. Atinge as três portas e qualquer script que derrube e
recrie tabela.

## O documento de auditoria existente está parcialmente vencido

`docs/AUDITORIA_DIALETO_MSSQL.md` é bem feito e honesto nas lacunas, mas o
roadmap lista como pendente coisa que **já funciona**:

| item | onde o doc diz | verificado hoje |
|---|---|---|
| `CHARINDEX` | §5.1 "Quick Wins" | **funciona** |
| `IIF` | §5.1 "Quick Wins" | **funciona** |
| `OFFSET n ROWS FETCH NEXT m` | §5.3 "suportar a sintaxe" | **funciona** |
| `IDENTITY(seed, incr)` | §5.1 "ajustar `Tds_sql_normalize` para interceptar" | **funciona** |

Vale uma revisão do documento contra a realidade antes de usá-lo para planejar.

## Ordem que eu recomendaria

1. ~~O `+` em texto~~ — **feito** em `0.5.6~audit7`.
2. ~~Lote com vários result sets~~ — **feito** em `0.5.6~audit8`.
3. ~~`CONVERT`, `DATEADD`, `DATEDIFF` de 3 argumentos~~ — **feito** em
   `0.5.6~audit9`. `OBJECT_ID` depende do `IF` para ser útil.
4. ~~`sys.databases` real e com `WHERE` que filtra~~ — **feito** em
   `0.5.6~audit11`; o `CREATE DATABASE` saiu em `0.5.6~audit10`.
5. ~~`USE` inexistente com erro~~ — **feito** em `0.5.6~audit15`. (O
   `@@VERSION` saiu da fila: era diagnóstico meu errado — ver item 6.)
6. `sp_executesql`, **se** atender .NET estiver no plano.

Três itens são de **motor**, não do MSSQL, e afetam as três portas: o
`IDENTITY` que não reinicia no `DROP TABLE`, o `CAST(x AS CHAR(n))` que não
trunca, e o tamanho declarado da coluna de expressão (sempre 255 em
`Type_char`). Merecem fila própria.

## Achado novo, **corrigido** (`0.5.6~audit14`): sequestro por substring

`Tds_meta_query()` casava o nome do metadado com `strstr()` em **qualquer
ponto** do SQL e respondia no lugar da consulta inteira. Duas consequências, e
a segunda é perda de dado.

**1. Escalar embutido devolvia a si mesmo.** `SELECT LEN(@@VERSION)` devolvia a
string da versão em vez do número.

**2. DADO que citasse um nome de catálogo virava consulta de catálogo.**
Reproduzido no binário anterior, extraído em `/var/tmp` sem tocar no
instalado:

```
INSERT INTO log VALUES(1,'consultou sys.tables hoje')
  ->  log  1003  1  U  USER_TABLE          <- resposta do handler de sys.tables
      (1 row affected)
SELECT COUNT(*) FROM log  ->  0            <- a linha NUNCA foi gravada
```

O cliente recebia **"1 row affected"** e a linha sumia em silêncio. É
exatamente o sequestro do `information_schema` que já mordeu na porta MySQL.

**Como foi corrigido.** Duas mudanças, e a ordem entre elas importa:

- A **busca** passou a pular literais (`Tds_fora_de_literal()`), em vez de
  `strstr()` cru — 27 pontos de reconhecimento no despachante.
- Os **escalares** (`@@VERSION`, `@@SERVERNAME`, `DB_NAME()`,
  `SERVERPROPERTY(...)`, `DATABASEPROPERTYEX(...)`) passaram a exigir ser o
  **item inteiro** do `SELECT` (`Tds_meta_escalar()`), com apelido opcional.
  Embutido numa expressão maior o despachante não responde e a consulta segue
  para o motor: erro honesto em vez de resposta errada com cara de certa.

> Erro meu no caminho, que vale registrar: a primeira tentativa **apagava o
> conteúdo dos literais** na normalização. Matava o sequestro, mas quebrou 8
> verificações — os handlers *leem* o literal (`SERVERPROPERTY('edition')`,
> `WHERE name = 'x'`). Quem precisa ignorar literal é a **busca**, não a
> normalização.

Cobertura: 11 verificações novas, incluindo `INSERT` cujo dado cita
`sys.tables` e `@@version`, e literal de catálogo no `WHERE`.
`make mssqlcheck`: **169 testes em 16 famílias, 0 falhas**.

**Fica aberto** o mesmo problema em outra forma: o reconhecimento de catálogo
ainda casa por nome de **coluna** (`index_name`, `collation_name`,
`default_is_null`). Uma consulta a uma tabela do usuário com uma coluna
chamada `index_name` continua sendo desviada para o handler de índices. Não
mexi nisso — pede um reconhecedor de `FROM`, não um ajuste de busca.
