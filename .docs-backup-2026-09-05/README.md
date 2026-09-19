# schipmyserverd

Servidor que fala o **protocolo cliente MySQL** sobre a SchipDB. Qualquer
cliente MySQL — `mysql`, DBeaver, Workbench, Grafana, Metabase, Zabbix,
conectores JDBC/Go/Python — abre uma conexão aqui e enxerga um servidor MySQL.

Com `-P <porta>`, o mesmo processo também atende clientes **PostgreSQL**
(`psql`, pgjdbc, psycopg, DBeaver) na porta indicada, sobre os mesmos dados e
as mesmas contas — ver [Dialeto PostgreSQL](#dialeto-postgresql).

O objetivo é **compatibilidade de primeiro contato**: reduzir a zero o custo de
alguém espiar dados da SchipDB com a ferramenta que já usa. A velocidade da
engine aparece de brinde, mas não é o motivo deste projeto existir.

Para processos locais, o mesmo binário também funciona como `schipmycli`: um
shell no estilo `sqlite3` que chama a engine diretamente e devolve JSON, sem
TCP, handshake ou protocolo MySQL. O pacote cria o symlink
`/usr/bin/schipmycli -> /usr/sbin/schipmyserverd`; o modo é escolhido por
`basename(argv[0])`.

```bash
schipmycli -d zabbix
echo 'SELECT COUNT(*) FROM events;' | schipmycli -d zabbix | jq .
schipmycli -d zabbix -c 'SELECT * FROM hosts LIMIT 2'
```

O shell aceita SQL multilinha, JSONL em pipes, transações, `USE`, `exit`,
`quit`, `\q` e Ctrl+D. `schipmyserverd --cli` seleciona o mesmo modo
explicitamente. Como não passa pela autenticação MySQL, o acesso é controlado
pelas permissões Unix da raiz de dados; no pacote, execute como o usuário
`schipmyserver` ou outro usuário autorizado.

O daemon também atende clientes MySQL locais por socket Unix, sem a pilha TCP:

```bash
mysql --protocol=socket --socket=/run/schipmyserver/schipmyserver.sock -uroot -p mysql
```

O pacote systemd cria esse socket automaticamente. Fora do pacote, use
`schipmyserverd -S /caminho/mysql.sock` ou defina `SCHIPMY_SOCKET`.

Não há uma linha de código do MariaDB aqui. O protocolo é uma especificação
pública, reimplementada do zero — então não existe o conflito entre a licença
Apache-2.0 da SchipDB e a GPLv2 do servidor MariaDB, que apareceria se isto
fosse um *storage engine* plugado no `mysqld`.

> **Manual completo:** [`docs/MANUAL.md`](docs/MANUAL.md) — referência técnica
> e de utilização, do arquivo de contas ao dialeto SQL, com exemplos,
> benchmarks e limitações. Este README é a visão geral e o registro de como
> cada coisa foi decidida; o manual é o que consultar para usar.

## Estado atual

**Marco 1 e 2 concluídos: handshake, autenticação e introspecção.**

Validado contra a **libmariadb oficial** (`test/mytest.c`) — 20 verificações,
0 falhas. O teste importa justamente por não usar o nosso código de protocolo:
quem fala do outro lado é o cliente do MariaDB.

| Área | Situação |
|---|---|
| Enquadramento de pacotes, sequence id | pronto |
| Handshake v10 + `mysql_native_password` | pronto |
| Contas `usuario@host`, `CREATE/ALTER/DROP USER` | pronto |
| `GRANT`/`REVOKE`/`SHOW GRANTS`, escopo global/banco/tabela | pronto |
| `mysql.global_priv` e visão `mysql.user` | pronto |
| `COM_QUERY`, `COM_PING`, `COM_INIT_DB`, `COM_QUIT`, `COM_STATISTICS` | pronto |
| Result set no protocolo texto, com e sem `CLIENT_DEPRECATE_EOF` | pronto |
| `SET`, `USE` | pronto |
| `SELECT @@var`, `VERSION()`, `USER()`, `DATABASE()`, `SELECT 1` | pronto |
| `SHOW [GLOBAL] VARIABLES/STATUS [LIKE]`, `COLLATION`, `ENGINES`, `WARNINGS` | pronto |
| `SHOW SLAVE/MASTER STATUS` (vazio, correto para não-réplica) | pronto |
| Pre-fork, supervisão e desligamento limpo por SIGTERM | pronto |
| Socket Unix local em paralelo ao TCP, com `SO_PEERCRED` | pronto |
| `SELECT` real sobre tabelas, com tipos de coluna corretos | pronto |
| `CREATE`/`ALTER`/`DROP DATABASE`, `SHOW CREATE DATABASE`, `SHOW DATABASES LIKE` | pronto (`utf8mb4`/`utf8mb4_general_ci`) |
| `SHOW DATABASES/TABLES/COLUMNS/INDEX`, `DESCRIBE` | pronto |
| `CREATE`/`DROP PROCEDURE`, `CALL`, `SHOW PROCEDURE STATUS` | pronto |
| `BEGIN…END`, `DECLARE`, `IF`/`ELSEIF`, `WHILE`/`LOOP`/`REPEAT`, `SELECT…INTO` | pronto |
| Cursores com `HANDLER FOR NOT FOUND` | pronto — materializados no `OPEN` |
| Variáveis de sessão `@x`, parâmetros `OUT`/`INOUT` | pronto |
| `CREATE FUNCTION` chamável em expressão (projeção, `WHERE`, `ORDER BY`) | pronto |
| Vários result sets numa rotina, `information_schema.ROUTINES` | pronto |
| Importar um `mysqldump` (com `--routines`) | pronto — `make dumpcheck` sobre dump real |
| Importar um `pg_dump` (schema, `COPY`, chaves, `SERIAL`) | pronto — `make pgdumpcheck`; corpo PL/pgSQL fora |
| `information_schema.SCHEMATA/TABLES/COLUMNS` | pronto |
| Prepared statements (`COM_STMT_*`), protocolo binário | pronto |
| Transações com desfazer em memória | pronto |
| TLS 1.2+ e política `REQUIRE SSL`/`X509` por conta | pronto |
| Escrita (INSERT/UPDATE/DELETE) | pronto |
| `INSERT`/`UPDATE`/`DELETE ... RETURNING` | pronto — `RETURNING *` e lista de colunas |
| PostgreSQL `JSONB` e tipos `tipo[]` em DDL | aceitos como texto longo; sem operadores nativos |
| Transações (`BEGIN`/`COMMIT`/`ROLLBACK`/`SET autocommit`) | pronto; isolamento por SERIALIZAÇÃO por banco, sem atomicidade a queda — ver Limites |
| Dialeto SQL | **128/128 na matriz medida** — ver Dialeto SQL |
| **Dialeto PostgreSQL** (`-P <porta>`) | pronto — SCRAM, protocolo estendido, `\dt`/`\d`, JDBC; ver Dialeto PostgreSQL |
| Rodar um Zabbix server de verdade | **não** — ver Cobertura do Zabbix |

## O desafio: importar o `docs/server.sql.gz`

É o schema do **Zabbix server 7.0** (24 MB descomprimidos). Perfil medido:

| | |
|---|---|
| Tabelas | 207 (registro mediano 272 B, maior 11 KB em `triggers`) |
| Índices | 314, dos quais 64 `UNIQUE` e 61 compostos (até 4 colunas) |
| Foreign keys | 277, todas via `ALTER TABLE ADD CONSTRAINT`, muitas `ON DELETE CASCADE` |
| INSERTs | 357 comandos, com lotes de até 5,1 MiB e literais hex de até 53 KB (imagens PNG) |
| Strings | 2.027.643, a maior com 22.939 bytes |
| Triggers | 65: 63 alimentam `changelog` (21 tabelas × 3), 2 mantêm `name_upper` |
| Tipos | `integer`, `bigint unsigned`, `varchar(N)`, `text`, `longtext`, `longblob`, `DOUBLE PRECISION` |

### Mudanças feitas na libschip (lexer de `dbsql.c`)

Todas aditivas, para **estender** a engine existente em vez de manter um
segundo lexer. `make lexcheck` cobre as duas direções: regressão do dialeto
padrão e varredura do dump real.

| Mudança | Por quê |
|---|---|
| Identificador entre crases | dialeto MySQL (`` `nome` ``); citado nunca vira keyword |
| `TK_HEX` para `0x...` | blob não cabe em `val[256]`; guarda o recorte na origem |
| `tokpos`/`toklen` no `Tsql_lex` | permite ler literais grandes sem cópia |
| String vai até a aspa final | **corrige bug real**: parar no limite de 256 deixava o lexer dentro da string e dessincronizava tudo depois — 3.388 strings do dump passam de 255 bytes |
| Escapes `\n`, `\'`, `\\` | ativos no executor MariaDB/MySQL; a API pública do lexer ainda permite escolher as flags |
| `$` em identificador | válido no MySQL; antes virava `TK_ERROR` no `DELIMITER $$` |
| Comentário `/* */` | inclusive os hints `/*!40101 ... */` de dump |
| Tokens de DDL | `CREATE`, `TABLE`, `INDEX`, `UNIQUE`, `ALTER`, `ADD`, `CONSTRAINT`, `FOREIGN`, `KEY`, `PRIMARY`, `REFERENCES`, `ON`, `CASCADE`, `DEFAULT`, `ENGINE` — acrescentados no **fim** do enum, para não deslocar valores existentes |
| `Tsql_lex_init` / `Tsql_lex_next` | expõe o lexer para quem lê SQL sem executar |

Resultado: **0 erros de lexer** nos 5.002.803 tokens do `server.sql`, e
nenhuma regressão no corpus de SQL que a engine já documentava.

### Estado do import: schema e dados, completo

```bash
gunzip -c docs/server.sql.gz > /tmp/server.sql
make import DUMP=/tmp/server.sql
```

O `server.sql` inteiro importa:

| | |
|---|---|
| Tabelas criadas | 207 (1.503 colunas, 314 índices, 277 FKs) |
| Carga SQL | arquivo completo, **nenhum comando recusado** |
| Blobs gravados | 187 |
| Verificação de blob | imagem 1 lida de volta: 5.006 bytes, assinatura PNG intacta — igual ao dump |
| Em disco | 266 MB (arquivos esparsos) |

`SHOW TABLES` devolve 207, `DESCRIBE host_inventory` 73 colunas e `DESCRIBE
users` 20 — batendo com o dump. `SELECT` por chave única e por coluna de FK
funcionam.

As **65 triggers** sao persistidas no banco e executadas pela engine; o dump
nao e' traduzido em regras especiais. `AUTO_INCREMENT` tambem e' metadado SQL
persistente, separado dos flags de indice. Índices compostos sobrepostos ficam
em um catálogo próprio e são reabertos como chaves físicas independentes.

Validação da versão 0.1.6: o dump completo foi enviado pelo cliente `mysql`
ao protocolo TCP, terminou em 28 s e criou as 207 tabelas. O `dbversion`
resultante é `7040000/7040011`. Depois de reiniciar o daemon sobre os mesmos
arquivos, `events_1` e `events_2` continuaram visíveis com 4 e 3 colunas. Para
essa carga também foram implementados `LONGBLOB` binário, literais `0x...`,
escapes `\'`, consultas de até 16 MiB e `DELETE FROM tabela` sem `WHERE`.

### Armadilhas de mapeamento que custaram tempo

Vale registrar, porque nenhuma dá erro de compilação e todas são silenciosas
ou fatais em tempo de execução:

- **`Tfile_fieldbyname()` nunca encontra uma coluna blob.** Ela itera com
  `Tvar_valid()`, que devolve `False` para `Type_varbin` incondicionalmente —
  aquela travessia é para campos de exibição. Eram 187 imagens do dump. A
  resolução aqui varre `p->F` direto.
- **O formato encadeado de blob foi removido.** `Type_blob` guardava o
  conteúdo numa subtabela de blocos, e o campo `size` significava coisas
  incompatíveis nos dois lados do cálculo. Hoje `BLOB` é `Type_varbin`, de
  comprimento variável: cabeçalho e prefixo no registro, excedente em
  `<tabela>.<campo>.var`, e `size` é só a largura declarada.
- **`Type_memo` ocupa `size` bytes dentro do registro.** Mapeamos `text` e
  `longtext` com 2048; texto maior que isso é truncado.
- **Corpo de trigger contém `INSERT`.** O importador de dados precisa pular o
  corpo durante a carga comum e entregar a declaracao completa ao executor de
  triggers. Misturar as duas passagens tentava gravar `new.hostid` como dado.

**Não aponte o import para `/tmp`.** Todo índice é criado com
`Tschiptree_format(slot, 0)`, e `0` significa `root_bits = 16` — o mais
largo, ~32 MB por índice **vazio**. Com 521 índices isso são ~16 GB antes da
primeira linha. **Isto vale em disco também**: `Tschiptree_extend_file` usa `fallocate`, que
reserva os blocos — os arquivos NÃO são esparsos (medido: 32 MB aparente = 32 MB
ocupados em ext4). Num `tmpfs` o custo é RAM. É o mesmo efeito registrado no caso
`bcprotege`, com os mesmos 33 MB de cauda por índice.

### `Type_double`: de declarado a implementado

```bash
make typecheck
```

`Type_double` existia na tabela de tipos mas **não tinha comportamento**: a
função de conversão era `NULL`, não havia membro `double *` na união `Ttype`,
e `Tvar_size` não o reconhecia no caminho de `inputsize` (era o aviso
`Tvar_flg_inputsize Type_double ... not found` no syslog). Além de não
funcionar, havia dois bugs ativos:

| Bug | Efeito |
|---|---|
| `sql_tval` lia o campo por `v->rec.fl` (`long double`, 16 bytes) num campo de 8 | leitura 8 bytes **além** do campo, valor decodificado era lixo; e a escala era fixa em 100, ignorando `dec` |
| `Tvar_fromchar` mandava o valor por `Tvar_write()`, que grava inteiro por largura | o inteiro escalado era escrito **por cima** dos bytes do double |
| `Tvar_toval` não tinha caso para double | os 8 bytes do double eram lidos como `uint64` — comparação, `WHERE` e chave de índice todos errados |

Agora o valor faz round-trip exato (`3.14159`, `2718.28`, `-42.75`),
`WHERE` e `ORDER BY` acertam inclusive com negativos.

Índice sobre coluna `double` passou a funcionar com a codificação de chave
descrita abaixo; a recusa que existia no importador foi removida.

### Chave de índice com ordem preservada — **muda o formato em disco**

> **Bancos existentes precisam ser reindexados.** A codificação da chave
> mudou; um índice gravado com a codificação antiga não é lido corretamente
> pela nova. Vale para `argus`, `ereisma`, `bcprotege` e qualquer outro.

O índice compara chaves byte a byte, então os bytes precisam ser monotônicos.
Big-endian resolve inteiro **sem** sinal; com sinal e em ponto flutuante não,
porque o bit mais alto inverte o sentido. Resultado: qualquer coluna com sinal
ou `double` ordenava errado no índice — negativos acima de todo positivo.

`Tkey_encode()` ([dbflat.c](../lib/libschip/src/dbflat.c)) faz três passos:

| Passo | Efeito |
|---|---|
| bytes → big-endian (se a origem é LSB-first) | ordena inteiro sem sinal |
| inteiro com sinal: inverte o bit de sinal | move a faixa negativa para **baixo** da positiva |
| IEEE-754: negativo inverte todos os bits, positivo liga o bit alto | ordena double, inclusive negativos |

`k->data` e `k->old` deixaram de apontar para dentro do registro e passaram a
ser buffers próprios com a chave já codificada; o índice é aberto **sem**
`Tschiptree_flg_lsb`, porque a inversão de bytes passou para cá. O callback
que devolve a chave de um recid também codifica — senão a validação
compararia codificado contra cru.

Ganho medido (coluna `integer` indexada com valores −100, −5, 2, 10):

| Consulta | Antes | Depois |
|---|---|---|
| `ORDER BY n` | 2, 10, −100, −5 | **−100, −5, 2, 10** |
| `n = -5` | 0 linhas | **menos5** |
| `n >= -5` | 1 linha | **4 linhas** |

### Cursor de varredura por índice (dois bugs pré-existentes, corrigidos)

A codificação acima deixou visíveis dois defeitos que não eram dela —
confirmei revertendo `Tkey_encode` e reproduzindo iguais.

**Posicionamento do cursor** (`Tschiptree_start`, libschiptree). Depois de uma
busca, `pniv[cnt]` vale `p+1` subindo e `p` descendo. O ajuste só era feito
quando a chave **era encontrada**; quando não era, o cursor ficava uma posição
adiante e a varredura pulava o primeiro registro que casa — `n > -6` perdia o
−5. A informação de que lado a folha caiu se perdia no `memcpy(l, v, k->size)`
do fim de `Tschiptree_action()`. Passei a guardá-la em `k->lastcmp` e a usá-la
no posicionamento: inclui o slot quando a folha é maior que a chave (subindo)
ou menor (descendo).

**Condição de parada do `<`** (`sql_scan_done`, libschip). A varredura para
`<` é descendente a partir do limite, então todo registro dali em diante já é
`<= limite` — não existe parada útil. Parar em `cmp >= 0` quebrava quando o
valor do limite **existia** no índice: o primeiro registro devolvido era o
próprio limite, a condição disparava na primeira iteração e a consulta voltava
vazia (`id < 3` com `id=3` presente não devolvia nada). Agora o filtro do
`WHERE` resolve.

Resultado numa coluna `integer` indexada com −100, −5, 2, 10:

| Consulta | Antes | Depois |
|---|---|---|
| `ORDER BY n` | 2, 10, −100, −5 | **−100, −5, 2, 10** |
| `n < 0` | 0 linhas | **menos100, menos5** |
| `n > -6` | perdia o −5 | **3 linhas** |
| `id < 3` (limite existente) | 0 linhas | **2 linhas** |

### Chave composta (vários campos numa chave só)

Declarada no dataset por um **id de grupo** nos bits livres de `f.index`:
campos `Ix` que compartilham o grupo 1..7 formam uma chave concatenada.

```c
{{0,f_null,Ix|Icg(1), Type_ulong,1,0, "hostid", "Host"  }},
{{0,f_null,Ix|Icg(1), Type_int,  1,0, "clock",  "Clock" }},
```

`Tkey` ganhou vetores paralelos (`off`/`flen`/`flsb`/`fsign`) porque cada
campo é codificado com o **seu** `lsb` e `sign` — um flag único por chave não
serviria numa chave que mistura `bigint` com `integer` com sinal. O arquivo do
índice leva os nomes de todos os campos (`hist_hostid_clock.idx`), senão um
índice em `A` e um composto em `(A,B)` cairiam no mesmo arquivo.

Verificado: um `UNIQUE (hostid, clock)` aceita `(10,100)`, `(10,200)` e
`(20,100)` e **recusa** o segundo `(10,100)` — é o par que é verificado, não
cada coluna.

No caminho SQL do servidor, os índices compostos do Zabbix, inclusive os
sobrepostos `events_1` e `events_2`, viram chaves físicas independentes.

**Índice próprio além do composto (`Ixs`).** Uma coluna que participa de um
composto pode manter o índice de coluna única: `Ixs` cria uma segunda chave
para ela. No Zabbix são 30 colunas — antes esses índices eram perdidos.

O índice criado por `Ixs` **sempre aceita duplicatas**. `Dp` é flag do campo,
e aqui o campo participa de duas chaves com exigências diferentes: o composto
pode ser único e o de coluna única não. Se o de coluna única fosse único, o
composto seria redundante. Por isso a decisão passou a viver em `k->dup`, na
chave, e não no flag do campo — inclusive na hora de abrir o índice, onde
`Tschiptree_flg_duplicate` era derivado do campo.

**Ordem das colunas na chave (`Icp`).** A ordem é a **declarada no
`CREATE INDEX`**, não a dos campos no registro. Decisivo para busca por
prefixo: quem lidera a chave define quais consultas o índice atende. São 2
bits, ou seja posições 0..3 — cobre composto de até 4 colunas, o máximo do
Zabbix; campos além disso entram na ordem do dataset.

Verificado: `CREATE UNIQUE INDEX ON hist (clock, hostid)` numa tabela onde
`hostid` vem **antes** de `clock` no registro gera `hist_clock_hostid.idx`,
`clock = 100` usa o prefixo e `hostid = 10` cai em varredura — correto, já que
`hostid` é a segunda coluna.

Os campos chegam a `Tdb_structure()` na ordem do registro, então a inserção na
chave é ordenada por `Icp`. Precisa ser idempotente: `Tdb_structure()` roda
quatro vezes (rec/def/old/tmp) e a chave é reiniciada com `nvc = 0` no
primeiro campo do grupo, senão acumularia a cada passagem.

**Compostos sobrepostos são independentes.** Uma terceira tabela de sistema,
`index`, persiste nome, tabela, ordem das colunas, prefixos e unicidade. Cada
definição vira um `Tkey` e um arquivo físico próprio. Assim uma coluna pode
participar de quantos índices forem necessários; `events_1(source, object,
objectid, clock)` e `events_2(source, object, clock)` coexistem, são mantidos
por INSERT/UPDATE/DELETE e são reabertos sem depender do dataset compilado.

**`CREATE INDEX` é incremental.** A tabela permanece no lugar: o núcleo trava
o mapa durante a leitura consistente, cria e preenche somente o novo `.idx`,
publica a definição no catálogo e anexa a nova `Tkey` ao descritor aberto.
Falha de unicidade remove o arquivo parcial e não deixa registro no catálogo.
O caminho de reconstrução completa — e seus backups `.bak.*.rebuild` — fica
reservado a DDL que altera o formato do registro, como `ALTER TABLE ADD COLUMN`.

**Busca por prefixo funciona.** Amarrar o primeiro campo de uma chave composta
usa o índice: `Tkey_start()` posiciona no prefixo — primeiro campo no valor
buscado, resto da chave no extremo da direção (zeros subindo, `0xff`
descendo) — e a condição de parada compara justamente esse campo, então a
varredura cobre exatamente o bloco de chaves com aquele prefixo. Como a
codificação preserva ordem, a borda do bloco é exata.

Verificado num `UNIQUE (hostid, clock)`: `hostid = 10` devolve as três linhas
em ordem de `clock`, com o `-1` antes do `100` — a transformação de sinal
atuando dentro da chave composta. `hostid = 99` devolve zero.

Amarrar o **segundo** campo (`clock = 100`) continua caindo em varredura, que
é o correto: o índice não ajuda nesse caso.

### Tipos sem caso em `Tvar_size` (mesma classe do double)

O aviso `Tvar_flg_inputsize Type_double ... not found` não era só do double:
**sete** tipos não tinham caso no `switch` do caminho `inputsize`, e cada
chamada logava uma linha. Com um dump cheio de blobs isso é uma linha de log
por registro.

`Type_num`, `Type_comp` — passaram a usar `f.size`, como `Type_unum`, de que
são gêmeos na tabela (mesmo `size`/`inputsize` e o mesmo `Tvar_unumeric`).
`Type_times` — passou a usar o `Types[].inputsize` que já declarava (19).
(Os tipos de grade e o blob encadeado citados aqui foram removidos depois.) Não há
comportamento novo: é respeitar a declaração que já existia em vez de cair
no erro.

### `ORDER BY` numérico (bug pré-existente, corrigido)

`ORDER BY` sem índice ordenava **sempre por texto** (`Tvar_tochar` +
`strcmp`), o que dá ordem lexicográfica em qualquer coluna numérica:
`-5, 10, 2, 3`. Afetava todo tipo numérico, não só double. Agora, quando o
campo é numérico, a comparação é pelo valor.

### Mudanças na libschip para o import

| Mudança | Por quê |
|---|---|
| `Tdb_max_tables` 128 → 512 | o Zabbix tem 207 tabelas; custa 204 KB por banco aberto (era 51 KB), pago por worker no pre-fork |

### Mapeamento de tipos

`bytes = size * mat * Types[type].size`, então:

| MySQL | SchipDB |
|---|---|
| `integer` | `Type_int` (4 B) |
| `bigint unsigned` | `Type_ulong` (8 B) |
| `char(N)` | `Type_char`, `size = N` (largura fixa) |
| `varchar(N)` | `Type_varchar`, comprimento variável |
| `text` / `longtext` | `Type_varchar`, comprimento variável |
| `longblob` | `Type_varbin`, comprimento variável |
| `json` | `Type_varjson` (validado e canonicalizado) |
| `DOUBLE PRECISION` | `Type_double` (8 B) |
| `PRIMARY KEY` / `CREATE UNIQUE INDEX` | `Ix` |
| `CREATE INDEX` | `Ix\|Dp` |

## `SELECT` de verdade pelo protocolo

```bash
make qcheck DUMP=/tmp/server.sql
```

Importa o dump, sobe o servidor sobre o banco criado e consulta pelo **cliente
MariaDB oficial**. Contra os dados reais do Zabbix:

```
SELECT COUNT(*) FROM images                    → count:varchar        187
SELECT imageid, imagetype, name FROM images    → bigint int varchar   1 | 1 | Cloud_(128)
SELECT itemid, hostid, name FROM items         → 10061 | 10047 | Number of processed...
SELECT * FROM usrgrp                           → 9 colunas tipadas
SELECT naoexiste FROM images                   → erro
```

Duas peças tornaram isso possível:

**`Tsql_exec_cb()` — entrega por callback em vez de JSON.** `Tsql_result`
acumulava o resultado inteiro como JSON num buffer; o servidor teria de montar
JSON e reparsear para emitir pacotes. Agora a engine chama um callback por
linha, entregando o valor já formatado **e o `Tvar` de origem** — é dele que
sai o tipo de coluna correto, que por JSON só daria para adivinhar pelo
formato do texto. Também tira o teto de RAM por result set. `Tsql_exec()` virou
um wrapper com callback nulo: nenhum chamador existente muda, e o caminho JSON
segue idêntico (verificado por `make sqlcheck`).

**`Tdb_open` sem dataset.** Fora de `Tdb_flg_new`, a biblioteca monta as
tabelas a partir do catálogo em `<raiz>/<banco>/sets/`, ignorando o array
passado. É o que permite servir um banco arbitrário sem recompilar nada — e é
também o motivo de os índices terem de viver nos flags do campo, que são
persistidos ali.

O servidor abre o banco na primeira consulta que precisa dele, não no arranque:
com pre-fork o custo é pago uma vez por worker. `-d <banco>` define o default;
o cliente troca com `USE`.

## JOIN — três caminhos, do mais rápido ao mais caro

```bash
make joinbench JBPAIS=1000 JBFILH=20
```

Sintaxe aceita: alias de tabela (`FROM items i`), `JOIN ... ON`, `INNER JOIN`,
`LEFT JOIN` e join por vírgula (`FROM a, b WHERE a.x = b.y`).

O executor escolhe o acesso à tabela **interna** em três níveis — é aqui que a
performance é decidida:

| | Custo por par | Quando |
|---|---|---|
| **`Pt`/`Lt`** — percorre a lista encadeada no `.lkn` | **O(1)**, zero sondagem de índice | a interna tem um `Pt` apontando para a externa e o `ON` é esse campo |
| **Índice** na coluna do `ON` | O(log n) para posicionar, depois sequencial | há índice na coluna |
| **Varredura** | O(n·m) | sem índice |

A externa continua usando o plano normal, então o `WHERE` dela ainda aproveita
índice.

### Quanto o Pt/Lt vale, medido

O benchmark cria a **mesma** relação das duas formas — `Pt`/`Lt` e coluna
indexada — com os mesmos dados, e roda o mesmo JOIN nas duas. Com 1000 pais ×
20 filhos (20.000 pares):

```
COUNT sobre JOIN por Pt/Lt        0.98 ms
COUNT sobre JOIN por indice       2.40 ms     -> Pt/Lt 2.44x mais rápido
resultado completo por Pt/Lt     10.12 ms  (20000 linhas)
resultado completo por indice    11.61 ms  (20000 linhas)  -> 1.15x
```

A leitura importante são as **duas** linhas. O `COUNT` isola o caminho de
acesso: aí o Pt/Lt é 2,4x mais rápido. Com o resultado completo a diferença cai
para 1,15x porque **a formatação da saída passa a dominar** — 20.000 linhas de
JSON custam mais que a junção. Otimizar o join além disso só rende se o
formatador melhorar junto.

Ambos os caminhos devolvem exatamente as mesmas linhas; o benchmark falha se
divergirem.

### Pt/Lt no schema do Zabbix

Não se aplica ao schema SQL do Zabbix: tanto o `myimport` quanto uma
`FOREIGN KEY` recebida pelos protocolos MySQL/PostgreSQL viram **coluna
indexada**, não `Pt`/`Lt`. `Pt` guarda o **recid** do pai enquanto uma FK SQL
guarda o **valor da PK**. Usar `Pt` exigiria traduzir valor→recid a cada
inserção e mudaria o que a coluna devolve num `SELECT`. Assim, FKs repetidas
para a mesma tabela e FKs compostas são aceitas normalmente como índices; o
caminho `Pt`/`Lt` fica para schemas que o declarem explicitamente.

O índice que a FK garante nasce com `Dp` (duplicatas), que é o certo para o
lado N de um 1:N — mas **um `UNIQUE` declarado tem prioridade**. Como o `ALTER`
é lido antes da passagem que aplica os índices, uma coluna FK que também
participa de um `UNIQUE` composto chegava lá já com `Ix|Dp`, e o `dup` do grupo
sai do flag da primeira coluna: `UNIQUE (hostid,key_)` em `items` virava chave
duplicável — unicidade não imposta e mais 8 bytes de `recid` por entrada.
`My_ddl_finish()` agora limpa o `Dp` quando o índice é único (chave de 272 para
264 bytes, e voltou a ser única).

### `NULL` persistente e `LEFT JOIN`

Tabelas SQL novas usam `Nullmap`: um bitmap no fim de cada registro, sem mover
o offset de nenhum campo. Assim `NULL`, zero e string vazia são três valores
distintos; o bit atravessa escrita, leitura, transação, trigger, migração e os
protocolos texto/binário. `LEFT JOIN` sem par marca toda a imagem interna como
NULL, inclusive campos `NOT NULL` (a nulidade vem do join, não de uma linha
armazenada). Tabelas legadas sem a flag continuam byte a byte compatíveis e
consideram todos os valores armazenados não nulos.

Índices omitem chaves que contêm NULL. Isso reproduz a unicidade do MariaDB —
vários NULLs cabem numa `UNIQUE`, valores não nulos repetidos não — e o
planejador evita usar esse índice para ordenar a tabela inteira, pois isso
perderia as linhas nulas. `IS NULL`, lógica ternária, `IN`/`NOT IN`, agregados,
`DISTINCT`, `GROUP BY` e ordenação têm casos de regressão em `make dmlcheck`.
Defaults literais são persistidos no sidecar `.def` e recarregados no restart.

## `DISTINCT`, `OFFSET` e subconsulta em `IN`

`LIMIT n OFFSET m` e `LIMIT m, n` — as duas formas do MySQL. O salto vive
dentro de `sql_emit_row()`, não nos oito pontos de emissão, porque `nrows` e o
teto do `LIMIT` não podem contar linha pulada: senão `LIMIT 5 OFFSET 2`
devolveria 3.

`ORDER BY t.campo` e `GROUP BY t.campo` passaram a aceitar nome qualificado —
a forma normal quando há JOIN, e antes era erro de sintaxe.

`DISTINCT` guarda as chaves já emitidas. O teto é 8.192 valores distintos, e
passando disso a consulta **falha** em vez de devolver um resultado com
duplicatas que o cliente tomaria por distinto.

`IN (SELECT ...)` executa a subconsulta e transforma o resultado na lista que
o `IN` já sabia avaliar. A extração usa o **callback de streaming**, não o
JSON: extrair do texto obrigava a adivinhar onde acaba o cabeçalho, e o
`"cols":[...]` entrava na lista como se fosse dado — o primeiro teste pegou
exatamente isso.

## Prepared statements

```bash
make stmtcheck
```

`COM_STMT_PREPARE/EXECUTE/CLOSE/RESET`. Não é opcional: o driver Go
(`go-sql-driver/mysql`) usa prepares do servidor por padrão e o JDBC com
`useServerPrepStmts=true` também — sem isto eles nem conectam.

Testado com `mysql_stmt_*` do cliente MariaDB oficial, que é a mesma API que
esses drivers usam por baixo. Sete casos, incluindo parâmetro em JOIN, `COUNT`
com parâmetro e reuso do mesmo statement com valores diferentes.

Três coisas que definem o desenho:

- **A resposta do EXECUTE usa o protocolo binário de linha**, não o texto:
  bitmap de NULL com **dois bits de deslocamento** e valores codificados por
  tipo (inteiro em little-endian, o resto length-encoded). Mandar linha de
  texto ali não dá erro — dá valor errado ou conexão perdida.
- **Os tipos dos parâmetros ficam guardados no statement.** O cliente só os
  envia quando mudam (`new_params_bound_flag`); nas reexecuções vêm apenas os
  valores, ainda no formato binário do tipo anterior. Sem lembrar, a segunda
  execução lia um inteiro de 8 bytes como se fosse string e a consulta voltava
  vazia — foi exatamente o que o teste pegou.
- **A substituição dos `?` é textual**, porque a engine não tem parâmetro. Por
  isso o escape de aspas não é cosmético: sem ele um valor vindo do cliente
  vira injeção de SQL.

**Limitação:** o `COM_STMT_PREPARE_OK` declara `num_columns = 0`. Saber as
colunas ali exigiria planejar a consulta sem executá-la, e a engine não separa
as duas coisas. O cliente recebe a definição real no EXECUTE, que carrega o
próprio cabeçalho; o custo é que `mysql_stmt_result_metadata()` **antes** do
execute vem vazia.

## Comparativo com o MariaDB

```bash
make benchcmp                 # precisa do usuario 'bench' no MariaDB
make benchcmp BENCH_N=100000  # base maior
```

`test/bench.c` é o **mesmo binário** nos dois lados e ambos usam socket Unix
explicitamente. Isso elimina TCP de loopback da comparação e mantém iguais o
cliente, o protocolo e a leitura dos resultados. A medida continua sendo do
servidor completo (protocolo, parser e motor), não apenas do motor embarcado.

Rodada de 08/08/2026 no `subspace` (8 núcleos, 62 GB, ocioso), 20.000 linhas e
**uma conexão**. SchipDB e MariaDB sem fsync usam mediana de 11; a coluna
MariaDB com fsync usa mediana de 5 devido ao custo de commit. MariaDB 11.8.6,
InnoDB com buffer pool de 128 MB:

| carga | MariaDB c/ fsync | MariaDB s/ fsync | SchipDB | SchipDB/MariaDB s/ fsync |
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

**A comparação de motor equivalente é a coluna sem fsync.** A SchipDB ainda
não força persistência física a cada commit; portanto, confrontá-la apenas com
`innodb_flush_log_at_trx_commit=1` exageraria a vantagem. No mesmo nível de
durabilidade ela venceu as dez cargas por **1,54x a 2,25x**. A coluna com
fsync permanece para mostrar o custo da configuração padrão do InnoDB.

O comparativo antigo usava TCP nos dois servidores. Ele fica apenas como dado
histórico nas discussões de custo do fio abaixo e não deve ser misturado com
esta tabela por socket Unix.

### SQLite: a comparacao motor a motor

```bash
make benchsq     # SQLite, nos dois ajustes de durabilidade
make benchemb    # SchipDB EM PROCESSO, sem servidor
```

O SQLite e' o par mais proximo que a SchipDB tem: as duas sao **embarcaveis**,
o banco roda dentro do processo. E' a comparacao mais interessante da bateria e
tambem a que obrigou a corrigir o metodo.

**O problema que ele expos.** Pelo fio, a SchipDB entrega ~40.000 op/s em
`insert`, `update`, `delete` **e** `rollback` -- cargas cujo custo de motor nao
tem nada a ver uma com a outra. Um teto plano assim nao e' o motor, e' o
round-trip. Medir o SQLite (em processo) contra a SchipDB (atraves do
`schipmyserverd`) compararia o **motor de um com o protocolo do outro**. Por
isso existe o `benchemb.c`: a SchipDB chamada direto, via `Tsql_exec_cb`, nas
mesmas condicoes do SQLite.

Quanto custa o fio (subspace, N=20.000, mediana de 3, op/s):

| carga | em processo | via `schipmyserverd` | o fio come |
|---|---:|---:|---:|
| insert autocommit | 241.304 | 40.818 | 83% |
| insert em transacao | 242.887 | 40.527 | 83% |
| select pontual | 166.429 | 32.213 | 81% |
| select faixa (100) | 45.727 | 19.828 | 57% |
| count(*) filtrado | 129.177 | 31.630 | 76% |
| join filtro na 1a | 28.085 | 15.501 | 45% |
| join filtro na 2a | 33.996 | 17.045 | 50% |
| update por chave | 321.021 | 41.380 | 87% |
| delete por chave | 302.947 | 40.952 | 86% |
| rollback (200x20) | 202.410 | 39.708 | 80% |

**Socket e protocolo consomem 4/5 da vazao do motor.** O padrao e' coerente:
quanto mais barata a operacao, maior a fatia que o fio leva -- no `update` por
chave, 87%; no `join`, que ja' custa caro por si, 45%. Todo numero deste README
comparado com MariaDB e PostgreSQL esta' desse lado do fio; e' comparacao justa
com **eles** (que tambem pagam rede), e nao mede o motor.

**Motor a motor**, os dois em processo, SQLite com `synchronous=off` +
`journal_mode=wal` (a SchipDB nao faz `fsync`, entao o relaxado e' o
comparavel):

| carga | SchipDB | SQLite | |
|---|---:|---:|---|
| insert autocommit | **278.827** | 73.279 | SchipDB 3,8x |
| insert em transacao | **273.828** | 250.065 | SchipDB 1,1x |
| select pontual | **286.095** | 146.247 | SchipDB 2,0x |
| select faixa (100) | **71.951** | 61.379 | SchipDB 1,2x |
| count(*) filtrado | **189.541** | 150.991 | SchipDB 1,3x |
| join filtro na 1a | **52.954** | 45.254 | SchipDB 1,2x |
| join filtro na 2a | **56.136** | 48.366 | SchipDB 1,2x |
| update por chave | **170.772** | 94.570 | SchipDB 1,8x |
| delete por chave | **164.961** | 79.022 | SchipDB 2,1x |
| rollback (200x20) | **272.418** | 250.237 | SchipDB 1,1x |

SchipDB ganha as dez, hoje. Nem sempre foi assim: a tabela ate' aqui tinha tres
linhas do SQLite na frente (faixa indexada, os dois `join`) -- o que mudou e'
a proxima secao.

Contra o SQLite no **default de fabrica** (`synchronous=FULL`,
`journal_mode=DELETE`) o quadro e' ainda mais largo: 327 op/s no insert avulso,
340 no update, 332 no delete -- a SchipDB fica **~900x** a frente. Mas isso e'
medir `fsync`, nao motor, e por isso a tabela que vale e' a de cima. O numero
duravel esta' aqui pelo mesmo motivo que a coluna "fora do banco" existe na
tabela de disco: escondendo-o, a comparacao ficaria bonita e errada.

### O SQLite ganhava em tres cargas — a causa nao era o `JOIN`

As tres linhas em que o SQLite ganhava (faixa indexada, os dois `join`) tinham
dois suspeitos obvios: o cache de plano nao cobrir `JOIN`, e a escolha de
indice nao considerar custo quando ha' mais de uma coluna indexada no `WHERE`.
Os dois foram investigados a fundo, e nenhum era a causa:

- **Cache de plano para `JOIN`**: ja' funcionava. `sql_plan_cacheable()` so'
  rejeita juncao de 3+ tabelas ou self-join -- um `JOIN` de 2 tabelas com o
  literal do `WHERE` mudando a cada chamada ja' reaproveitava o plano
  resolvido. Confirmado com contador de hit/miss (19.999 de 20.000 acertos) e
  com A/B forcando `Tsql_plan_cache_clear()` a cada chamada: 37.049 op/s com
  cache contra 22.799 sem -- ~1,6x que ja' estava em uso, nao um gargalo.
- **Escolha de indice por custo**: implementada mesmo assim (era um bug real
  para `WHERE` com duas colunas indexadas ambiguas), mas nao mudou nenhuma das
  tres linhas -- nenhuma das consultas do benchmark tem mais de uma coluna
  indexada em jogo, entao nunca houve escolha a fazer.

A causa real apareceu com `perf record` num laco apertado das duas cargas:
**55% a 62% de toda a CPU** ia para `__mpn_divrem` e a aritmetica de precisao
arbitraria que a glibc usa por baixo de `snprintf("%.4f", ...)` -- toda linha
lida da coluna `value` (`DOUBLE`, 4 casas) pagava essa conversao para garantir
arredondamento IEEE exato, e ela dominava indice, juncao e tudo mais.

O `Tvar_double()` compartilhado (`dbvar.c`) continua com o `snprintf` exato --
e' usado pela TUI, por relatorios, por qualquer consumidor que precise da
mesma garantia de arredondamento do MariaDB/glibc. O que mudou foi so' a
emissao de resultado SQL (`sql_json_value` e o caminho de callback de
`sql_emit_row`, em `dbsql.c`): um formatador rapido escala o double para
inteiro (o mesmo truque que ja' existia para `DECIMAL`) e formata sem tocar em
aritmetica de precisao arbitraria, com arredondamento "para longe do zero" em
vez de "para o par mais proximo" -- imperceptivel num valor de metrica, e por
isso restrito a esse caminho em vez de entrar no formatador compartilhado.

Resultado: faixa indexada 52.095 -> 71.951 op/s (+38%), `join` 43.060 -> 52.954
e 44.814 -> 56.136 (+23%/+25%) -- as tres linhas viraram vitoria.

### Disco e tamanho do que se instala

```bash
make discocmp
```

Mesmos dados nas tres engines -- 20.000 linhas em `history`, 1.000 em `items`,
carregados pelos mesmos binarios de benchmark, mesmo gerador, mesma semente.

| engine | em repouso | em operacao | fora do banco (por instancia) |
|---|---:|---:|---:|
| **SchipDB** | **4,3 MB** | 192,0 MB | — |
| MariaDB | 13,6 MB | 13,6 MB | 172,0 MB (redo) |
| PostgreSQL | 17,1 MB | 17,1 MB | 544,0 MB (WAL) |
| SQLite | **1,1 MB** | 1,1 MB | — |

**A versao anterior deste README dizia que a SchipDB gasta 12x mais disco que
o MariaDB. Estava errado, e por duas vezes pela causa errada.** A correcao:

A SchipDB tem **dois** tamanhos. Em operacao cada arquivo cresce em passos de
32 MB (`Tschiptree_mmap_min_size * Tschiptree_chunk_size`) e o `fallocate`
reserva os blocos. Em repouso, o `Tdb_close` do **ultimo** handle encolhe cada
arquivo para o que de fato se usa: 192 MB viram 4,3 MB nos mesmos dados.

Medindo so' o primeiro numero, a SchipDB parecia gastar 12x mais que o
MariaDB. Medindo o que importa para dado guardado, ela gasta **3,2x menos** --
perdendo apenas para o SQLite, que e' um arquivo unico sem indice separado.

**Como o erro passou.** O `disco.sh` derrubava o servidor com `pkill` e media.
O `schipmyserverd` **nao encolhe no SIGTERM** -- quem devolve o espaco e' um
`Tdb_close`, e o servidor nao chega a fazer um que valha (ver `test/dbtrim.c`,
o utilitario que o script agora usa para forcar o close antes de medir). Isso
e' um defeito do servidor, nao da biblioteca: um processo qualquer que abra e
feche o banco recupera os 188 MB na hora.

Antes disso eu atribui os 32 MB ao `root_bits = 16`, e tambem estava errado:
um indice cru com 20.000 chaves ocupa 0,2 MB, e variar o `root_bits` de 2 a 16
muda isso em 0,1 MB. O `root_bits` custa `(2^root_bits) * slot_size` = 256 KB,
nao 32 MB.

**Para planejar disco**, use o numero EM OPERACAO: e' o que a maquina precisa
ter livre enquanto o banco roda. O numero de repouso vale para backup, copia e
base parada.

A coluna "fora do banco" existe porque ignora-la favoreceria InnoDB e
PostgreSQL: redo log, WAL e catalogos compartilhados sao por INSTANCIA, nao por
banco, mas alguem precisa pagar por eles.

#### Tamanho do que se instala

A comparacao justa nao e' `libschip.so` contra `libpq.so`: a primeira e' o
**motor** -- a SchipDB e' embarcavel, o banco roda dentro do seu processo -- e a
segunda e' so' um cliente. O motor do MariaDB e' o `mariadbd`; o do PostgreSQL
e' o `postgres`.

| | binario | tamanho |
|---|---|---:|
| **SchipDB** | 5 libs + `schipmyserverd` | **937,1 KB** |
| SQLite | `libsqlite3.so.0` | 1,5 MB |
| MariaDB | `mariadbd` | 27,0 MB |
| | `libmariadb.so.3` (cliente) | 357,7 KB |
| PostgreSQL | `postgres` | 9,7 MB |
| | `libpq.so.5` (cliente) | 354,3 KB |

**30x menor que o MariaDB, 10x menor que o PostgreSQL, e menor que o proprio
SQLite** -- carregando junto o servidor de protocolo MySQL, que o SQLite nao
tem. Nao inclui os modulos que MariaDB e PostgreSQL instalam a parte (plugins,
extensoes, locales) nem as dependencias comuns a todos (OpenSSL, zlib, libc).

Um erro que quase entrou aqui: `/usr/lib/.../libsqlite3.so.0` e `libpq.so.5`
sao **symlinks**, e `du -b` sem `-L` mede o link -- 19 bytes. O SQLite apareceu
com "0,0 MB" de motor na primeira rodada. So' nao passou porque era absurdo
demais; o `disco.sh` agora usa `du -Lb` e mostra KB abaixo de 1 MB, que era a
outra metade do disfarce.

O contraste com a linha de disco e' o resumo honesto: **o que se instala e'
pequeno, o que se aloca por tabela nao e'.**

### Custo fixo por comando: regressao medida e corrigida pela metade

A queda acima e' real. Ela foi uniforme -- 15 a 36% em todas as cargas --, e
uniforme assim aponta custo por COMANDO num caminho comum, nao um recurso
especifico.

O `perf` deu a resposta numa passada, depois de eu ter gasto tempo raspando
syscalls por conta propria: `__memset_avx2` com **20,9% da CPU do servidor**.

| causa | correcao | efeito |
|---|---|---|
| `Tsql_plan` chegou a **201 KB** com o pool de nos de expressao, e era zerado inteiro por comando | vetores grandes para o fim da struct, fora do memset; cada elemento ja' e' zerado ao ser alocado, e os contadores limitam o que pode ser lido | 201 KB -> **36 KB** por comando |
| `Myauth_check` abria, lia e fechava `global_priv.auth` **por acesso a coluna**, ou seja por LINHA: 62.727 aberturas para 200 INSERTs, todas ENOENT porque aquele banco nem tem contas | catalogos em memoria, revalidados por `stat` uma vez por comando | some do perfil |
| buffer de JSON nascia com 64 KB por consulta, mesmo no modo callback, em que so' cabecalho e rodape passam por ele | comeca com 1 KB e cresce | some do perfil |
| cache de triggers revalidava por `stat` a cada consulta ao cache | uma revalidacao por comando, via `Tsql_stmt_epoch` | -2 syscalls/comando |

Resultado: insert autocommit 33.293 -> **40.566** (+22%), delete 35.122 ->
**42.183** (+20%), update 35.765 -> **42.222** (+18%).

As verificações restantes de triggers e `AUTO_INCREMENT` deixaram de fazer
`stat()` por comando: usam uma geração compartilhada por `mmap`, incrementada
após DDL. Isso mantém a invalidação imediata entre workers sem pôr I/O no
caminho quente. O perfil TCP passou a ser dominado pelo próprio fluxo MySQL
request/response (`send`/TCP), não pelo motor.

Duas licoes que valem mais que os numeros:

- **Perfilar antes de otimizar.** Comecei contando syscalls e cacheando o
  catalogo de contas, e ganhou pouco. O `memset` era tres vezes maior e so'
  apareceu quando rodei o `perf`.
- **O memset geral escondia um defeito.** Ao tira-lo, `INSERT` e `UPDATE`
  passaram a falhar: os parsers deles preenchiam `cols[]` sem zerar o elemento
  e herdavam `v`/`f`/`aggr` do comando anterior. Estava errado desde sempre --
  o zeramento em bloco mascarava.

### Durabilidade opcional: `SCHIPMY_SYNC_ON_COMMIT` (2026-08-21)

Desligada por padrao -- sem a variavel, o comportamento e' o de sempre.

Ligada, o commit desce dado e indices das tabelas TOCADAS. Entrega
durabilidade do que foi CONFIRMADO; NAO entrega atomicidade apos queda,
porque o desfazer vive em memoria. Fechar isso exigiria WAL, e WAL exige
controlar quando a pagina de dados desce -- o que o `mmap` nao permite. Foi
decisao explicita manter o `mmap`.

Medido em disco REAL (RAID1 NVMe por software):

| | sync OFF | sync ON |
|---|---|---|
| insert autocommit | 85.429/s | **1.057/s** |
| insert em transacao | 89.442/s | **79.049/s** |
| update por chave | 67.611/s | 1.774/s |

O custo e' por COMMIT, nao por linha -- e' por isso que o lote quase nao paga.
O MariaDB paga o mesmo: 25.442/s com `innodb_flush_log_at_trx_commit=0`
contra 1.612/s com `=1`. No mesmo nivel de durabilidade e em lote, 79.049
contra 25.782.

**Duas armadilhas de medicao, as duas custaram uma conclusao errada:**

- `msync(MS_SYNC)` sozinho NAO manda o dado ao dispositivo. Medido: 13.412
  chamadas em 0,0117 s -- menos de 1 us cada, contra ~1 ms de um flush real.
  Quem garante e' o `fdatasync` do descritor.
- **`/tmp` e' `tmpfs` em muitas maquinas**, inclusive no subspace. Banco de
  benchmark ali mede RAM: `msync` e `fdatasync` viram no-op e a durabilidade
  aparece como "custo zero". Para medir flush, `SCHIP_DBROOT` tem de estar em
  disco de verdade.

**Nao implementado:** group commit. O que existe e' sync direto por commit.
Ele importaria no autocommit linha a linha, onde ficamos em 1.057/s contra
1.612/s do MariaDB -- que agrupa commits concorrentes num flush so'. Em lote
nao faz diferenca.

### Segunda rodada de perfil: o kernel era dois tercos (2026-08-20)

Perfil com `perf` no servidor, sob o benchmark completo:

| | antes | depois |
|---|---|---|
| kernel | 65,74% | **43,37%** |
| libc | 19,20% | 26,44% |
| codigo proprio | **14,65%** | ~30% |

O primeiro numero decidiu a estrategia: com 14,65% do CPU no codigo proprio (a
libschiptree sozinha com 2,21%), micro-otimizar funcao nao tinha para onde ir.
A alavanca era **reduzir syscall** -- eram ~7 buscas de arquivo FRACASSADAS por
consulta, 163.314 `newfstatat` e 65.305 `openat` para 32.662 consultas.

Quatro mudancas, todas medidas por contagem de syscall (deterministica) e nao
por tempo de parede (ruido de +-8%):

| onde | o que era | o que virou |
|---|---|---|
| `Tdb_schema_generation` | reabria `.schema.gen` a cada comando; sem DDL o `open` FALHAVA | descritor guardado em `Tdb.schema_genfd`, leitura por `pread` |
| revalidacao do catalogo de auth | 1 `stat` por catalogo por comando (5 por comando) | contador unico em `generation.auth`, lido por `pread` |
| `Tbuf_reset` (libschipbase) | `memset` da CAPACIDADE do buffer a cada resposta | termina o primeiro byte, O(1) |
| `Tsql_exec_cb_len` | detectava tabela derivada ANTES do cache de plano | cache primeiro; acerto prova que nao e' derivada |

Tempo de syscall no mesmo ambiente: **0,887 s -> 0,374 s**. Vazao das operacoes
de leitura: `select pontual` 68.167 -> **80.458** (+18%), `count(*)` 67.593 ->
75.456 (+12%).

**Socket Unix rendeu mais que as quatro juntas, sem tocar em C:** mesmo
servidor atendendo as duas vias, media **+33%** (insert em transacao 41.767 ->
59.984). A producao do Zabbix foi migrada para `DBSocket`. Atencao: `DBSocket`
e `DBPort` sao mutuamente exclusivos no Zabbix -- deixar os dois faz o servidor
sair em 10 ms com erro de configuracao.

Tres armadilhas que custaram tempo e valem mais que os numeros:

- **Otimizar o `open` ligou o trabalho que ele evitava.** Guardar o descritor do
  `.schema.gen` mantendo o `flock` da leitura PIOROU: antes o `open` falhava e o
  resto do caminho nunca rodava; depois passaram a rodar 130.488 `flock` +
  65.245 `pread`. So' com a leitura sem trava o ganho apareceu.
- **Trocar `stat` por `open` falho nao e' ganho.** A primeira versao do contador
  de auth retentava o `open` a cada chamada; num banco sem catalogo `mysql/` ele
  falha sempre -- 130.705 `openat`, o mesmo custo de resolver caminho. A
  indisponibilidade precisa ser LEMBRADA.
- **Percentual de perfil so' compara dentro da mesma medicao.** Ao fim,
  `sql_next` SUBIU de 4,81% para 5,74% -- nao piorou: o total encolheu, entao o
  que resta ocupa fatia maior.

E uma correcao de rota: o `memset` era o maior item (9,30%) e a hipotese obvia
-- o `calloc` do buffer de callback -- estava ERRADA (9,30% -> 8,79%). A fonte
real so' apareceu com `--call-graph dwarf,16384`, porque o binario nao tem
frame pointer e o grafo padrao vinha truncado.

Onde parar: o perfil ficou achatado (`sql_next` 5,74%, `strlen` 4,31%,
`Tschiptree_action` 3,38%). O `sql_parse` em **0,13%** prova que o cache de
plano acerta -- o que sobra de lexer e' classificar o texto e ligar literais,
trabalho necessario. Quem quiser evitar isso usa **prepared statements**, que o
servidor ja' implementa; e' escolha do cliente.

### Emissao de linha: era o gargalo, deixou de ser

A primeira medicao mostrou um padrao limpo: toda carga que devolvia **uma**
linha a SchipDB ganhava, toda que devolvia ~20 linhas ela perdia. O `benchrow`
separa `custo = fixo + k x porlinha` medindo `LIMIT 1` contra `LIMIT 100`:

| | custo fixo por consulta | custo por linha |
|---|---:|---:|
| SchipDB, antes | 86,8 us | 1,315 us |
| SchipDB, agora | **35,1 us** | **0,191 us** |
| MariaDB | 59,6 us | 0,151 us |

A causa era um `writev` **por pacote**, e result set e' um pacote por linha:
uma consulta de 100 linhas custava ~104 syscalls contra 1 ou 2 do MariaDB
(medido com `strace -c`: 802 chamadas para 100 consultas de 3 linhas). A
correcao e' a mesma que o MariaDB usa -- um buffer de saida (`Myconn.net`,
16 KB) que acumula pacotes e descarrega de uma vez.

A descarga fica em **um ponto unico**: `My_pkt_read` esvazia o buffer antes de
esperar o cliente. Assim e' impossivel um caminho novo esquecer de mandar a
resposta e travar a conexao.

Custo por linha caiu **6,9x** e a distancia para o MariaDB foi de 5,8x para
1,26x; o custo fixo, que ja' era parelho, ficou 1,7x melhor. No comparativo, o
`select faixa` saiu de 0,51x para 1,71x e o `join` de 0,60x para 1,60x.

Um segundo ajuste entrou junto: `sql_cb_cols()` era recalculado a cada linha,
sendo fixo para a consulta toda; agora e' cacheado no `Tsql_plan`. Rende pouco
em consulta de poucas colunas e bastante em `SELECT *` de tabela larga.

### Ordem de juncao: escolhida, nao obedecida

As duas linhas de `join` da tabela sao a **mesma consulta** com os operandos
trocados. Antes: 17.551 contra 118 -- 150x, so' pela ordem em que as tabelas
foram escritas no `FROM`.

A causa nao era o acesso a' interna, que ja' era indexado. Era que a externa e'
sempre quem varre, e `sql_choose_scan()` so' olhava filtros da **primeira**
tabela do `FROM`. Em `FROM history h, items i WHERE h.itemid=i.itemid AND
i.itemid=5`, o filtro util esta' em `items`, que era a interna -- entao a
externa varria as 20.000 linhas de `history` para casar UMA linha de `items`.

Agora quem tem filtro indexado dirige. `sql_choose_scan_on()` foi
parametrizado pela tabela (era fixo em `p->from->f`) e a decisao pergunta a
mesma coisa das duas -- se a pergunta fosse reimplementada, as duas respostas
divergiriam no primeiro ajuste feito aqui.

**118 -> 19.687 op/s, 167x.** A ordem de escrita deixou de decidir o plano, que
e' o ponto: SQL gerado por ORM ou por ferramenta nao respeita ordem de `FROM`.

Nao inverte em tres casos, todos por correcao e nao por cautela:

- **`LEFT JOIN`** -- nao e' comutativo, inverter muda o resultado;
- **com `ORDER BY`** -- este executor nao ordena, depende da ordem em que a
  externa sai do indice; inverter mudaria a ordem das linhas **em silencio**;
- **quando a coluna de juncao do lado que viraria interna nao tem indice** --
  trocaria uma varredura por O(n*m), que e' pior.

`make joinordcheck` roda a mesma consulta nas duas ordens e compara os result
sets **byte a byte**, exigindo resultado nao vazio: reescrita de plano so' vale
se o resultado for identico, e ganhar 167x devolvendo linha errada nao e'
ganho. O comparador recusa conjunto vazio de proposito -- a primeira versao
dele aprovava dois erros como "identicos".

**Efeito colateral util:** o caminho `Pt`/`Lt` (`Tdb_forlist`, O(1) por par,
sem sondagem de indice) so' existe quando a externa e' o **pai**. Consulta
escrita como `FROM filho f, pai p WHERE f.paiid=p.id AND p.id=N` nunca o
alcancava, porque a externa era o filho. Com a inversao ela passa a alcancar.

### `SELECT ... FOR UPDATE`

Trava a tabela alvo (e as ligadas por `Pt`/`Lt`) **ate' o COMMIT ou ROLLBACK**,
nao so' pela duracao do comando. E' o que o gerador de ids do Zabbix exige:
ler `nextid`, usar o valor e gravar de volta tem de ser indivisivel.

Usa o mesmo mutex que o `Tdb_write` ja' usava -- process-shared e **robusto**:
se o processo dono morrer, o proximo a travar recebe `EOWNERDEAD` e recupera,
em vez de a tabela ficar travada para sempre. Uma conexao que cai com a
transacao aberta tambem libera, porque o worker desfaz a transacao ao encerrar
a sessao.

Fora de transacao nao faz nada -- nao ha' ponto de liberacao definido, e e'
exatamente o que o MySQL faz com `FOR UPDATE` em autocommit.

**Nao ha' deteccao de deadlock.** `Tdb_lock_all` ordena por nome de tabela
dentro de uma chamada, o que cobre a cascata `Pt`/`Lt`, mas nao a ordem em que
a aplicacao emite comandos: duas transacoes que travem duas tabelas em ordens
opostas ficam paradas uma pela outra ate' uma das conexoes cair. Uma transacao
pode segurar no maximo `Tdb_trans_max_locks` (32) mapas.

`make forupdcheck` prova a exclusao com **dois processos** disputando a mesma
linha, porque aceitar a palavra no parser nao prova nada -- um parser que
ignora o `FOR UPDATE` passaria num teste de "nao deu erro" e continuaria
gerando ids duplicados. Resultado: sem `FOR UPDATE`, 57 de 120 incrementos
perdidos; com, 120 de 120.

O teste tambem me corrigiu no caminho: a primeira versao usava `UPDATE nextid =
nextid + 1`, que **ja' e' atomico** por conta propria (o `Tdb_write` le' e grava
sob o mesmo lock) e por isso nao perdia nada nem sem `FOR UPDATE` -- media
zero. O guarda "se nem sem lock houver perda, o teste nao prova nada" foi o que
denunciou. O risco real, e o que o Zabbix faz, e' o cliente **reusar o valor
lido**: duas conexoes leem o mesmo `nextid` e gravam o mesmo `v + 1`.

### Formas de juncao

Alem de `INNER` e `LEFT` encadeados:

| forma | como e' feita |
|---|---|
| `RIGHT JOIN` | invertido no PARSER para `LEFT`, e o resto do sistema so' conhece `LEFT`. So' vale como primeira juncao: no meio de uma cadeia a inversao mudaria a ordem das anteriores, e ai' e' erro explicito |
| `CROSS JOIN` | produto cartesiano: o nivel varre a interna inteira, sem condicao |
| `USING (col)` | acucar para `ON anterior.col = esta.col` -- o lado esquerdo e' a tabela ANTERIOR da cadeia, nao necessariamente a primeira |
| `ON a.x=b.y AND ...` | a igualdade da' o acesso indexado; o resto vira condicao avaliada **naquele nivel** |

O `ON` com `AND` nao podia virar `WHERE`: num `LEFT JOIN`, condicao do `ON`
decide se ha' par, e condicao do `WHERE` decide se a linha sai. `make
joinncheck` tem o caso `LEFT + ON com AND` justamente para fixar essa
diferenca -- se o resto do ON fosse tratado como WHERE, as linhas sem par
sumiriam.

### `self join`: o que falta e por que

`FROM t a, t b` ainda nao funciona, e nao e' descuido de parser: as duas
aliases apontam para o MESMO `Tfile`, e o `Tvar` aponta fixo para o buffer de
registro do `Tflat`. O laco aninhado le' a linha da interna por cima da linha
da externa -- as duas aliases precisam de **dois registros vivos ao mesmo
tempo**.

Ha' um caminho: `Tvar` guarda `offset`, entao da' para duplicar o vetor de
`Tvar` de uma alias e rebasear os ponteiros sobre um buffer proprio, copiado a
cada linha da externa. Nao exige abrir o arquivo duas vezes. Mas mexe em
resolve, planejador (`sql_find_key` compara ponteiros de `Tvar`, e os
duplicados nao seriam encontrados -- a alias sombra perderia indice) e
executor. E' mudanca deliberada, nao apendice.

### Juncao de N tabelas

`FROM a,b,c`, `JOIN` encadeado e `LEFT JOIN` encadeado, ate' `SQL_MAX_JOIN + 1`
tabelas (5 hoje). A sincronizacao de configuracao do Zabbix junta tres e quatro;
parar na segunda recusava a consulta inteira.

E' **um** executor, um laco aninhado de N niveis -- nao um segundo executor ao
lado do de duas tabelas. O caso de duas tabelas passa pelo mesmo codigo, com a
escolha de ordem descrita acima aplicada quando `njoin == 1`. Cada nivel escolhe
sozinho entre as tres estrategias de acesso (Pt/Lt, indice no ON, varredura),
decididas **uma vez por consulta**: deixa-las dentro do laco custou 25% num
primeiro corte, por recalcular trabalho constante a cada linha externa.

Com tres ou mais tabelas a ordem escrita e' respeitada: escolher entre N ordens
exige estimativa de cardinalidade, que a engine nao tem, e trocar no chute
poderia piorar.

`make joinncheck` confere contra o **MariaDB**: mesmo esquema, mesmos dados, os
dois result sets comparados. Numa juncao de quatro tabelas com `LEFT JOIN` eu
erraria o resultado esperado escrito a mao antes da engine errar -- e a classe
de erro que mais assusta aqui (linha a mais, linha a menos, produto cartesiano
silencioso) nao aparece num teste de "nao deu erro".

O fixture histórico de `joinncheck` usa tabelas nativas antigas, sem `Nullmap`,
e por isso ainda contabiliza a representação zerada para provar compatibilidade
do formato legado. As tabelas criadas por SQL e pelo importador usam o bitmap;
nelas o cliente recebe NULL real, como conferido pela regressão DML.

### Quatro defeitos que este benchmark desenterrou

Ficam registrados porque nenhum dos testes anteriores os pegava -- todos
verificavam **correcao**, nenhum media **vazao**:

- **Faltava `TCP_NODELAY`.** O servidor escrevia cabecalho e corpo em `write()`
  separados; o Nagle segurava o segundo ate' o ACK atrasado do outro lado
  (~40 ms). Toda resposta pequena pagava isso, e a conexao ficava presa em ~22
  consultas/s. Com `TCP_NODELAY` no accept e envio unico: **44 ms -> 0,05 ms**
  por INSERT.
- **`UPDATE` e `DELETE` varriam a tabela inteira, sempre.** Ignoravam o indice
  que o `SELECT` ja' sabia escolher via `sql_choose_scan`. Passaram a usar o
  mesmo plano, com coleta compartilhada (`sql_collect_recids`): **105 -> 26.834
  op/s** em 20.000 linhas. De quebra corrigiu um risco de correcao -- o
  `UPDATE` regravava durante a varredura do indice que ele proprio alterava.
- **Um syscall por pacote na emissao de linha**, descrito acima.
- **A ordem do `FROM` decidia o plano da juncao**, descrito acima.

### O que este numero nao diz

- **Uma conexao.** O schipmyserverd e' pre-fork, um worker por conexao;
  concorrencia e' outro teste e provavelmente outra conclusao.
- **Leitura sem lock do lado da SchipDB.** Parte da vantagem de leitura e'
  exatamente isso, nao esperteza de indice. (Desde 2026-08-20 ha' serializacao
  por banco ENQUANTO uma transacao esta' aberta; fora de transacao a leitura
  segue sem lock, que e' o caso deste benchmark.)
- **Base pequena (20.000 linhas), tudo em memoria dos dois lados.** O buffer
  pool de 128 MB do InnoDB cabe a base inteira. Em volume que nao cabe em RAM a
  conclusao pode mudar nos dois sentidos.

## Dialeto SQL

```bash
make dialetocheck
```

`test/dialeto.c` mede **quanto de SQL existe**, por familia de construcao.
Cada caso roda tambem no MariaDB, que serve de arbitro: so' conta como falta se
ele aceitar -- assim erro meu ao escrever o SQL aparece como "invalido nos
dois" em vez de virar trabalho inventado. Quando os dois devolvem um escalar,
os VALORES sao comparados: aceitar a sintaxe e responder errado e' pior que
recusar.

**Hoje: 105 de 105 (100% da matriz explicita), 0 divergencias.** Era 17 de 64
(26%) antes do avaliador de expressoes. O percentual descreve somente os casos
enumerados pelo teste; nao afirma cobertura integral de toda a gramatica do
MariaDB.

> A matriz esteve em 102/105 por um tempo, com as tres divergencias todas em
> `UNION` -- e o texto aqui continuava anunciando "88 de 88, 0 divergencias",
> de quando a matriz tinha 88 casos. `make dialetocheck` e' a fonte da
> verdade; o numero escrito aqui e' um retrato e envelhece.

### Avaliador de expressoes

Ate' pouco tempo a engine so' tinha `Tsql_expr`: UM operador, coluna a'
esquerda, literal ou coluna a' direita. Nao havia `a*2+1`, funcao, `CASE`, nem
literal solto no `SELECT`.

Agora ha' uma arvore com precedencia de verdade:

```
OR  <  AND  <  NOT  <  comparacao  <  + -  <  * / %  <  unario  <  primario
```

Descida recursiva, uma funcao por nivel -- quem le' o codigo ve' a gramatica.

Os nos vivem num **pool dentro do plano** e se referenciam por indice, nao por
ponteiro: o plano continua uma struct copiavel, sem alocacao para liberar e sem
risco de vazar num caminho de erro. Ele ja' nasce e morre na pilha de
`Tsql_exec`.

| onde | o que passou a funcionar |
|---|---|
| `SELECT` | `aid*2+1`, `upper(nome)`, `case when ... end`, `1`, `'texto'`, alias sem `AS` |
| `ORDER BY` | `ORDER BY aid+1`, `ORDER BY upper(nome)`, `ORDER BY 1` (posicao), `ORDER BY <alias>` |
| agregacao | `count(*)*2` -- agregado DENTRO de expressao |

Funcoes escalares: `upper`, `lower`, `length`, `substring`, `concat`, `trim`,
`replace`, `abs`, `mod`, `round`, `floor`, `ceil`, `coalesce`, `ifnull`, `if`,
`now`, `unix_timestamp`, mais os apelidos do MySQL (`ucase`, `lcase`,
`char_length`, `substr`, `ceiling`).

Decisoes que valem registro:

- **A forma simples e' tentada primeiro.** `sql_parse_col()` continua sendo o
  caminho de campo/agregacao, que e' quem alimenta indice e `GROUP BY`; so' o
  que nao couber ali rebobina o lexer e vira arvore. Nada do que ja' funcionava
  mudou de caminho.
- **Semantica do MySQL onde ela e' peculiar:** `NULL` contamina aritmetica e
  `concat`; divisao por zero da' `NULL`, nao erro; comparacao entre texto e
  numero e' numerica; `AND`/`OR` curto-circuitam.
#### `WHERE` com expressao, sem perder o indice

Este era o passo delicado: `sql_choose_scan()` le' `Tsql_where[]` para decidir
por onde varrer, e trocar tudo por arvore custaria a escolha de indice -- de
onde vem a velocidade.

A solucao e' hibrida. O parser tradicional tenta primeiro, porque e' o unico
que o planejador entende; so' o que ele nao consegue analisar vira arvore. E
quando vira, as comparacoes `coluna <op> literal` da **cadeia AND de topo** sao
copiadas para `where[]` -- **so' para escolher a varredura**. Quem filtra e'
sempre a arvore.

A extracao **so' desce por AND**. Extrair de baixo de um `OR` ou de um `NOT`
daria uma condicao que a consulta nao exige, e a varredura pularia linhas
validas: resultado errado, nao apenas plano ruim. `make dmlcheck` tem um caso
so' para isso.

Medido em 20.000 linhas, mesma consulta, mesma base:

| forma | tempo |
|---|---:|
| `WHERE clock = X` (simples, indice) | 42,0 us |
| `WHERE clock = X AND ns+0 >= 0` (arvore, `clock` extraido) | **45,6 us** |
| `WHERE ns+0 = 12345` (arvore, nada a extrair) | 1.519,8 us |

A segunda linha e' a prova: com a extracao o custo fica no mesmo patamar do
acesso indexado. Sem nada indexavel para extrair, e' varredura mesmo -- 33x --
e isso e' honesto, porque nao ha' indice sobre `ns+0`.

### As quatro divergencias corrigidas

Divergencia e' pior que falta: passa calado.

- **`SELECT 1 FROM t WHERE ...` devolvia lixo binario.** A introspeccao
  testava so' o PRIMEIRO caractere do item (`item[0] >= '0'`), entao capturava
  qualquer consulta comecando com digito -- a coluna virava
  `"1 FROM t WHERE ..."`. E guardava ponteiro para um buffer local do laco, que
  saia de escopo antes do envio.
- **`LIKE` nao era `LIKE`.** So' entendia `%` nas pontas; `_` nao existia; o
  campo `Type_char` vinha preenchido com espacos e ninguem aparava (por isso
  `'%m'` nao casava com `"um"`); e o caso do `%` inicial lia ANTES do buffer
  quando o padrao era maior que o valor. Agora e' um casador com retrocesso,
  `%` e `_` em qualquer posicao, escape `\%`, e comparacao **sem diferenciar
  maiuscula** -- que e' o padrao do MySQL, e **muda** o comportamento anterior
  da engine.
- **`affected_rows` no `UPDATE`.** O MySQL conta linhas ALTERADAS, nao casadas.
  Agora a imagem do registro e' comparada antes e depois; se nada mudou, nem
  regrava. E como o handshake oferece `CLIENT_FOUND_ROWS`, o `Tsql_result`
  leva os dois numeros e o servidor escolhe pelo que o cliente negociou.
- **A quarta nao existia.** O `DELETE ... IN (SELECT ...)` divergia porque o
  `INSERT ... SELECT` falha do nosso lado e deixava dados diferentes de cada
  lado -- defeito do levantamento, nao da engine.

### O que ainda falta

Nenhuma construcao falta na matriz atual: `make dialetocheck` mede **128/128
(100%)**, sem divergencias com o MariaDB. Isso fecha a matriz explicita, nao
significa que toda a gramatica e toda a semantica do MariaDB estejam cobertas.
Subconsultas, self join, agregacao avancada, escrita com conflito, DDL pelo
fio e triggers persistentes passaram a fazer parte da regressao.

## Cobertura do Zabbix

```bash
make import DUMP=/tmp/server.sql   # uma vez
make zbxcheck
```

`test/zbxreal.c` nao e' regressao: e' um **levantamento de cobertura**. Cada
consulta e' da forma que o Zabbix server 7 emite, rodada contra o schema real
importado do `server.sql`.

**Hoje: 41 de 41 (100%).** Cobertura da lista continua nao sendo prova de que
um Zabbix server real sobe: o teste mede as formas SQL levantadas, nao foreign
keys, concorrencia, TLS nem o ciclo de vida completo do daemon. As triggers
tem uma aceitacao separada, `make zbxtriggercheck DUMP=...`.

### Feito

| construcao | quem usa | nota |
|---|---|---|
| `INSERT` multi-linha | history syncer | tuplas lidas do lexer uma a uma: memoria constante, independente do tamanho do lote |
| `DELETE`/`UPDATE ... LIMIT n` | housekeeper | para de coletar no limite, nao so' de aplicar |
| `NOT IN` / `NOT LIKE` / `NOT BETWEEN` | filtros gerais | a avaliacao ja' honrava `is_not`; so' o parser recusava o `NOT` entre campo e operador |
| `UPDATE campo = campo + N` | gerador de ids | so' sobre a PROPRIA coluna -- `a = b + 1` e' recusado, ver abaixo |
| `ORDER BY` com ate' 4 colunas | listagens | `ASC`/`DESC` por chave |
| Juncao de ate' 5 tabelas | sincronizacao de configuracao | `FROM a,b,c`, `JOIN` e `LEFT JOIN` encadeados |
| `SELECT ... FOR UPDATE` | gerador de ids | trava a tabela ate' o COMMIT; ver abaixo |

`UPDATE a = b + 1` e' recusado de proposito: `sql_eval_expr()` avalia sobre a
coluna de DESTINO, entao aceitar essa forma gravaria `a + 1` em `a` -- certo na
forma, errado no valor, e sem aviso.

`ORDER BY` multi-coluna tambem e' recusado em `JOIN`: aquele executor nao
ordena, depende da ordem em que a externa sai do indice, e isso so' atende a
primeira chave.

`make dmlcheck` confere os **valores** dessas construcoes (33 verificacoes), nao
so' que o comando passou -- um `INSERT` multi-linha que grava so' a primeira
tupla "passa" no levantamento de cobertura.

### O que ainda falta

Nenhum bloqueante conhecido nas 41 formas SQL medidas. O proximo veredito
relevante e' executar um Zabbix server real contra esta porta.

### Alem do SQL

Estes nao aparecem no levantamento porque nao sao consulta:

- **Os contadores de `SHOW GLOBAL STATUS` sao compartilhados.** `Uptime`,
  `Questions`, `Connections`, `Com_*` e conexoes correntes/pico vivem num
  `mmap` herdado pelos workers e sao atualizados atomicamente.
- **As 65 triggers do dump sao aplicadas pela engine.** `CREATE/DROP TRIGGER`,
  BEFORE/AFTER INSERT/UPDATE/DELETE, `OLD`/`NEW`, `SET NEW`, corpo
  `INSERT ... VALUES`, `BEGIN IF ... THEN`, `CREATE OR REPLACE`,
  `IF [NOT] EXISTS` e `AUTO_INCREMENT` sao persistentes. `zbxtriggercheck`
  exige 65/65 e valida `changelog`, `name_upper` e rollback.
- **Triggers guardam e aplicam `DEFINER`.** `CREATE/DROP` exige `TRIGGER` na
  tabela; escolher outro definer exige `SET USER`; comandos internos rodam com
  os grants do definer. Falha em trigger `AFTER` desfaz atomicamente a escrita
  principal e os efeitos anteriores da mesma instrucao.
- **As 277 foreign keys nao sao impostas**, incluindo os `ON DELETE CASCADE`.
- **Compostos sobrepostos usam o catálogo de índices.** Os dois casos do
  schema do Zabbix são persistidos e cada um mantém seu arquivo físico.
- **Nunca foi executado contra um Zabbix server de verdade.** Cobertura de
  forma de SQL e' condicao necessaria, nao suficiente.

## Transações

A libschip ganhou quatro funções — `Tdb_begin`, `Tdb_commit`, `Tdb_rollback`,
`Tdb_intrans` — e o servidor as liga a `BEGIN` / `START TRANSACTION` / `COMMIT`
/ `ROLLBACK` / `SET autocommit=0`.

O desenho saiu de uma restrição, não de uma preferência: **transação não pode
custar nada para quem não usa**. A vantagem de velocidade da SchipDB vem em boa
parte de leitura não pegar lock e de escrita ir direto ao arquivo; um WAL ou um
snapshot por transação devolveria essa vantagem. Então o que existe é um
**desfazer em memória**, e o gancho, nos três pontos de escrita
(`Tdb_write` nos dois caminhos, `Tdb_rewrite`, `Tdb_delete`), é literalmente
`if(db->trans)` antes de qualquer outra coisa. Fora de transação o caminho é o
mesmo de antes, byte por byte.

Como funciona: cada escrita dentro de `BEGIN` guarda a imagem anterior do
registro (lida **do arquivo**, não do buffer do chamador, que já pode ter sido
alterado). `COMMIT` só descarta essa lista — as escritas já estão no arquivo, e
é daí que vem a ausência de isolamento. `ROLLBACK` percorre a lista ao
contrário: inserção vira delete, alteração restaura os bytes e regrava,
deleção regrava no mesmo recid e reinsere os índices.

Onde isto **não** vale está em [Limitações conhecidas](#limitações-conhecidas)
— leia antes de confiar.

Três testes, porque são três coisas diferentes: `make transcheck` prova a
máquina da libschip chamando `Tdb_begin` direto (39 verificações); `make
transwirecheck` prova a outra metade, com o cliente **oficial** da MariaDB, que
os comandos chegam pelo fio, que as flags de status refletem a transação e que
uma tabela recusada não derruba a conexão; e `make transowncheck` prova que a
posse da transação é **exclusiva entre processos** — 8 processos disputam o
`BEGIN` e exatamente um pode ganhar.

O terceiro nasceu de um defeito real: a posse era tomada por compare-and-swap
mas o resultado era **descartado**, e os 8 processos ganhavam o `BEGIN`, cada
um se achando o dono. O teste foi rodado contra o código com o defeito antes de
ser aceito — teste de regressão que não falha na versão quebrada não prova
nada.

### `COUNT(*)` sobre conjunto vazio

Achado enquanto se escrevia o teste do fio, e não tem a ver com transação:
`SELECT COUNT(*) FROM t WHERE <nada casa>` devolvia **result set vazio** em vez
de uma linha com `0`. Todo cliente MySQL lê `row[0]` direto e via zero linhas —
quebra silenciosa. Agora um agregado sem `GROUP BY` sempre devolve exatamente
uma linha. E sobre conjunto vazio só `COUNT` vale `0`: `SUM`, `MIN`, `MAX` e
`AVG` saem `NULL`, porque "soma zero" e "não havia o que somar" não são a mesma
coisa.

## `UNION` e `UNION ALL`

As duas metades rodam como consultas independentes e um callback interno funde
o resultado. **Não** é concatenação dos dois JSON prontos: no modo texto daria
para emendar, mas pelo protocolo o cliente receberia **dois cabeçalhos** e
dessincronizaria — um result set tem um cabeçalho só. O cabeçalho vem da
primeira metade; os seguintes são descartados.

`UNION` deduplica (teto de 8.192 linhas distintas, e acima disso falha
sugerindo `UNION ALL`); `UNION ALL` mantém repetidas.

> Esta fusão estava correta, mas **nunca era alcançada**: o corte das duas
> metades media o tamanho da segunda na posição do `UNION` e copiava a partir
> do `SELECT`, lendo além do fim do SQL. O lixo entrava na segunda consulta e
> o parser recusava. Corrigido em 2026-08-12 — a matriz voltou a 105/105.
> Rodadas posteriores ampliaram a matriz para 128/128.

## Dialeto PostgreSQL

```bash
SCHIPMY_PORT=3316 SCHIPMY_PG_PORT=5416 schipmyserverd -s segredo
psql "host=127.0.0.1 port=5416 user=app dbname=zabbix sslmode=require" -c '\dt'
```

Uma instância, dois protocolos, mesmos dados e mesmas contas.
`SCHIPMY_PORT` ativa MySQL e `SCHIPMY_PG_PORT` ativa PostgreSQL; com as duas
variáveis preenchidas, ambos sobem. As opções `-p` e `-P` são equivalentes e
têm precedência sobre o ambiente.

No pacote systemd, o arquivo `/etc/schipmyserverd.conf` vem com MySQL na
porta `3316` e PostgreSQL na `5416`.

**Nenhuma migração de contas.** O verificador SCRAM-SHA-256 não deriva do hash
`mysql_native_password`, mas a recíproca não era necessária — recebendo a
senha em claro, o servidor refaz o hash do MySQL e compara. Conta antiga entra
pelo método `password` (sobre TLS) e passa a usar SCRAM assim que a senha for
redefinida uma vez.

Funciona: SCRAM-SHA-256, protocolo simples e estendido
(`Parse`/`Bind`/`Execute`) com parâmetros binários (inteiros, ponto
flutuante, booleano e texto), statements preparados
nomeados, transações com estado no `ReadyForQuery`, TLS, `\dt`, `\d`, `\l` e
o `DatabaseMetaData` do JDBC — o que o DBeaver usa.

`INSERT`/`UPDATE`/`DELETE ... RETURNING` devolve result set real nas duas
portas, cobrindo `RETURNING *` e `RETURNING coluna[, coluna...]`. É o caso que
ORMs usam para recuperar chave gerada ou a linha gravada. Expressões no
`RETURNING` ainda ficam fora.

Tipos PostgreSQL comuns de aplicação entram no DDL: `SERIAL`/`BIGSERIAL` via
`nextval()`/sequência do `pg_dump`, `JSON`/`JSONB` e `tipo[]`. `JSONB` e arrays
são armazenados como texto longo para round-trip simples; não há operadores
nativos (`->`, `->>`, `@>`, `unnest`, GIN/GiST etc.) nem validação estrutural.

**Pool de conexão entra.** `SELECT 1` — o `connectionTestQuery` padrão do
HikariCP — e `Connection.isValid()` respondem nos dois protocolos. O parser da
engine exige `FROM`, então `SELECT` sem `FROM` é interceptado antes dela;
antes disso um pool descartava toda conexão que abria, no health check, sem
nunca chegar a uma consulta útil.

A política da conta vale igual nas duas portas: `ACCOUNT LOCK`, padrão de
host, `REQUIRE SSL`, expiração de senha e limites de recurso.

Validado contra os **clientes oficiais**, pelo mesmo motivo que `make check`
usa a libmariadb — quem fala do outro lado não é o nosso código:

```bash
make pgcheck        # libpq
make jdbccheck      # pgjdbc, em configuração padrão
make pgtlscheck     # TLS e REQUIRE SSL
make pgpolicycheck  # política de conta nas duas portas
```

`SCHIPMY_PGTRACE=1` registra toda consulta que o cliente manda — cada driver
introspecta de um jeito, e é assim que se descobre o que o seu pede.

Fora, recusado com erro declarado: `\d+`, `CancelRequest`, parâmetro binário
de `numeric`/`date`/`timestamp`, operadores nativos de `JSONB`/array,
`pg_advisory_lock`/advisory locks reais e CTE recursiva genérica. A exceção de
CTE hoje é a consulta de dependências do `pg_dump`, que toca `pg_depend` e
responde vazio corretamente porque a engine não modela dependências desse tipo.

**Transação concorrente tem limite, e ele não é do dialeto.** O desfazer ainda
vive no handle do banco e não há isolamento entre conexões, mas a transação tem
dono explícito: duas conexões no mesmo worker podem compartilhar o banco sem
uma dar `COMMIT`/`ROLLBACK` no trabalho da outra. O `pgcheck` força `-w 1` e
valida esse caso. Desenho e decisões em
[`docs/DIALETO_POSTGRES.md`](docs/DIALETO_POSTGRES.md).

## Metadados: navegar o banco, não só consultá-lo

`make qcheck` também roda `test/metatest.c`, que cobre o que uma ferramenta
gráfica dispara para montar a árvore do schema:

```
SHOW DATABASES / TABLES / FULL TABLES        207 tabelas
SHOW COLUMNS FROM images / DESCRIBE users    Field Type Null Key Default Extra
SHOW INDEX FROM users                        uma linha por campo de cada chave
information_schema.SCHEMATA / TABLES / COLUMNS
```

`SHOW COLUMNS` sai do catálogo com o tipo SQL montado a partir de
`Types[].sqlname` mais `size`/`dec` — `varchar(100)`, `bigint unsigned`,
`decimal(9,2)`. `SHOW INDEX` mostra as chaves compostas com `Seq_in_index`
correto, então dá para ver no cliente que `(hostid, clock)` é uma chave só.

Duas coisas que só apareceram testando com o cliente de verdade:

- **`SHOW TABLES` travava o cliente.** A engine tem o comando, mas
  `sql_exec_show_tables()` monta JSON direto, sem passar pelo callback de
  linha — pelo fio não ia result set nenhum e o cliente esperava para sempre.
  Por isso os metadados são interceptados **antes** da engine.
- **`information_schema` respondia vazio.** A camada roda duas vezes: uma
  antes de abrir o banco (para `SHOW DATABASES`, que não precisa dele) e outra
  depois. A primeira estava capturando também o `information_schema` e
  devolvendo result set vazio — a ferramenta concluiria que o banco não tem
  tabela alguma.

O filtro `WHERE TABLE_NAME='x'` é extraído por varredura de texto, não por
parser: as consultas que as ferramentas geram vêm de template e sempre trazem
o filtro nessa forma. Sem ele, `information_schema.COLUMNS` devolveria as
colunas de todas as tabelas e o cliente mostraria o schema errado.

## Compilar e rodar

```bash
cd ~/projetos/c/schipmyserverd && make
```

Teste de aceitação completo (sobe o servidor, roda o cliente oficial, derruba):

```bash
make check
```

Um processo só, porta alta, útil sob `gdb`:

```bash
./build/schipmyserverd -1 -p 13306 -s segredo
```

Pool pre-fork com 8 workers na porta padrão (3306 exige privilégio):

```bash
./build/schipmyserverd -p 3306 -w 8 -s segredo
```

Opções: `-p` porta, `-w` workers, `-s` senha (ou `SCHIPMY_PASSWORD`),
`-v` string de versão anunciada, `-1` processo único.

## Contas e privilégios

```bash
make authcheck
```

Enquanto o catálogo de contas está vazio, `-s` funciona como senha de
bootstrap para preservar instalações e testes antigos. O primeiro `CREATE
USER` materializa a sessão corrente como administrador; depois disso o
handshake deixa de aceitar usuários arbitrários e consulta contas persistidas
por `usuario@host`.

O catálogo fica sob `mysql/sets`, é protegido por `flock`/`fsync` e aparece
por SQL como `mysql.global_priv` e `mysql.user`. Estão implementados:

- `CREATE USER`, `ALTER USER ... IDENTIFIED BY`, `DROP USER`, variantes
  `IF [NOT] EXISTS`/`OR REPLACE`, bloqueio, expiração e `SHOW CREATE USER`;
- `GRANT`, `REVOKE` e `SHOW GRANTS`, inclusive `SELECT`/`INSERT`/`UPDATE`
  por coluna;
- `CREATE/DROP ROLE`, associação persistente e encadeada com detecção de ciclos,
  `SET ROLE`/`SET ROLE NONE`, `SET DEFAULT ROLE` e `CURRENT_ROLE`;
- limites compartilhados entre workers: `MAX_QUERIES_PER_HOUR`,
  `MAX_UPDATES_PER_HOUR`, `MAX_CONNECTIONS_PER_HOUR` e
  `MAX_USER_CONNECTIONS`, inclusive pela forma `GRANT USAGE ... WITH ...`,
  `MAX_STATEMENT_TIME` com cancelamento cooperativo durante scans/joins e
  `FLUSH USER_RESOURCES`;
- privilégios `SELECT`, `INSERT`, `UPDATE`, `DELETE`, `CREATE`, `DROP`,
  `ALTER`, `INDEX`, `TRIGGER`, `CREATE USER`, `SET USER` e `GRANT OPTION`;
- escopos `*.*`, `banco.*` e `banco.tabela`;
- seleção de conta por host exato, `localhost`, `%` e `_`;
- autorização do banco no handshake, em `USE` e `COM_INIT_DB`, com erros
  MariaDB 1044/1049 e preservação do banco corrente após tentativa negada;
- bloqueio antes do executor e contexto de segurança do `DEFINER` de trigger.

`authcheck` usa a libmariadb oficial e cobre 243 verificações: senha
certa/errada, usuário inexistente, persistência, tabelas `mysql`, grants,
revogação, delegação restrita aos privilégios do concedente com `GRANT
OPTION`, proteção de DML/DDL incluindo todas as tabelas de `JOIN` e
subconsultas, filtragem de metadados, grants por coluna, roles e role padrão,
limites de recursos compartilhados, cancelamento por tempo máximo, renovação restrita de senha expirada,
`TRIGGER`, `SET USER`, definer e rollback de uma trigger `AFTER` negada.
`make tlscheck` gera certificados efêmeros e comprova TLS validado por CA,
recusa em texto puro para uma conta `REQUIRE SSL`, certificado de cliente por
`SUBJECT`/`ISSUER` e seleção exata por `CIPHER`.

TLS é habilitado com `-C certificado.pem -K chave.pem`; `-A ca.pem` é opcional
e habilita validação de certificados de cliente para `REQUIRE X509`.
O listener local é habilitado com `-S /caminho/mysql.sock` ou
`SCHIPMY_SOCKET`; no pacote ele fica ativo por padrão em
`/run/schipmyserver/schipmyserver.sock`. Contas
`IDENTIFIED VIA unix_socket` são autenticadas pelo usuário efetivo obtido via
`SO_PEERCRED`; a forma `IDENTIFIED VIA unix_socket AS 'usuario_do_SO'` permite
mapear nomes distintos. Essa identidade não pode ser reutilizada via TCP.
O plugin `ed25519` aceita a chave pública MariaDB de 43 caracteres em
`IDENTIFIED VIA ed25519 USING '...'` e valida a assinatura de um nonce novo de
32 bytes por conexão através do plugin cliente oficial `client_ed25519`. A
forma `USING PASSWORD('...')` deriva e persiste a mesma chave pública produzida
pelo MariaDB, sem guardar a senha.

## Por que a versão anunciada é `8.0.35-schipdb`

Clientes liberam funcionalidades por número de versão e travam diante de uma
string desconhecida. Anunciar uma versão plausível é sinalização de
compatibilidade, prática que ClickHouse e TiDB também adotam. O
`@@version_comment` diz claramente que é SchipDB, e a tabela acima é a lista
honesta do que não existe. Trocar com `-v` se preferir outra.

## Limitações conhecidas

Estas são reais e importam para quem for usar, não ressalvas de estilo.

**Cada conexão prende um worker.** É o modelo de sessão do MySQL: o worker
fica na conexão enquanto o cliente a mantiver aberta. Pools de conexão (JDBC,
DBeaver, Zabbix) seguram conexões ociosas de propósito. Então `-w` é o teto de
**clientes conectados**, não de throughput — dimensione pelo pico de conexões,
não pela carga. É o mesmo problema que já apareceu no argus, onde 8 conexões
keep-alive ociosas esgotaram os 8 workers; lá a saída foi o nginx fechar a
conexão a cada requisição, o que aqui não se aplica porque o cliente é dono da
sessão. Cada worker custa poucos MB de RSS depois do copy-on-write, então
superdimensionar é barato.

O padrão atual é **151 workers** (o mesmo número do `max_connections` padrão
do MariaDB) e o limite compilado é **1024**. O pacote systemd libera 65536
descritores e 2048 tarefas para que esses workers possam nascer. Isso melhora
a capacidade operacional, mas não transforma prefork em multiplexação: cada
sessão ociosa ainda ocupa um processo. A troca para I/O multiplexado depende
de primeiro separar o estado de banco/transação/statements que hoje é próprio
de cada processo worker.

**Os contadores de `SHOW GLOBAL STATUS` são comuns ao pool.** O processo pai
cria um bloco `mmap` antes do fork e os workers atualizam `Uptime`, `Questions`,
`Connections`, `Com_select/insert/update/delete/begin/commit/rollback`,
`Threads_connected` e `Max_used_connections` com operações atômicas. O alvo
`make statusworkerscheck` mantém duas conexões presas a workers diferentes e
confere a visibilidade cruzada e a monotonicidade desses valores.

**As transações desfazem, mas não isolam.** `BEGIN`, `START TRANSACTION`,
`COMMIT`, `ROLLBACK` e `SET autocommit=0` funcionam de verdade (ver abaixo), com
três limites que precisam estar claros antes de alguém confiar neles:

- **isolamento por SERIALIZAÇÃO, desde 2026-08-20.** Enquanto uma transação
  está aberta, o `schipmyserverd` suspende as demais conexões que selecionaram
  aquele banco — inclusive as de **outros workers**, via uma palavra
  compartilhada com o PID do dono. Ninguém mais lê o não confirmado. É
  serialização por banco, não isolamento fino: transação longa segura todas as
  consultas daquele banco, e isso **não** substitui MVCC.
  A API `libschip` usada **direto**, sem o servidor, continua sem coordenação
  entre handles — quem embarca a engine é responsável por serializar.
- **sem atomicidade a queda.** O desfazer vive em memória. Se o processo morrer
  com transação aberta, o que já foi gravado fica gravado. Queda de *conexão* é
  tratada: o worker desfaz ao encerrar a sessão. `SCHIPMY_SYNC_ON_COMMIT` dá
  durabilidade do que foi **confirmado**, e não muda isto.
- **tabela com `Pt` ou `Lt` é recusada dentro da transação**, com erro
  explícito e *antes* de qualquer escrita. Cascata de deleção, religamento de
  lista e conteúdo de blob não são reversíveis por imagem de registro; meio
  desfazer seria pior que recusar. No schema do Zabbix isso deixa de fora 2 das
  207 tabelas (`images` e `history_bin`, as únicas com blob).

Quem não abre transação não paga nada por ela: o gancho testa `db->trans` antes
de qualquer outra coisa, e o caminho sem transação continua idêntico ao de
antes.

**Autenticação avançada ainda é parcial.** TLS 1.2+, `REQUIRE
SSL/X509/CIPHER/ISSUER/SUBJECT`, roles,
role padrão, grants por coluna, bloqueio, expiração e limites de recursos estão
implementados. Contas expiradas que negociam
`CLIENT_CAN_HANDLE_EXPIRED_PASSWORDS` entram numa sessão restrita até alterar a
própria senha. `unix_socket` e `ed25519` também estão implementados. No conjunto
avançado de autenticação ainda falta o plugin externo PAM.
Clientes que exigem
`caching_sha2_password` precisam de `--default-auth=mysql_native_password`. O
servidor devolve uma mensagem dizendo isso em vez de um erro de senha confuso.

## Rodando no servidor de testes

A maquina de desenvolvimento tem outras cargas e os numeros oscilam entre
rodadas. Os do README sao do `subspace` (8 nucleos, 62 GB, ocioso). Para
reproduzir:

```bash
rsync -az --exclude build/ --exclude .git/ ~/projetos/c/ root@subspace:/root/projetos-c-sync/
ssh root@subspace 'ln -sfn /root/projetos-c-sync /root/projetos/c'
ssh root@subspace 'cd /root/projetos/c && for L in libschipbase libschipjson libschiphttp libschiptree libschip; do (cd lib/$L && make release); done'
ssh root@subspace 'cd /root/projetos/c/schipmyserver && make release install && ./scripts/bench.sh 20000 5'
```

Libs vao para `/schip/lib`, cabecalhos para `/schip/include`, binario para
`/schip/bin/schipmyserverd` -- o mesmo layout da maquina local.

### Onde os bancos de teste sao criados

Todos os alvos de teste criam seus bancos sob **`/schip/smytest/`**, definido
por `SMYROOT` no Makefile. Fora da arvore do projeto de proposito: banco criado
dentro dela entra no `git add` e o commit fica gigante. `make cleandb` apaga
tudo.

Cada alvo mantem a SUA subraiz (`smytest/joinnroot`, `smytest/authroot`, ...).
Nao e' preciosismo: o catalogo de contas vive em `<raiz>/mysql/sets/*.auth`,
entao uma raiz unica faria os testes herdarem usuarios uns dos outros -- e o
`authcheck` deixaria contas ao lado dos bancos de producao.

**Cuidado com o `/schip` do subspace:** ele guarda dados de verdade, entre eles
`/schip/bench` com 58 GB da validacao de 1 bilhao de registros. Foi justamente
por isso que os testes nao usam nomes soltos em `/schip`: `bench` ja' existe
la'. Tudo fica confinado em `smytest/`.

## Estrutura

| Arquivo | Papel |
|---|---|
| `src/myproto.h/.c` | Protocolo puro: enquadramento, handshake, auth, result sets. Não conhece a SchipDB. |
| `src/myintro.h/.c` | Introspecção: `SHOW`, variáveis, `information_schema`. Não conhece a SchipDB. |
| `src/schipmyserverd.c` | `main`, pre-fork, laço de comandos. |
| `test/mytest.c` | Cliente de aceitação usando a libmariadb oficial. |

A separação entre protocolo e SQL é proposital: o protocolo é estável há 20
anos, o SQL é que vai crescer.

## Próximos marcos

Os marcos originais de `SELECT`, metadata, prepared statements, TLS, escrita e
transações estão concluídos. O trabalho restante está concentrado nas
limitações documentadas acima: isolamento/durabilidade transacional, detalhes
avançados de contas e constraints referenciais.

## Uma decisão em aberto: qual Zabbix

Há dois alvos possíveis e eles levam a projetos bem diferentes:

- **Zabbix monitorando a SchipDB** — checks `db.odbc.select[]`/`db.odbc.get[]`
  ou o template "MySQL by ODBC", que vive de `SHOW GLOBAL STATUS` e
  `SHOW GLOBAL VARIABLES`. Isto é somente leitura e o marco atual já cobre
  os contadores que o template coleta, inclusive entre workers diferentes.
- **Zabbix usando a SchipDB como backend** — aí o Zabbix server exige
  transações reais, ~170 tabelas, `JOIN` em quase toda consulta e `INSERT` de
  alto volume em `history`/`trends`. Isso não cabe no escopo somente-leitura e
  exigiria os marcos 4, 6 e um SQL bem mais completo.

Os marcos 1 a 3 servem aos dois; a bifurcação só aperta depois.
