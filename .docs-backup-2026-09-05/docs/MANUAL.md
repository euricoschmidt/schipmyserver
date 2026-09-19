# schipmyserverd — Manual técnico e de utilização

Servidor que fala o **protocolo cliente MySQL** sobre a SchipDB. Qualquer
cliente MySQL — `mysql`, DBeaver, Workbench, Grafana, Metabase, Zabbix,
conectores JDBC/Go/Python — abre uma conexão e enxerga um servidor MySQL.

Este documento registra **o que existe**, como usar, e o que foi medido. Onde
houver número, ele vem de um alvo de teste que pode ser reexecutado — os
comandos estão em cada seção. Onde houver limite, ele está escrito como limite,
não como detalhe.

> **Sobre licença.** Não há uma linha de código do MariaDB aqui. O protocolo é
> especificação pública, reimplementada do zero. Por isso não existe o conflito
> entre a licença Apache-2.0 da SchipDB e a GPLv2 do servidor MariaDB, que
> apareceria se isto fosse um *storage engine* plugado no `mysqld`.

---

## Índice

1. [Arquitetura](#1-arquitetura)
2. [Instalação e execução](#2-instalação-e-execução)
3. [Autenticação e privilégios](#3-autenticação-e-privilégios)
4. [Dialeto SQL](#4-dialeto-sql)
5. [NULL persistente](#5-null-persistente)
6. [Transações e travamento](#6-transações-e-travamento)
7. [Triggers](#7-triggers)
8. [Importar um dump MySQL](#8-importar-um-dump-mysql)
9. [Desempenho](#9-desempenho)
10. [Dialeto PostgreSQL](#10-dialeto-postgresql)
11. [Testes](#11-testes)
12. [Limitações conhecidas](#12-limitações-conhecidas)
13. [Referência rápida](#13-referência-rápida)

---

## 1. Arquitetura

Camadas, de fora para dentro. A separação não é decorativa: cada uma pode ser
lida e testada sem a de baixo.

| arquivo | papel |
|---|---|
| `src/myproto.h/.c` | Protocolo puro: enquadramento de pacote, handshake v10, autenticação, result sets em texto e binário, TLS. **Não conhece a SchipDB.** |
| `src/myauth.h/.c` | Contas, privilégios, roles, limites de recursos, TLS por conta. |
| `src/myintro.h/.c` | `SHOW`, variáveis de sessão, `SELECT @@var`. **Independente de banco.** |
| `src/mycli.h/.c` | Shell SQL local: abre a engine no processo e escreve JSON, sem rede ou protocolo MySQL. |
| `src/mymeta.h/.c` | Catálogo: `SHOW DATABASES/TABLES/COLUMNS/INDEX`, `DESCRIBE`, `information_schema`. |
| `src/mystmt.h/.c` | Prepared statements (`COM_STMT_*`), protocolo binário de linha. |
| `src/myddl.c`, `mydml.c`, `myimport.c` | Importador de dump MySQL (DDL → metadados SchipDB, DML → carga). |
| `src/schipmyserverd.c` | `main`, pre-fork, laço de comandos, transações e `FOR UPDATE`. |

O motor SQL propriamente dito vive na **libschip** (`lib/libschip/src/dbsql.c`
e `dbtrigger.c`). Este servidor é uma fachada de protocolo: quem executa é a
engine, e por isso os recursos descritos nas seções 4 a 7 valem também para
quem usa a libschip embarcada em C, sem servidor nenhum.

`CREATE DATABASE nome` e `CREATE SCHEMA nome` criam um catálogo SchipDB vazio;
`IF NOT EXISTS` é aceito. `CREATE` e `ALTER DATABASE` aceitam
`CHARACTER SET utf8mb4` e `COLLATE utf8mb4_general_ci`, persistidos no schema.
`SHOW CREATE DATABASE` e `SHOW DATABASES LIKE` também são suportados. `DROP
DATABASE` e `DROP SCHEMA` removem o catálogo inteiro, e aceitam `IF EXISTS`.
O banco passa a existir imediatamente em `SHOW DATABASES`, mas não é
selecionado automaticamente: use `USE nome`. Depois,
`CREATE TABLE` usa `Tdb_schema_addtable()`, que persiste a tabela e seus campos
com `Tdb_write_dataset()`.

Cada worker que abre um banco mantém um lock compartilhado em
`.schipmyserver.lock`. `DROP DATABASE` exige o lock exclusivo e falha com
`database 'nome' is in use` enquanto qualquer outra conexão ainda usa o banco;
assim nunca remove arquivos mapeados por outro processo.

### Modelo de processos

Pre-fork, **um worker por conexão**, nunca threads. O worker fica preso à
conexão enquanto o cliente a mantiver aberta — é o modelo de sessão do MySQL.

Consequência prática: `-w` é o teto de **clientes conectados**, não de
throughput. Pools de conexão (JDBC, DBeaver, Zabbix) seguram conexões ociosas
de propósito, então dimensione pelo pico de conexões. Cada worker custa poucos
MB de RSS depois do copy-on-write; superdimensionar é barato.

O padrão é **151 workers**, acompanhando o `max_connections` padrão do
MariaDB; o binário aceita de 1 a **1024**. No pacote `.deb`, `LimitNOFILE` é
65536 e `TasksMax` é 2048 para que o systemd não reduza silenciosamente esse
teto. Isto é paridade operacional de capacidade, não multiplexação: uma
sessão ociosa ainda ocupa um processo. A multiplexação real exigirá tornar o
banco, a transação e os statements — hoje estado local do processo — estados
independentes de cada sessão antes de um loop de I/O poder alterná-las.

---

## 2. Instalação e execução

```bash
cd ~/projetos/c/schipmyserver
make release          # compila
make install          # instala em /schip/bin/schipmyserverd
```

### Pacote Debian e serviço systemd

Em Debian/Ubuntu, o alvo abaixo gera um pacote autocontido em `build/`. Ele
inclui o daemon e as bibliotecas Schip privadas, portanto não depende de uma
instalação prévia em `/schip` na máquina de destino.

```bash
make deb DEB_VERSION=0.1.17
sudo apt install ./build/schipmyserver_0.1.17_amd64.deb
sudo systemctl status schipmyserverd
```

O serviço inicia como o usuário sem privilégios `schipmyserver`, escuta na
porta **3316** e no socket Unix
`/run/schipmyserver/schipmyserver.sock`, e grava os bancos em
`/var/lib/schipmyserver`. A configuração é `/etc/schipmyserverd.conf` (modo
`0600`): ajuste `SCHIPMY_PASSWORD`, `SCHIPMY_SOCKET`, workers, banco padrão e
raiz de dados ali; depois aplique com:

```bash
sudo systemctl restart schipmyserverd
mysql --protocol=tcp -h127.0.0.1 -P3316 -uroot -p mysql
mysql --protocol=socket --socket=/run/schipmyserver/schipmyserver.sock -uroot -p mysql
```

O valor instalado de `SCHIPMY_WORKERS` é 151. Ele é o número de sessões que o
daemon pode atender ao mesmo tempo no modelo atual; não o use como indicador
de consultas simultâneas. Para conferir uso real, compare
`Threads_connected` e `Max_used_connections` em `SHOW GLOBAL STATUS`.

Para desinstalar o binário mantendo os dados, use `sudo apt remove
schipmyserver`; a raiz de dados não é removida automaticamente.

### Shell SQL local, sem TCP

O pacote instala `/usr/bin/schipmycli` como link simbólico para o mesmo ELF de
`schipmyserverd`. O `main()` testa `basename(argv[0])`: pelo nome
`schipmyserverd` inicia o daemon; pelo nome `schipmycli` abre a DbSchip no
próprio processo. Também existe a forma explícita `schipmyserverd --cli`, útil
no depurador.

```bash
sudo -u schipmyserver schipmycli -d zabbix
SchipDB [zabbix]> SELECT COUNT(*) FROM events;
{"cols":["count"],"rows":[{"count":12345}],"count":1}
SchipDB [zabbix]> quit
```

O prompt só aparece quando entrada e saída são terminais. Em pipe ou arquivo,
a saída é JSONL — um documento JSON por statement:

```bash
echo 'SELECT * FROM hosts LIMIT 2;' |
  sudo -u schipmyserver schipmycli -d zabbix | jq .

sudo -u schipmyserver schipmycli -d zabbix -c \
  'SELECT COUNT(*) FROM history'

sudo -u schipmyserver schipmycli -d zabbix < consultas.sql
```

São aceitos SQL multilinha, vários statements por linha, `;` dentro de strings,
`USE banco`, `BEGIN`, `COMMIT`, `ROLLBACK`, `exit`, `quit`, `\q` e Ctrl+D. A
raiz vem de `-r`, de `SCHIP_DBROOT` ou de `SCHIP_DBROOT` em
`/etc/schipmyserverd.conf`, nessa ordem.

Esse modo não faz handshake nem autenticação MySQL: o controle de acesso é a
permissão Unix dos arquivos. No pacote, os dados pertencem ao usuário
`schipmyserver`, por isso os exemplos executam o CLI com esse usuário. Acesso
simultâneo com o daemon usa o mesmo lock compartilhado do banco.

```text
uso: schipmycli [-r raiz] [-d banco] [-c SQL] [banco]
```

### Opções

```
uso: schipmyserverd [-p porta] [-P porta] [-S socket] [-w workers] [-s senha]
                    [-v versao] [-d banco] [-1] [-C cert -K chave [-A ca]]

  -p porta    ativa MySQL nesta porta (ou SCHIPMY_PORT)
  -P porta    ativa PostgreSQL nesta porta (ou SCHIPMY_PG_PORT)
  -S arquivo  socket Unix local opcional (ou SCHIPMY_SOCKET)
  -w N        número de workers do pre-fork
  -s senha    senha exigida; vazia aceita conexão sem senha
  -v versao   string de versão anunciada
  -d banco    banco default (o cliente pode trocar com USE)
  -C arquivo  certificado PEM do servidor
  -K arquivo  chave privada PEM do servidor
  -A arquivo  CA PEM opcional para certificados de cliente
  -1          um único processo, sem fork (útil sob gdb)
```

`SCHIPMY_PORT` ativa MySQL e `SCHIPMY_PG_PORT` ativa PostgreSQL; se as duas
estiverem preenchidas, os dois protocolos sobem na mesma instância. `-p` e
`-P` têm precedência sobre o ambiente. A senha também pode vir de
`SCHIPMY_PASSWORD`, e o caminho do socket de `SCHIPMY_SOCKET`. A raiz dos
bancos vem de `SCHIP_DBROOT` (default `/schip`).

No pacote, `/etc/schipmyserverd.conf` habilita MySQL em `3316` e PostgreSQL
em `5416` por padrão.

### Subir e conectar

```bash
schipmyserverd -p 3306 -s segredo -d meubanco &
mysql --protocol=tcp -h127.0.0.1 -P3306 -uteste -psegredo meubanco
mysql --protocol=socket --socket=/tmp/schipmy.sock -uteste -psegredo meubanco
```

Clientes que exigem `caching_sha2_password` precisam de
`--default-auth=mysql_native_password`. O servidor devolve uma mensagem
dizendo isso, em vez de um erro de senha confuso.

---

## 3. Autenticação e privilégios

**Autenticação é recurso de banco, não remendo de compatibilidade.** As contas
são persistentes e o handshake consulta o mesmo catálogo que o SQL manipula.

### Onde ficam

Catálogo do banco, sob a raiz de dados — não é configuração do daemon:

| arquivo | conteúdo |
|---|---|
| `mysql/sets/global_priv.auth` | conta `usuario@host`, plugin, hash stage2, privilégios globais, bloqueio |
| `mysql/sets/table_priv.auth` | grants por banco e por tabela |
| `mysql/sets/columns_priv.auth` | grants por coluna |
| `mysql/sets/account_options.auth` | expiração de senha, limites de recursos |
| `mysql/sets/roles.auth` | roles |
| `mysql/sets/roles_mapping.auth` | associação role → conta e role → role |
| `mysql/sets/account_tls.auth` | exigências TLS da conta |
| `mysql/sets/account_tls_details.auth` | `SUBJECT`/`ISSUER`/`CIPHER` exigidos |

As views de compatibilidade `mysql.user` e `mysql.global_priv` expõem isso por
`SELECT`, e são **protegidas**: uma conta sem privilégio em `mysql` não as lê.

### Privilégios

| bit | privilégio |
|---|---|
| `SELECT` | leitura |
| `INSERT`, `UPDATE`, `DELETE` | escrita |
| `CREATE`, `DROP`, `ALTER`, `INDEX` | DDL |
| `TRIGGER` | criar/remover trigger |
| `GRANT OPTION` | delegar privilégios |
| `CREATE USER` | administrar contas |
| `SET USER` | executar trigger com `DEFINER` alheio |

`GRANT ALL` **não** inclui `GRANT OPTION` — igual ao MySQL, e verificado no
teste.

### Escopos

```sql
GRANT SELECT ON *.*            TO 'leitor'@'%';       -- global
GRANT SELECT ON meubanco.*     TO 'leitor'@'%';       -- banco
GRANT SELECT ON meubanco.hosts TO 'leitor'@'%';       -- tabela
GRANT SELECT (hostid, host)    ON meubanco.hosts TO 'leitor'@'%';  -- coluna
```

O grant por coluna é imposto de verdade: `SELECT` de coluna não concedida é
negado, `SELECT *` parcial é negado, e `WHERE` sobre coluna oculta também.
`INSERT`/`UPDATE` por coluna seguem a mesma regra.

O banco solicitado no login, por `USE` ou por `COM_INIT_DB` também exige ao
menos um privilégio visível naquele banco. Falta de grant devolve o erro 1044;
banco inexistente devolve 1049. Uma troca negada preserva o banco corrente.
Grants e revogações feitos por outro worker são sincronizados antes da próxima
autorização.

Seleção de host é exata ou por curinga (`'%'`, `'192.168.%'`).

### Plugins de autenticação

| plugin | uso |
|---|---|
| `mysql_native_password` | padrão; hash stage2 conferido no handshake |
| `unix_socket` | autentica pelo dono do socket (`SO_PEERCRED`); recusado por TCP |
| `ed25519` | compatível com MariaDB, com `PASSWORD()` ou digest direto |

```sql
CREATE USER 'app'@'localhost' IDENTIFIED VIA unix_socket;
CREATE USER 'ops'@'localhost' IDENTIFIED VIA unix_socket AS 'eurico';
CREATE USER 'seg'@'%' IDENTIFIED VIA ed25519 USING PASSWORD('senha');
```

`AuthSwitchRequest` é emitido quando o cliente propõe outro plugin.

### Roles

```sql
CREATE ROLE 'analista';
GRANT SELECT ON meubanco.* TO 'analista';
GRANT 'analista' TO 'joao'@'%';
SET DEFAULT ROLE 'analista' FOR 'joao'@'%';
```

Roles aninhadas funcionam, **com detecção de ciclo** (um `GRANT` que fecharia
o ciclo é recusado). Na sessão: `SET ROLE 'analista'`, `SET ROLE NONE`,
`SELECT CURRENT_ROLE`. Role não ativada não concede nada; role padrão já entra
ativa na conexão.

### Bloqueio, expiração e limites

```sql
ALTER USER 'joao'@'%' ACCOUNT LOCK;
ALTER USER 'joao'@'%' ACCOUNT UNLOCK;

ALTER USER 'joao'@'%' PASSWORD EXPIRE;             -- imediata
ALTER USER 'joao'@'%' PASSWORD EXPIRE INTERVAL 90 DAY;
ALTER USER 'joao'@'%' PASSWORD EXPIRE NEVER;

CREATE USER 'lote'@'%' IDENTIFIED BY 'x'
  WITH MAX_QUERIES_PER_HOUR 100
       MAX_UPDATES_PER_HOUR 10
       MAX_CONNECTIONS_PER_HOUR 5
       MAX_USER_CONNECTIONS 2
       MAX_STATEMENT_TIME 2;
FLUSH USER_RESOURCES;
```

Conta com senha expirada que negocia `CLIENT_CAN_HANDLE_EXPIRED_PASSWORDS`
entra numa **sessão restrita**: só consegue trocar a própria senha, e é
liberada em seguida sem reconectar. `MAX_STATEMENT_TIME` cancela a consulta de
forma cooperativa e **a sessão sobrevive** ao cancelamento.

Os contadores de recurso são **compartilhados entre os workers** (bloco `mmap`
com mutex), senão cada processo teria a sua contagem e o limite não valeria
nada.

### TLS

```bash
schipmyserverd -C server.crt -K server.key -A ca.crt
```

```sql
CREATE USER 'a'@'%' IDENTIFIED BY 'x' REQUIRE SSL;
CREATE USER 'b'@'%' IDENTIFIED BY 'x'
  REQUIRE SUBJECT '/CN=client' AND ISSUER '/CN=localhost';
CREATE USER 'c'@'%' IDENTIFIED BY 'x' REQUIRE CIPHER 'ECDHE-RSA-AES256-GCM-SHA384';
```

TLS 1.2 ou superior. `make tlscheck` prova as sete condições, incluindo que
`REQUIRE SSL` **recusa** conexão sem TLS e que `REQUIRE CIPHER` recusa outra
cifra.

### Bootstrap

Enquanto o catálogo de contas está **vazio**, o `-s senha` legado é aceito para
que exista um caminho de entrada. Assim que a primeira conta é criada, ele
deixa de valer.

**Verificação:** `make authcheck` — 243 verificações através da libmariadb
oficial, cobrindo negação de DML sem grant, revogação, delegação com escopo,
tabelas `mysql` protegidas, `DEFINER` alheio exigindo `SET USER`, execução do
corpo da trigger sob os grants do definer, e desfazimento atômico quando uma
trigger `AFTER` é negada.

---

## 4. Dialeto SQL

A cobertura é **medida contra um MariaDB de verdade**, não declarada:
`test/dialeto.c` roda 128 construções nos dois servidores e só conta falta
quando o MariaDB aceita. Quando os dois devolvem um escalar, os **valores** são
comparados — aceitar a sintaxe e responder errado é pior que recusar.

```bash
make dialetocheck     # 128 de 128 aceitos (100%), 0 divergências
```

> Isto é conclusão daquela matriz explícita, **não** a afirmação de que toda a
> gramática e semântica do MariaDB estão implementadas. O que está fora da
> matriz está na seção 12.

### 4.1 Funções escalares

**Texto:** `upper`, `lower`, `length`, `substring`, `concat`, `trim`,
`replace` — mais os apelidos do MySQL `ucase`, `lcase`, `char_length`,
`substr`.

**Numéricas:** `abs`, `mod`, `round`, `floor`, `ceil`/`ceiling`.

**Data:** `now`, `unix_timestamp`.

**Condicionais:** `coalesce`, `ifnull`, `if`, `CASE WHEN ... THEN ... ELSE ... END`.

```sql
SELECT upper(nome), length(nome), substring(nome,1,3) FROM hosts;
SELECT concat(host, ' (', name, ')') AS rotulo FROM hosts;
SELECT if(status=0,'ativo','parado') AS estado FROM hosts;
SELECT CASE WHEN status=0 THEN 'ativo'
            WHEN status=1 THEN 'parado'
            ELSE 'outro' END AS estado FROM hosts;
SELECT coalesce(proxyid, 0) FROM hosts;
```

### 4.2 Expressões

Há um avaliador com precedência real, em árvore:

```
OR  <  AND  <  NOT  <  comparação  <  + -  <  * / %  <  unário  <  primário
```

Vale em `SELECT`, `WHERE` e `ORDER BY`.

```sql
SELECT itemid*2+1, value/100 FROM history WHERE itemid=1;
SELECT 1, 'texto';                            -- literal solto
SELECT COUNT(*)*2 FROM items;                 -- agregado dentro de expressão
SELECT itemid x FROM items WHERE x IS NOT NULL;  -- alias sem AS
```

**Semântica seguida do MySQL:** `NULL` contamina aritmética e `concat`;
divisão por zero devolve `NULL`, não erro; comparação entre texto e número é
numérica; `AND`/`OR` curto-circuitam.

### 4.3 Filtros

```sql
WHERE nome LIKE 'a%'          -- % e _ em qualquer posição, escape \%
WHERE nome NOT LIKE '%teste%' -- comparação SEM diferenciar maiúscula
WHERE nome BETWEEN 'a' AND 'm'
WHERE tipo IN ('a','b')  /  NOT IN (2,3)
WHERE (a=1 OR a=2) AND b<>'x'
WHERE campo1 <> campo2
WHERE itemid+1 = 2            -- expressão
WHERE templateid IS NULL  /  IS NOT NULL
```

**`WHERE` com expressão não custa o índice.** O parser tradicional tenta
primeiro — é o único que o planejador lê. O que vira árvore ainda tem as
comparações da **cadeia `AND` de topo** copiadas para o planejador, então
`WHERE clock=X AND ns+0>=0` continua entrando pelo índice de `clock`. A
extração nunca desce por `OR`/`NOT`: uma condição que a consulta não exige
faria a varredura pular linhas válidas. Medido em 20.000 linhas:

| forma | tempo |
|---|---:|
| `WHERE clock = X` (simples, índice) | 42,0 µs |
| `WHERE clock = X AND ns+0 >= 0` (árvore, `clock` extraído) | 45,6 µs |
| `WHERE ns+0 = 12345` (nada a extrair, varredura) | 1.519,8 µs |

### 4.4 Junções

`INNER`, `LEFT`, `RIGHT`, `CROSS`, **self join**, `USING`, `ON` com `AND`, e
cadeias de até 5 tabelas.

```sql
SELECT h.host, i.name FROM hosts h JOIN items i ON h.hostid=i.hostid;
SELECT h.host, i.name FROM hosts h LEFT JOIN items i ON h.hostid=i.hostid;
SELECT a.nome, b.nome FROM tab a, tab b WHERE a.pai=b.id;      -- self join
SELECT a.nome, b.nome FROM a JOIN b USING (chave);
SELECT a.nome, b.nome FROM a JOIN b ON a.id=b.aid AND b.tipo>0;
SELECT a.n,b.n,c.n,d.n FROM a,b,c,d
 WHERE a.id=b.aid AND b.id=c.bid AND c.id=d.cid;               -- 4 tabelas
```

Detalhes que importam:

- **`ON` com `AND` não é `WHERE`.** Num `LEFT JOIN`, a condição do `ON` decide
  se **há par**; a do `WHERE` decide se **a linha sai**. O resto do `ON` é
  avaliado no nível daquela junção, não no filtro final.
- **`RIGHT JOIN` é invertido no parser** para `LEFT` — só como primeira
  junção; no meio de uma cadeia a inversão mudaria a ordem das anteriores, e
  isso é erro explícito.
- **Ordem de junção é escolhida** quando são duas tabelas: quem tem filtro
  indexado dirige. Antes disso, `FROM history h, items i WHERE h.itemid=i.itemid
  AND i.itemid=5` varria 20 mil linhas para casar uma — 150x mais lento que a
  mesma consulta escrita ao contrário. Com três ou mais tabelas a ordem escrita
  é respeitada: escolher entre N ordens exige estimativa de cardinalidade, que
  a engine não tem.
- **`self join`** dá à alias repetida um estado de leitura próprio, imagens de
  registro privadas e `Tvar[]` clonado e rebaseado; o mmap e o header seguem
  compartilhados. A alias interna varre por recid físico de propósito, para não
  perturbar o cursor de índice da externa.

### 4.5 Agregação e agrupamento

```sql
SELECT COUNT(*), COUNT(coluna), COUNT(DISTINCT coluna) FROM t;
SELECT SUM(v), AVG(v), MIN(v), MAX(v) FROM t;
SELECT hostid, COUNT(*) FROM items GROUP BY hostid HAVING COUNT(*)>1;
SELECT a, b, COUNT(*) FROM t GROUP BY a, b;      -- multi-coluna
SELECT GROUP_CONCAT(nome) FROM t;
```

**Agregado sobre conjunto vazio devolve exatamente uma linha**, com `COUNT`
igual a 0 e os demais `NULL` — "soma zero" e "não havia o que somar" não são a
mesma coisa. Antes, `SELECT COUNT(*) ... WHERE <nada casa>` devolvia result set
**vazio**, que todo cliente MySQL lê como zero linhas.

### 4.6 Subconsultas

```sql
WHERE aid IN     (SELECT aid FROM outra)
WHERE aid NOT IN (SELECT aid FROM outra WHERE x=2)
WHERE EXISTS     (SELECT 1 FROM b WHERE b.aid=a.aid)
SELECT (SELECT COUNT(*) FROM b) FROM a;                       -- escalar
SELECT (SELECT COUNT(*) FROM b WHERE b.aid=a.aid) FROM a a;   -- correlacionada
SELECT COUNT(*) FROM (SELECT aid FROM a) x;                   -- no FROM
```

### 4.7 Seleção, ordenação e conjuntos

```sql
SELECT DISTINCT a, b FROM t;
SELECT a AS x FROM t ORDER BY x;      -- por alias
SELECT a FROM t ORDER BY 1;           -- por posição
SELECT a FROM t ORDER BY a+1;         -- por expressão
SELECT a FROM t ORDER BY b, c DESC;   -- até 4 chaves, ASC/DESC por chave
SELECT a FROM t LIMIT 10 OFFSET 5;    -- e a forma LIMIT 5, 10
SELECT a FROM t UNION     SELECT a FROM u;
SELECT a FROM t UNION ALL SELECT a FROM u ORDER BY a;
```

`UNION` deduplica (teto de 8.192 linhas distintas; acima disso falha sugerindo
`UNION ALL`).

### 4.8 Escrita

```sql
INSERT INTO t (a,b) VALUES (1,'x'),(2,'y'),(3,'z');   -- multi-linha
INSERT INTO t (a,b) SELECT a,b FROM u;
INSERT INTO t (a,b) VALUES (1,'x') ON DUPLICATE KEY UPDATE b='x';
REPLACE INTO t (a,b) VALUES (1,'x');
UPDATE t SET a=1, b='x' WHERE id=1;
UPDATE t SET n = n + 1 WHERE id=1;                    -- sobre a própria coluna
UPDATE t SET x=1 WHERE id=1 LIMIT 1;
DELETE FROM t WHERE clock < 100 LIMIT 500;            -- fatiamento
DELETE FROM t WHERE id IN (SELECT id FROM u);
```

Dois pontos:

- **`INSERT` multi-linha lê as tuplas do lexer, uma por vez.** O custo de
  memória é constante, independente do tamanho do lote — guardar tudo no plano
  custaria proporcional ao lote.
- **`UPDATE` conta linhas ALTERADAS**, não casadas: `SET x='a' WHERE x='a'`
  responde 0 afetadas, como o MySQL. A imagem do registro é comparada antes e
  depois, e linha que não muda nem é regravada. Cliente que negocia
  `CLIENT_FOUND_ROWS` recebe as casadas.
- **`DELETE` exige `WHERE`** — proteção deliberada. Use `WHERE 1=1` ou
  `TRUNCATE` quando a intenção for esvaziar.

### 4.9 DDL

```sql
CREATE TABLE t (id BIGINT NOT NULL, v VARCHAR(64) NOT NULL, PRIMARY KEY(id));
ALTER TABLE t ADD COLUMN w INT NOT NULL DEFAULT 0;
CREATE INDEX t_1 ON t (v);
CREATE INDEX t_2 ON t (v, w);
TRUNCATE TABLE t;
DROP TABLE t;
```

DDL funciona **pelo fio**, não só pelo importador. A coluna nova fica visível
imediatamente para os outros workers — `make schemaworkerscheck` mantém dois
workers ocupados e confere a recarga de schema entre eles.
`CREATE INDEX` aceita chaves simples e compostas de até quatro colunas. A
operação é incremental: cria e preenche somente o novo arquivo `.idx`, sem
reconstruir a tabela e sem gerar backups `.bak.*.rebuild`. Se um índice
`UNIQUE` encontrar duplicidade, o arquivo parcial e a entrada de catálogo são
descartados. A reconstrução completa permanece apenas para alterações de
layout, como `ALTER TABLE ADD COLUMN`.
Índices compostos podem se sobrepor, inclusive quando uma coluna participa de
mais de uma chave, como `events_1(source,object,objectid,clock)` e
`events_2(source,object,clock)` do Zabbix. As definições ficam no catálogo
interno de índices e são restauradas ao reabrir o banco.
Também aceita a forma MariaDB de prefixo textual, como `key_(764)`. O tamanho
do prefixo é persistido no catálogo e aplicado à chave física; em índice
`UNIQUE`, somente o prefixo participa da verificação de duplicidade.

O nome SQL também é persistido e determina o arquivo físico. Portanto índices
compostos sobrepostos, como `events_1` e `events_2`, não colidem e reaparecem
com seus nomes originais em `SHOW INDEX`, inclusive depois de outro worker
recarregar o schema ou após reiniciar o daemon.

O catálogo interno passou de duas para três tabelas de sistema. Bancos criados
por versões anteriores a 0.1.6 devem ser recriados; não há migração automática
do formato antigo.

O import oficial usado como aceitação contém consultas de até 5,1 MiB. O
servidor aceita um `COM_QUERY` de até 16 MiB (limite de um pacote MySQL) sem
copiar o comando para a pilha. Literais `0x...` são gravados em `Type_blob` e
devolvidos com comprimento binário explícito, inclusive quando contêm byte
zero. `BLOB`, `TINYBLOB`, `MEDIUMBLOB` e `LONGBLOB` usam blocos internos de 64
bytes, evitando o tamanho negativo que existia quando o SQL os criava com
`size=1`.

Também são aceitos os escapes de string do MariaDB (`\'`, `\\`, `\n`, `\r`,
`\t`) em todo o executor, tuplas múltiplas e `DELETE FROM tabela` sem `WHERE`.
As 277 declarações `ALTER TABLE ... ADD CONSTRAINT ... FOREIGN KEY` do dump
são validadas como compatibilidade declarativa; a engine ainda não impõe
integridade referencial nem `ON DELETE CASCADE`. Tanto pelo importador quanto
pelos protocolos MySQL e PostgreSQL, cada FK garante um índice não único na
primeira coluna filha, sem ser promovida a `Pt`/`Lt`. Assim duas FKs para a
mesma tabela pai e FKs compostas permanecem compatíveis com o SQL do dump.

O `Dp` que a FK acrescenta é um palpite — vale para o lado N de um 1:N —, e
**um índice `UNIQUE` declarado tem prioridade sobre ele**. O `ALTER` é lido
antes da passagem que aplica os índices, então uma coluna FK que também
participa de um `UNIQUE` chegava lá já marcada com `Ix|Dp`; como o `dup` de uma
chave composta sai do flag do primeiro campo do grupo, um `UNIQUE (hostid,key_)`
cuja primeira coluna é FK virava chave duplicável: unicidade não imposta e mais
8 bytes de `recid` por entrada. Corrigido em `My_ddl_finish()` — o `UNIQUE`
limpa o `Dp`. Medido em `items` do Zabbix: a chave caiu de 272 para 264 bytes e
voltou a ser única.

---

## 5. NULL persistente

`NULL` é um valor de verdade, gravado em disco — não `0` nem `''` disfarçado.

### Como funciona

Tabela criada por SQL ou importada carrega a marca `Nullmap`. O registro passa
a ser `[bytes dos campos][um bit por campo]`. **Tabela antiga sem a marca
mantém o tamanho de registro de antes** e trata todo valor gravado como não
nulo — nada quebra.

### O que isso muda

- Três valores em `AND`/`OR`/`NOT`, comparações e `IN`.
- `NULL` de verdade no lado ausente de um `OUTER JOIN`.
- `NULL` ignorado nos agregados.
- `NULL` distinguido em `DISTINCT` e `GROUP BY`.
- Ordenação de `NULL` igual à do MariaDB.
- Os protocolos texto e binário já carregam o marcador nulo.

### Índices

**Entrada de índice nula é omitida.** Por consequência: comparação nunca casa
`NULL`, e `UNIQUE` aceita vários `NULL` — como no MySQL. Uma varredura completa
por `ORDER BY` evita esse índice, senão as entradas omitidas fariam linhas
sumirem.

`NULL` sobrevive a I/O de disco, transação e rollback, `OLD`/`NEW` de trigger,
clones de registro do self join, reconstrução de schema e reinício do servidor.
Os valores `DEFAULT` literais são persistidos atomicamente em `<tabela>.def`.

**Verificação:** `make dmlcheck` — 45 verificações, inclusive estas semânticas.

---

## 6. Transações e travamento

```sql
BEGIN;                    -- ou START TRANSACTION
INSERT INTO t ...;
UPDATE t SET ...;
COMMIT;                   -- ou ROLLBACK
SET autocommit=0;         -- abre transação implícita
```

### Desenho

Desfazer **em memória**, opt-in. O gancho nos três pontos de escrita testa
`db->trans` antes de qualquer outra coisa: **quem não abre transação não paga
nada**, e o caminho sem transação é byte a byte o que existia. Isso foi
requisito de projeto, não acaso — a vantagem de velocidade medida tinha de
sobreviver.

### Os três limites

Precisam estar claros antes de alguém confiar neles:

- **Isolamento por SERIALIZAÇÃO** (desde 2026-08-20). Enquanto uma transação
  está aberta, o `schipmyserverd` suspende as demais conexões que selecionaram
  aquele banco, inclusive as de **outros workers** — a posse é publicada numa
  palavra compartilhada com o PID do dono. Ninguém mais lê o não confirmado.
  É serialização por banco, não isolamento fino: uma transação longa segura
  todas as consultas daquele banco, e isso **não** substitui MVCC.
  Fora de transação a leitura segue sem lock nenhum, que é de onde vem a
  velocidade. E a API `libschip` usada **direto**, sem o servidor, não tem essa
  coordenação: quem embarca a engine serializa por conta própria.
- **Sem atomicidade a queda.** O desfazer vive em memória. Se o processo morrer
  com transação aberta, o que já foi gravado fica gravado. Queda de **conexão**
  é tratada: o worker desfaz ao encerrar a sessão.
- **Tabela com `Pt`, `Lt` ou blob é recusada dentro da transação**, com erro
  explícito e *antes* de qualquer escrita. Cascata de deleção, religamento de
  lista e conteúdo de blob não são reversíveis por imagem de registro; meio
  desfazer seria pior que recusar.

### `SELECT ... FOR UPDATE`

```sql
BEGIN;
SELECT nextid FROM ids WHERE table_name='items' FOR UPDATE;
UPDATE ids SET nextid = <valor+1> WHERE table_name='items';
COMMIT;
```

Trava a tabela alvo (e as ligadas por `Pt`/`Lt`) **até o `COMMIT`/`ROLLBACK`**,
não só pela duração do comando. Usa o mesmo mutex da escrita: process-shared e
**robusto** — se o processo dono morrer, o próximo recebe `EOWNERDEAD` e
recupera, em vez de a tabela ficar travada para sempre.

Fora de transação não faz nada, que é o que o MySQL faz em autocommit.

**Não há detecção de deadlock.** A ordenação por nome de tabela vale dentro de
uma chamada, não entre comandos de uma transação. Uma transação segura no
máximo 32 mapas.

**Verificação:** `make forupdcheck` — dois processos disputando a mesma linha.
Sem `FOR UPDATE`, 57 de 120 incrementos se perdem; com, 120 de 120.

---

## 7. Triggers

Recurso **genérico** da engine (`lib/libschip/src/dbtrigger.c`). Não há nome de
tabela de produto nenhum no executor.

```sql
CREATE TRIGGER t_ins AFTER INSERT ON hosts FOR EACH ROW
  INSERT INTO changelog (object,objectid,operation,clock)
  VALUES (1, NEW.hostid, 1, unix_timestamp());

CREATE TRIGGER t_upper BEFORE INSERT ON hosts FOR EACH ROW
  SET NEW.name_upper = upper(NEW.name);

CREATE TRIGGER IF NOT EXISTS ...
CREATE OR REPLACE TRIGGER ...
DROP TRIGGER IF EXISTS t_ins;
SHOW TRIGGERS;
SHOW CREATE TRIGGER t_ins;
```

- `BEFORE` e `AFTER`, em `INSERT`/`UPDATE`/`DELETE`.
- `NEW` e `OLD` legíveis; `BEFORE` pode **alterar** `NEW`.
- `DEFINER` persistido; executar com `DEFINER` alheio exige `SET USER`, e o
  corpo roda sob os grants do definer.
- **Atomicidade:** se a trigger falhar (inclusive por privilégio negado), o
  comando principal é desfeito.
- Metadados de `AUTO_INCREMENT` são persistidos **fora** de `s_field.index`,
  porque todo bit de índice restante já tem significado — uma tentativa de
  reuso colidiu com os bits de posição de chave composta.

**Verificação:** `make triggercheck` (29) e `make zbxtriggercheck` (16). O
`server.sql` do Zabbix importa **65/65 triggers**.

---

## 8. Importar um dump MySQL

```bash
gunzip -c docs/server.sql.gz > /tmp/server.sql
make import DUMP=/tmp/server.sql
```

Resultado com o schema do **Zabbix server 7.0** (24 MB descomprimidos):

| | |
|---|---|
| Tabelas | 207 (1.503 colunas, 314 índices, 277 FKs) |
| Linhas | 272 de 272, nenhuma recusada |
| Blobs | 187, verificados byte a byte (PNG de 5.006 bytes) |
| Triggers | 65 de 65 |

**Não aponte o import para `/tmp`.** Todo índice nasce com `root_bits = 16` —
~32 MB por índice **vazio**. Em disco real os arquivos são esparsos e o custo
some; num `tmpfs` ele é real (~16 GB para 521 índices).

### Backup do banco já importado

O dump MySQL serve para trazer o schema de fora. Para copiar um banco SchipDB
para outra máquina, ou guardá-lo, use o dump binário do `dbschip-admin` — ele
não passa por SQL nenhum:

```bash
# parar o servidor ou garantir que ninguém escreve durante o dump
SCHIP_DBROOT=/var/lib/schipmyserver dbschip-admin -d zabbix -o backup -f zabbix.sbk

# restaurar; o banco é criado se não existir
SCHIP_DBROOT=/var/lib/schipmyserver dbschip-admin -d zabbix -o restore -i zabbix.sbk
```

O arquivo é autodescrito (schema no cabeçalho, `recid` por registro, blob
incluso) e o destino pode ter schema diferente da origem — o casamento é pelo
nome da coluna. Formato e limites em
[libschip/manual/BACKUP.md](../../lib/libschip/manual/BACKUP.md).

> O restore **não tem transação**: uma queda no meio deixa a carga pela
> metade. Restaure para um `SCHIP_DBROOT` novo e troque o diretório depois.

---

## 9. Desempenho

### Metodologia

O mesmo binário cliente ataca os dois servidores pelo protocolo MySQL e por
socket Unix explícito. Assim, cliente, enquadramento, leitura do resultado e
transporte local são equivalentes. A medição é do servidor completo —
protocolo, parser e motor — e não apenas da biblioteca embarcada.

```bash
make benchcmp            # precisa do usuário 'bench' no MariaDB
```

Rodada de 08/08/2026 no `subspace` (8 núcleos, 62 GB, ocioso), MariaDB 11.8.6
com InnoDB e buffer pool de 128 MB, 20.000 linhas e **uma conexão**. SchipDB e
MariaDB sem fsync usam mediana de 11; MariaDB com fsync usa mediana de 5:

| carga | MariaDB c/ fsync | MariaDB s/ fsync | SchipDB | x s/ fsync |
|---|---:|---:|---:|---:|
| insert autocommit | 1.561 | 31.994 | **53.331** | **1,67x** |
| insert em transação | 35.298 | 34.929 | **53.832** | **1,54x** |
| select pontual | 21.928 | 21.454 | **48.195** | **2,25x** |
| select faixa (100) | 15.143 | 15.232 | **26.947** | **1,77x** |
| count(*) filtrado | 21.868 | 21.711 | **46.884** | **2,16x** |
| join, filtro na 1ª | 12.072 | 12.720 | **23.192** | **1,82x** |
| join, filtro na 2ª | 11.863 | 12.547 | **23.559** | **1,88x** |
| update por chave | 1.614 | 24.350 | **46.661** | **1,92x** |
| delete por chave | 1.530 | 24.661 | **46.291** | **1,88x** |
| rollback (200×20) | 32.926 | 32.131 | **51.485** | **1,60x** |

**A coluna que vale é a última.** O InnoDB no padrão faz fsync a cada commit e
a SchipDB não faz fsync nenhum; comparar contra a coluna com fsync e cantar
vitória de dezenas de vezes seria uma comparação de durabilidade diferente.
No mesmo nível de garantia a vantagem medida foi de **1,54x a 2,25x**, nas dez
cargas.

Dito isso, a coluna com fsync também informa: é o ajuste que quase todo mundo
roda em produção.

### Otimizações recentes e medição justa com SQLite

SQLite é embutido, portanto compará-lo ao daemon TCP não mede apenas motor.
`make benchemb` chama a SchipDB por `Tsql_exec_cb`, sem socket nem protocolo,
nas mesmas condições de `benchsq`. A rodada de 08/08/2026 usou 20.000 linhas,
mediana de 11 para SchipDB e de 9 para SQLite 3.46.1 em WAL com
`synchronous=OFF`:

| carga | SchipDB embutida | SQLite relaxado | SchipDB/SQLite |
|---|---:|---:|---:|
| insert autocommit | **227.930** | 42.872 | **5,32x** |
| insert em transação | **218.627** | 190.327 | **1,15x** |
| select pontual | **255.710** | 145.022 | **1,76x** |
| select faixa (100) | **58.621** | 53.545 | **1,09x** |
| count(*) filtrado | **165.087** | 142.453 | **1,16x** |
| join, filtro na 1ª | **43.670** | 39.150 | **1,12x** |
| join, filtro na 2ª | **45.558** | 42.057 | **1,08x** |
| update por chave | **190.008** | 77.931 | **2,44x** |
| delete por chave | **182.107** | 51.547 | **3,53x** |
| rollback (200×20) | 145.286 | **184.405** | 0,79x |

A SchipDB vence 9 das 10 cargas nessa comparação. O rollback ainda perde:
seu desfazer remove cada entrada dos índices individualmente; o `schiptree`
não oferece checkpoint de páginas ou copy-on-write. Atalhos locais de lock e
cache foram medidos e removidos por não produzirem ganho consistente.

As mudanças que levaram a essa rodada foram: cache conservador de planos de
`SELECT` com literal inteiro religável; cache de `INSERT` simples que valida a
forma novamente pelo lexer e religa todos os valores; comparações nativas no
índice; filtros já cobertos pelo índice não são avaliados de novo; `COUNT(*)`
direto; reuso seguro de sonda em `INNER JOIN` por chave única; e gerações
compartilhadas por `mmap` para triggers e AUTO_INCREMENT, eliminando `stat()`
por comando. O cache é invalidado por geração após CREATE/ALTER/DROP/TRUNCATE.
Novos índices usam diretório-raiz de 4.096 entradas (32 KiB por índice),
enquanto índices existentes preservam o formato gravado no próprio cabeçalho.

### Custo por linha

`make` do `benchrow` separa `custo = fixo + k × porlinha`:

| | custo fixo/consulta | custo por linha |
|---|---:|---:|
| SchipDB, antes | 86,8 µs | 1,315 µs |
| SchipDB, agora | **35,1 µs** | **0,191 µs** |
| MariaDB | 59,6 µs | 0,151 µs |

### Dois defeitos que estavam no servidor, não na engine

Ficam registrados porque nenhum teste de **correção** os pegaria — todos
verificavam resultado, nenhum media vazão:

- **Faltava `TCP_NODELAY`**, e cabeçalho e corpo saíam em `write()` separados.
  O Nagle segurava o segundo até o ACK atrasado do outro lado (~40 ms), e a
  conexão inteira ficava presa em **~22 consultas/s**. Correção: 44 ms → 0,05 ms
  por INSERT.
- **Um syscall por pacote**, e result set é um pacote **por linha**: 100 linhas
  custavam ~104 syscalls contra 1 ou 2 do MariaDB. Com buffer de saída de 16 KB
  descarregado de um **ponto único** (`My_pkt_read` esvazia antes de esperar o
  cliente, então nenhum caminho novo consegue esquecer), o custo por linha caiu
  6,9x.

---

## 10. Dialeto PostgreSQL

O mesmo daemon atende clientes **PostgreSQL** numa segunda porta, sobre os
mesmos dados e as mesmas contas:

```bash
SCHIPMY_PORT=3316 SCHIPMY_PG_PORT=5416 schipmyserverd -s segredo
```

Se só `SCHIPMY_PORT` estiver definida, sobe só MySQL. Se só
`SCHIPMY_PG_PORT` estiver definida, sobe só PostgreSQL. Com as duas, as duas
portas compartilham o mesmo laço de eventos, o mesmo pool de bancos e o mesmo
catálogo de contas. As opções `-p` e `-P` continuam existindo e vencem o
ambiente.

```bash
psql "host=127.0.0.1 port=5416 user=app dbname=zabbix sslmode=require" -c '\dt'
```

### Contas: nenhuma migração

O verificador SCRAM-SHA-256 **não** deriva do hash `mysql_native_password`,
mas a recíproca não era necessária: recebendo a senha em claro, o servidor
refaz o hash do MySQL e compara. Na prática:

| conta | entra por |
|---|---|
| criada depois deste recurso | **SCRAM-SHA-256** |
| criada antes (só tem o hash MySQL) | `password` em claro, **sobre TLS** |

Uma conta antiga passa a usar SCRAM assim que a senha for redefinida uma vez
(`ALTER USER ... IDENTIFIED BY`). Contas com `IDENTIFIED BY PASSWORD '<hash>'`
ou plugin `ed25519` nunca têm senha em claro e ficam no método `password`.

**A política da conta vale igual nas duas portas:** `ACCOUNT LOCK`, o padrão
de host (`app@10.0.0.%`), `REQUIRE SSL`, expiração de senha, limites de
recurso, timeout de instrução e papel padrão.

### TLS

`SSLRequest` é respondido com `S` quando o daemon recebeu certificado e chave
(`-C`/`-K`), e a conexão sobe para TLS **antes** da startup message — não há
upgrade no meio do handshake como no MySQL. Sem certificado, responde `N` e o
cliente decide se segue em claro ou aborta (`sslmode=require`).

### O que funciona

- Protocolo simples (`Query`) e **estendido**
  (`Parse`/`Bind`/`Describe`/`Execute`/`Sync`) — o caminho que pgjdbc, psycopg
  e Npgsql usam por padrão, inclusive com **parâmetros em formato binário**:
  `bool`, `int2`, `int4`, `int8`, `float4`, `float8` e os tipos de texto
  (`text`, `varchar`, `bytea`, `char`, `name`), que passam como vieram.
- Statements preparados, com ou sem nome (até 16 nomeados por conexão).
- Transações com estado no `ReadyForQuery`: `I` ocioso, `T` em transação,
  `E` abortada — e, em `E`, tudo é recusado com `25P02` até o `ROLLBACK`.
- Introspecção: `\dt`, `\d <tabela>`, `\l`, `version()`,
  `current_database()`, `current_schema()`, e o `DatabaseMetaData` do JDBC
  (`getTables`, `getColumns`) — que é o que o DBeaver usa.
- Aspas duplas como **identificador** (`SELECT "coluna" FROM t`), por conexão:
  na porta MySQL elas continuam sendo delimitador de string.
- `SELECT` sem `FROM`: `SELECT 1`, literais, `version()`,
  `current_database()`, `current_schema()`, `current_user`, `session_user`,
  `current_catalog`, `now()`, `current_timestamp`, `pg_backend_pid()` e
  `current_setting('x')` (nas duas formas, com e sem o segundo argumento),
  com alias (`AS`) e o prefixo `pg_catalog.` opcional. O parser da engine exige
  `FROM`, então isto é interceptado antes dela — importa porque `SELECT 1` é
  o `connectionTestQuery` padrão do HikariCP e o health check usual de pool e
  balanceador. Consulta vazia (o que `Connection.isValid()` manda) responde
  `EmptyQueryResponse` nos dois protocolos, simples e estendido.
- `INSERT`/`UPDATE`/`DELETE ... RETURNING`, no subconjunto `RETURNING *` e
  `RETURNING coluna[, coluna...]`, com result set real e `CommandComplete`
  correto no protocolo PostgreSQL.
- DDL com `SERIAL`/`BIGSERIAL`, `JSON`/`JSONB` e `tipo[]`. `JSONB` e arrays
  são armazenados como texto longo; servem para importar/ler/gravar, mas ainda
  não têm operadores nativos ou índices estruturais.

### O que ainda não funciona

Recusado com erro declarado, nunca respondido pela metade:

- `\d+`;
- `CancelRequest`;
- parâmetro binário de `numeric`, `date` e `timestamp`;
- operadores PostgreSQL nativos de `JSONB`/array (`->`, `->>`, `@>`, `unnest`,
  GIN/GiST etc.);
- advisory locks (`pg_advisory_lock` e família);
- CTE recursiva genérica. A consulta específica de dependências do `pg_dump`
  sobre `pg_depend` responde vazia porque esses objetos não existem na engine.

`SHOW x` e `current_setting('x')` saem da **mesma** tabela de parâmetros —
são a mesma pergunta, e duas listas divergiriam. Anunciados:
`server_version`, `server_version_num`, `client_encoding`, `server_encoding`,
`standard_conforming_strings`, `DateStyle`, `TimeZone`, `search_path`,
`transaction_isolation`, `integer_datetimes`, `is_superuser` e
`application_name`. Parâmetro fora da lista responde string vazia, nunca
erro: o cliente trata ausência melhor do que falha.

### Importar um `mysqldump`

Um dump gerado por `mysqldump` importa **sem erro**, incluindo o que só
aparece quando a ferramenta gera o arquivo:

```bash
mysqldump --routines meubanco > dump.sql
mysql --protocol=tcp -h host -P 3306 -u app -p -D destino < dump.sql
```

O que precisou existir para isso, e não é óbvio:

- **Comentários condicionais** (`/*!50003 … */`). O mysqldump embrulha quase
  tudo neles — `SET`, `DROP PROCEDURE` e o `CREATE PROCEDURE` inteiro. São
  desembrulhados e executados quando a versão se aplica, como no MySQL; antes
  a instrução chegava vazia e era recusada, e isso sozinho era **41 dos 47
  erros** de um dump real.
- **`LOCK TABLES` / `UNLOCK TABLES`**: aceitos e ignorados. A serialização que
  pedem não existe aqui — recusar faria o dump parar, e fingir que travou
  seria mentir sobre um isolamento que este servidor não oferece.
- **`ALTER TABLE … DISABLE|ENABLE KEYS`**: aceitos e ignorados; os índices são
  sempre mantidos em dia, não há o que desligar.
- **`DROP TABLE IF EXISTS`**: honra o `IF EXISTS`. Sem isso toda importação
  num banco novo começava com um erro por tabela.
- **`DEFAULT current_timestamp()`**: a forma é aceita e a coluna fica sem
  default. Recusar custava a **tabela inteira**; o dump traz valor explícito
  em todo `INSERT`, então o default não é usado na importação.
- **Instrução vazia** responde OK, como um `;` solto no MySQL.

Verificado por `make dumpcheck`, sobre saída **literal** de um `mysqldump`
guardada em `test/mysqldump.sql`.

### Importar um `pg_dump`

Um dump gerado por `pg_dump` importa pela porta PostgreSQL, com **schema,
dados, chaves e índices**:

```bash
pg_dump -d meubanco > dump.sql
psql "host=host port=5416 user=app dbname=destino sslmode=disable" -f dump.sql
```

O que precisou existir:

- **`COPY … FROM stdin`** — é assim que o pg_dump traz os dados; não há um
  `INSERT` no arquivo inteiro. O servidor responde `CopyInResponse` e consome
  os `CopyData` até o `CopyDone`. Um `CopyData` **não** é uma linha: é um
  pedaço do fluxo, e uma linha pode ficar partida entre dois — tratar cada
  bloco como linha inteira corrompe a fronteira em qualquer dump maior que o
  buffer do cliente.
- **Nome qualificado por schema** (`public.autor`) em `CREATE`, `ALTER`,
  `DROP`, `CREATE INDEX … ON` e `REFERENCES`. O qualificador é descartado:
  aqui há um schema por banco.
- **`ALTER TABLE ONLY`**, **`USING btree`**, **`OWNER TO`**,
  **`CREATE`/`ALTER SEQUENCE`** — aceitos; os três últimos sem efeito.
- **`LOCK TABLE ... IN ACCESS SHARE MODE`** — aceito sem efeito. É o lock de
  leitura que o `pg_dump` toma antes de extrair cada tabela; a SchipDB ainda
  não implementa a matriz de locks do PostgreSQL.
- **`nextval('seq')` como default vira `AUTO_INCREMENT`** na coluna. É como o
  pg_dump materializa um `SERIAL`; aceitar e ignorar deixaria a coluna sem
  gerador, e o primeiro `INSERT` sem `id` falharia muito depois da importação.
- **`ADD CONSTRAINT … PRIMARY KEY|UNIQUE`** — o pg_dump declara a tabela sem
  chaves e as acrescenta depois, uma por `ALTER`. Sem isso o dump entrava e a
  **integridade não**, em silêncio.
- **`ADD CONSTRAINT … FOREIGN KEY`** — cria o índice da coluna filha, pela
  mesma regra do importador MySQL. A referência é validada na declaração, mas
  não há enforcement nem cascata; várias FKs para a mesma tabela são aceitas.
- **Tipos por extenso**: `character varying(n)`, `timestamp without time
  zone`, `double precision`, `boolean` com `DEFAULT true`.
- **Tipos comuns de aplicação**: `JSONB` e arrays (`tipo[]`) são aceitos como
  texto longo para round-trip; os operadores especializados continuam fora.

Verificado por `make pgdumpcheck`, sobre saída **literal** de um `pg_dump`
guardada em `test/pgdump.sql`.

Funções `LANGUAGE sql` **entram e funcionam** — o corpo é uma consulta cujo
primeiro valor é o retorno, e isso mapeia direto na árvore que o interpretador
já usa; não há um segundo interpretador.

**O que não entra:** o corpo em **PL/pgSQL** (recusado no `CREATE`, ver
Rotinas). E **`OWNER TO`, `GRANT` e `COMMENT ON` são aceitos sem efeito** — a posse e as permissões do dump **não** são
aplicadas; quem controla acesso aqui é o `GRANT` deste servidor.

### Rotinas armazenadas

`CREATE PROCEDURE` com parâmetros `IN`, `CALL`, `DROP PROCEDURE` e
`SHOW PROCEDURE STATUS`, **nas duas portas** e sobre o mesmo catálogo:

```sql
CREATE PROCEDURE caros(IN piso DOUBLE)
  SELECT nome FROM itens WHERE valor > piso ORDER BY valor;

CALL caros(20);
```

O corpo pode ser um comando SQL ou um bloco `BEGIN … END` com variáveis
locais, `IF`/`ELSEIF`/`ELSE`, `WHILE`/`LOOP`/`REPEAT` com `LEAVE`/`ITERATE`,
`SELECT … INTO`, e **cursores** com `DECLARE CONTINUE HANDLER FOR NOT FOUND`:

```sql
CREATE PROCEDURE mediana(IN piso DOUBLE)
BEGIN
  DECLARE quantos BIGINT DEFAULT 0;
  SELECT COUNT(*) INTO quantos FROM itens WHERE valor > piso;
  IF quantos = 0 THEN SELECT 'nenhum' AS faixa FROM itens WHERE id = 1;
  ELSE SELECT 'varios' AS faixa FROM itens WHERE id = 1;
  END IF;
END
```

As definições vivem em `sets/table.routines`, dentro do banco, e sobrevivem a
reinício. O corpo é **validado no `CREATE`** — erro de sintaxe aparece para
quem escreve a rotina, não para quem a chama.

A substituição é por *token*, não por texto: o nome do parâmetro não é trocado
dentro de um literal, de um comentário nem no meio de um identificador maior. E
um argumento de texto volta como **dado**, nunca como SQL.

Um laço sem fim é **interrompido** com erro em vez de prender o worker — que
multiplexa outras conexões.

O cursor é **materializado** no `OPEN`, com teto de linhas declarado. Um
`FETCH` esgotado sem handler é erro, não silêncio — um laço que segue com o
valor da volta anterior produz resultado errado sem sinal.

Parâmetros `OUT`/`INOUT` funcionam com variáveis de sessão:

```sql
SET @n = 0;  CALL conta(@n);  SELECT @n;
```

`@x` é estado da **conexão** — `SET @x = <valor>` e `SET @a = @b` guardam, e
`SELECT @x` lê. O argumento de um `OUT`/`INOUT` tem de ser `@nome`: sem um
lugar nomeado para escrever, o valor não teria onde pousar.

Funções de usuário são chamáveis **dentro de uma expressão**:

```sql
CREATE FUNCTION faixa(v BIGINT) RETURNS VARCHAR(20)
BEGIN IF v > 2 THEN RETURN 'alto'; ELSE RETURN 'baixo'; END IF; END

SELECT nome, faixa(id) FROM itens WHERE faixa(id) = 'alto' ORDER BY nome;
```

A função é avaliada **por linha**, e vale na projeção, no `WHERE` e junto com
`ORDER BY`. Aridade errada é recusada no parse; uma falha dentro do corpo vira
erro da consulta, nunca `NULL` silencioso. Funções **embutidas** da engine
(`UPPER`, `NOW`…) não podem ser chamadas de dentro de um corpo de rotina — o
avaliador da linguagem é outro — e são recusadas com o nome.

Uma rotina pode devolver **vários result sets**:

```sql
CREATE PROCEDURE dois() BEGIN SELECT id FROM itens; SELECT nome FROM itens; END
```

No MySQL isso exige que o cliente tenha negociado `CLIENT_MULTI_RESULTS` — as
bibliotecas o fazem por conta própria; sem a capacidade, o segundo é recusado
em vez de deslocar a conexão. No PostgreSQL não há nada a negociar.

As rotinas aparecem em `SHOW PROCEDURE/FUNCTION STATUS`,
`information_schema.ROUTINES` e no `\df` do psql — as três saem do mesmo
catálogo.

**O corpo principal é SQL/PSM**, nas duas portas. Um cliente PostgreSQL cria e
chama rotinas normalmente escrevendo o corpo nessa sintaxe. Funções
`LANGUAGE sql` simples, como as que um `pg_dump` costuma emitir, também entram:
o corpo é uma consulta e o retorno é o primeiro valor. Corpo em **PL/pgSQL**
continua recusado no `CREATE`, para não aceitar algo que só falharia na chamada.

Ainda **não** existem, e recusam com erro declarado: handler para condição que
não seja `NOT FOUND`, e rótulo de laço (recusada já no `CREATE`, porque na chamada seria tarde). Desenho e
decisões em [`ROTINAS.md`](ROTINAS.md).

Para lógica disparada por **escrita** e não por chamada, os **triggers** são
completos (`CREATE TRIGGER`, `SHOW TRIGGERS`, `SHOW CREATE TRIGGER`).

### Transação com outra conexão no mesmo banco

Conexões atendidas pelo **mesmo worker** compartilham um handle do banco, e o
desfazer em memória vive nele. A transação agora tem dono explícito por
conexão: outra sessão pode manter o mesmo banco aberto sem fazer `COMMIT` ou
`ROLLBACK` no trabalho da dona. `make pgcheck` força `-w 1` para validar esse
caso contra a libpq oficial.

Vale igual nas duas portas — não é do dialeto PostgreSQL. Escrita normal
(autocommit) não é afetada: propaga imediatamente entre conexões e entre
protocolos. Enquanto a transação está aberta, outra conexão que selecione o
mesmo banco **espera** — em qualquer worker — até o `COMMIT`/`ROLLBACK`. Duas
transações simultâneas no mesmo banco não existem: a posse é tomada por
compare-and-swap, e quem perde a corrida recebe erro em vez de abrir uma
transação paralela.

`COMMIT`/`ROLLBACK` solto, **sem** recusa antes, continua sucesso — é o que os
dois dialetos fazem.

Enquanto uma transação está aberta, outra conexão **espera** em vez de ler as
linhas ainda não confirmadas. Verificado com dois clientes em workers
diferentes: o segundo bloqueia, acorda no `ROLLBACK` e lê o valor anterior.

### Diagnóstico

`SCHIPMY_PGTRACE=1` registra em stderr **toda** consulta que o cliente manda.
Cada driver introspecta de um jeito próprio, e essa é a forma direta de ver o
que o seu está pedindo.

### Testes

| alvo | contra |
|---|---|
| `make pgcheck` | libpq oficial |
| `make jdbccheck` | pgjdbc oficial, em configuração padrão |
| `make pgtlscheck` | TLS e `REQUIRE SSL`, com o psql |
| `make pgpolicycheck` | política de conta nas duas portas |
| `make scramcheck` | SCRAM contra o vetor da RFC 7677 |

O desenho e o porquê de cada decisão estão em
[`DIALETO_POSTGRES.md`](DIALETO_POSTGRES.md).

---

## 11. Testes

Todos comparam com algo **externo** em vez de conferir a si mesmos.

| alvo | prova | contagem |
|---|---|---|
| `check` | protocolo, pela libmariadb oficial | 20 |
| `sqlcheck` | regressão do SQL que já existia | 17 |
| `stmtcheck` | prepared statements, protocolo binário | 7 |
| `qcheck` | metadados e `information_schema` | 9 |
| `transcheck` | transações pela API C | 39 |
| `transwirecheck` | as mesmas transações pelo fio | 31 |
| `joinordcheck` | escolha de ordem de junção | 6 |
| `dmlcheck` | valores de DML e semântica de NULL | 45 |
| `joinncheck` | junções N-árias, **MariaDB como oráculo** | 19 |
| `forupdcheck` | `FOR UPDATE` com dois processos disputando | 2 |
| `dialetocheck` | 128 construções, **MariaDB como árbitro** | 128 |
| `triggercheck` | triggers genéricas | 29 |
| `zbxtriggercheck` | triggers do dump real | 16 |
| `authcheck` | contas, grants, roles, limites e acesso ao banco | 243 |
| `tlscheck` | TLS e `REQUIRE` | 7 |
| `statusworkerscheck` | contadores compartilhados entre workers | 13 |
| `schemaworkerscheck` | recarga de schema entre workers | 10 |
| `zbxcheck` | formas de SQL do Zabbix server 7 | 41 |
| `subspace_testmysql` | suíte exaustiva do dialeto MySQL na porta 3316 no banco `testmysql` (subspace) | 60 |
| `subspace_testpg` | suíte exaustiva do dialeto PostgreSQL na porta 5416 no banco `testpostgresql` (subspace) | 41 |
| `subspace_check` | bateria completa de dialetos no servidor `subspace` (porta 3316 + 5416) | 101 |

### Onde os bancos de teste são criados

Sob **`/schip/smytest/`**, definido por `SMYROOT` no Makefile. Fora da árvore
do projeto de propósito: banco criado dentro dela entra no `git add` e o commit
fica gigante.

```bash
make cleandb     # remove /schip/smytest inteiro
```

Cada alvo mantém a **sua** subraiz. Não é preciosismo: o catálogo de contas
vive em `<raiz>/mysql/sets/*.auth`, então uma raiz única faria os testes
herdarem usuários uns dos outros — e o `authcheck` deixaria contas ao lado dos
bancos de produção.

### Um princípio dos testes

Vários deles têm um **guarda contra o próprio sucesso vazio**. O `forupdcheck`
falha se, *sem* o lock, também não houver perda — porque aí não houve
concorrência e a aprovação foi sorte. O `joinncheck` recusa comparação de
conjuntos vazios. O `dialetocheck` marca "inválido nos dois" quando nem o
MariaDB aceita, para que erro de quem escreveu o teste não vire item de
trabalho inventado.

Isso não é rigor decorativo: a primeira versão do `forupdcheck` media
exatamente **nada** — usava `UPDATE nextid = nextid + 1`, que já é atômico por
conta própria — e foi o guarda que denunciou.

---

## 12. Limitações conhecidas

Reais, e importam para quem for usar.

**Nunca rodou contra um Zabbix server de verdade.** As medidas 41/41 e 128/128
cobrem as matrizes que *nós* escrevemos. Cobertura de forma de SQL é condição
necessária, não suficiente.

**Concorrência quase não é medida.** Existem `forupdcheck`,
`statusworkerscheck` e `schemaworkerscheck`, mas **todo o benchmark é de uma
conexão só**. Um servidor pre-fork com um worker por conexão tem comportamento
sob carga que ninguém mediu.

**Transações não isolam e não sobrevivem a queda do processo**, e recusam
tabela com `Pt`/`Lt`/blob. Sem detecção de deadlock. (Seção 6.)

**Fora da matriz de 128, e portanto não medido:** views, stored procedures,
`EXPLAIN`, `SHOW CREATE TABLE`, savepoints, `LOCK TABLES`, tipos de data/hora,
charsets e collations além de utf8mb4, `information_schema` completo. Não sei
se falta ou funciona — não está medido.

**`DECIMAL`/`NUMERIC` exato** usa `Type_val`/`Type_uval` com escala fixa,
inclusive no importador, mas está limitado a 18 dígitos de precisão. Embora o
formato de armazenamento da SchipDB tenha caminho de 16 bytes, o avaliador SQL
ainda trabalha com inteiros de 64 bits; aceitar mais e comparar errado seria
pior que recusar.

**Cada conexão prende um worker.** (Seção 1.)

**Menores:**

- Plugin PAM não implementado (o resto da autenticação avançada está).
- `Type_memo` trunca `text`/`longtext` no tamanho declarado.
- As 277 foreign keys do Zabbix não são impostas.
- `LIKE` passou a **não diferenciar maiúscula** (padrão do MySQL). Isso **muda**
  o comportamento anterior da engine para quem já usava a libschip embarcada.

---

## 13. Referência rápida

```bash
# construir e instalar
make release && make install

# subir
schipmyserverd -p 3306 -s segredo -d meubanco -w 8

# com TLS e socket Unix
schipmyserverd -p 3306 -S /tmp/schipmy.sock -C server.crt -K server.key -A ca.crt

# atendendo MySQL e PostgreSQL na mesma instancia
SCHIPMY_PORT=3316 SCHIPMY_PG_PORT=5416 schipmyserverd -s segredo

# ver o que um cliente PostgreSQL esta' pedindo
SCHIPMY_PGTRACE=1 SCHIPMY_PORT=3316 SCHIPMY_PG_PORT=5416 schipmyserverd -s segredo

# importar um dump MySQL
make import DUMP=/tmp/server.sql

# medir o dialeto contra o MariaDB
make dialetocheck

# conformidade PostgreSQL contra os clientes oficiais
make pgcheck jdbccheck pgtlscheck pgpolicycheck

# medir desempenho contra o MariaDB
make benchcmp

# apagar os bancos de teste
make cleandb
```

```sql
-- primeira conta (enquanto o catálogo está vazio, vale o -s legado)
CREATE USER 'admin'@'%' IDENTIFIED BY 'senha';
GRANT ALL ON *.* TO 'admin'@'%' WITH GRANT OPTION;

-- leitor restrito
CREATE USER 'leitor'@'%' IDENTIFIED BY 'x';
GRANT SELECT (hostid, host) ON meubanco.hosts TO 'leitor'@'%';

-- conferir
SHOW GRANTS FOR 'leitor'@'%';
SELECT user, host FROM mysql.user;
```
