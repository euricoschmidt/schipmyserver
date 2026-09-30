> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Verificação do dialeto PostgreSQL — 2026-09-23

> **Entregue na 0.5.7** (23/09/2026). As versões `0.5.6~auditN` citadas
> abaixo foram builds de trabalho e nunca foram liberadas; tudo o que elas
> carregavam está no pacote `schipmyserver_0.5.7_amd64.deb`. Ver
> [atualizacao-0.5.7.md](atualizacao-0.5.7.md).

Mesmo método da verificação do MSSQL: cliente real (`psql`/`pg_dump` 17.11) e
comparação com o **PostgreSQL 17 real** instalado no `root@subspace`, em vez de
confiar só na suíte da casa. Especificação consultada antes de alterar código.

## Linha de base

| suíte | resultado inicial |
|---|---|
| `pgcheck` | 333 verificações, 1 falha (pré-existente, documentada) |
| `lotecheck` | ok |
| `dadocheck` | **FALHA** |
| `pgdumpcheck` | **8 falhas** (o registro histórico dizia 2) |

## 1. Duas suítes PG estavam quebradas por um cabeçalho de licença

`dadocheck` e `pgdumpcheck` falhavam desde o commit `9d5db68`
(*"legal: adota licença comercial proprietária"*), que prefixou um cabeçalho de
12 linhas começando por `#` em **17 fixtures `.sql`**.

`#` é comentário de linha **no MySQL**, mas **não no PostgreSQL** — lá é `--`.
As fixtures alimentadas ao `psql` (`test/pgdump.sql`, `test/dado_pg.sql`) eram
rejeitadas logo na primeira linha, e tudo depois falhava em cascata.

**Não era defeito do servidor**: ele está certo em recusar `#`. O defeito era
do fixture.

Corrigido trocando `#` por `--` no bloco de cabeçalho dos 17 arquivos. `--` é
comentário nos dois dialetos, então a mesma armadilha não volta se alguma
fixture de MySQL for um dia usada no PostgreSQL.

`dadocheck` voltou a passar. `pgdumpcheck` caiu de 8 falhas para as **2
pré-existentes e documentadas** (FK auto-referenciada — ver
`falhas_preexistentes_suites_2026_09_13`).

## 2. Defeito real: `DEFAULT ''::character varying` era recusado

Com o fixture consertado, sobrou um defeito de dialeto de verdade:

```
psql:test/pgdump.sql:270: ERROR:  SET esperado apos CHARACTER
psql:test/pgdump.sql:284: ERROR:  tabela nao encontrada: 'largo'
```

O `CREATE TABLE` inteiro era recusado, a tabela não nascia, e todo o `COPY`
seguinte falhava.

**Isolamento.** Mapeei forma por forma antes de tocar no código:

| forma | antes |
|---|---|
| `CREATE TABLE t(a character varying(10))` | ok |
| `SELECT ''::character varying` | ok |
| `DEFAULT ''::varchar` | ok |
| `DEFAULT ''::text` | ok |
| `DEFAULT ''::bit varying` | ok |
| `DEFAULT 0::double precision` | ok |
| `DEFAULT now()::timestamp without time zone` | ok |
| **`DEFAULT ''::character varying`** | **ERRO** |
| **`DEFAULT ''::character varying(20)`** | **ERRO** |

Ou seja: **só `character varying`**. A causa é colisão de palavra — `character`
é também o início da cláusula `CHARACTER SET` do MySQL, e o leitor de atributo
de coluna exigia a palavra `SET` em seguida. Os outros tipos de duas palavras
não colidem porque a primeira palavra deles não é cláusula de coluna.

**Correção.** Nos 4 pontos do parser de schema que leem `CHARACTER SET`, uma
guarda: se a palavra seguinte a `character` for `varying`, é **tipo**, não
cláusula — consome e segue. Mínima e dirigida à evidência.

Por que importa: `character varying` é a grafia padrão SQL de `varchar`, e o
`pg_dump` emite `DEFAULT ''::character varying` em **toda** coluna varchar com
default. Confirmado gerando um dump com o `pg_dump` 17.11 real:

```sql
a character varying(64) DEFAULT ''::character varying NOT NULL,
b character varying(64) DEFAULT 'x'::character varying NOT NULL
```

Esse dump real agora restaura no schipmyserver **sem nenhum erro**, com os
dados corretos (`1||x`, `2||x`) e com o `DEFAULT` funcionando num `INSERT`
posterior.

## Validação

`pgdumpcheck` passou a importar **sem nenhum erro** (18 verificações ok, as 2
falhas restantes são as pré-existentes de FK auto-referenciada). Demais suítes
na linha de base: `sqlcheck` 823/0, `dmlcheck` 118/0, `joinncheck` 27/0,
`mssqlcheck` 175/0, `dadocheck`/`lotecheck`/`tdscheck`/`dialetocheck`/
`metacheck`/`dumpcheck` ok; `pgcheck` 333/1 e `observiumquerycheck` 174/2 nas
conhecidas.

Produção no `subspace` (`0.5.6~audit16`): Zabbix gravando ao vivo sobre o
protocolo PG (223 linhas em 90 s, 412 hosts), REDCap/GLPI/WordPress corretos.

## 3. As três suítes de referência: `jdbccheck`, `pgdialetocheck`, `fuzzcheck`

Estas comparam contra o **PostgreSQL 17.11 e o MariaDB 11.8.6 reais**. Não
havia PostgreSQL local (só o pacote cliente; `initdb` ausente), então as
referências foram alcançadas por túnel SSH para o `subspace`, onde os dois
motores já rodam.

| suíte | resultado |
|---|---|
| `jdbccheck` (driver pgjdbc real) | **28 verificações, 0 falhas** |
| `pgdialetocheck` (espelho contra PG real) | **530 de 532 aceitos (99%), 0 divergem** |
| `fuzzcheck` (diferencial contra PG + MariaDB) | 383 comparações, **0 recusadas**, 25 diferenças — **todas de collation** |

### `pgdialetocheck`: 0 divergem

Nada responde **diferente** do PostgreSQL real. As 2 construções que faltam são
recusas honestas, não respostas erradas:

- `= ANY(subconsulta)` → `funcao desconhecida: 'any'`
- literal `DATE '...'` → `campo sem tabela em SELECT sem FROM: 'date'`

(`= ANY` já constava como lacuna conhecida desta suíte.)

### `fuzzcheck`: as 25 diferenças são a collation, e isso foi provado

O relatório traz **2 marcadas `DIVERGE`** (que o tudo indica ser dado errado) e
**23 marcadas `ORDEM`**. Investiguei as duas classes:

**As 23 `ORDEM`** são só sequência. Exemplo do caso 7, conferido linha a linha:
5040 linhas dos dois lados e, ordenando ambos os conjuntos à parte, **diff
vazio** — as mesmas linhas, em ordem diferente.

**As 2 `DIVERGE`** são a *mesma* consulta, contada uma vez por referência:

```sql
SELECT a.s, a.s, a.d FROM fz_a a WHERE a.s NOT LIKE 'a%' ORDER BY 1, a.id LIMIT 10
```

Linhas 1–7 idênticas; 8–10 divergem: `Delta19/Delta27/Delta3` no schipmyserver
contra `beta1/beta17/beta25` na referência. Não é dado errado — é o **`LIMIT`
cortando em ponto diferente** porque a ordem difere. O classificador do
`fuzzdiff.py` separa `ORDEM` de `DIVERGE` por `sorted(a) == sorted(b)`, e com
`LIMIT` essa heurística não alcança: o conjunto de linhas realmente muda.

**Prova de que é a collation, não defeito.** A base de referência é
`pt_BR.UTF-8`; o schipmyserver usa collation binária (`utf8mb4_bin`), escolha
declarada do projeto. Rodando a mesma consulta no **PostgreSQL 17 real** com
`ORDER BY a.s COLLATE "C"`:

```
53
Delta19
Delta27
Delta3
```

Exatamente o que o schipmyserver devolve. Ou seja: a ordenação do
schipmyserver é **idêntica à do PostgreSQL sob `COLLATE "C"`** — ela está
certa, apenas sob outra collation.

**Veredito do diferencial: nenhum defeito de dado.** 383 comparações, 0
consultas recusadas, e as 25 diferenças todas explicadas pela escolha de
collation.

**Remédio sugerido para o ruído:** criar a base de referência do fuzzer com
`LC_COLLATE=C`, para que a comparação seja entre iguais. Hoje toda
`ORDER BY` sobre texto é falso positivo em potencial, e um defeito de verdade
ficaria escondido no meio delas. Não alterei a base `dialeto` do `subspace`
porque é compartilhada.

## 4. As duas falhas pré-existentes — resolvidas, e nenhuma era defeito novo

### 4.1 `pgdumpcheck`: o **teste** estava errado

As duas verificações do `arvore` afirmavam que *"FK para a PRÓPRIA tabela **não**
é imposta"* e que o órfão entrava. Conferi a mesma sequência contra o
**PostgreSQL 17.11 real**:

```
INSERT INTO arvore_t (id,parent,nome) VALUES (2,1,'filho');   -> entra
INSERT INTO arvore_t (id,parent,nome) VALUES (3,99,'orfao');
ERRO:  inserção ou atualização viola restrição de chave estrangeira
DETALHE: Chave (parent)=(99) não está presente na tabela "arvore_t".
```

O PostgreSQL **impõe**. O schipmyserver faz exatamente o mesmo — recusa o
órfão e a linha não entra. Era o **teste** que estava para trás, escrito
quando a FK ainda não era implementada de verdade nas três camadas.

As duas verificações passaram a afirmar a semântica do PostgreSQL.
`pgdumpcheck`: **20 verificações, 0 falhas**.

> Armadilha em que eu mesmo caí: pus o comentário explicativo **dentro** da
> receita do `make`. O `#` corta a continuação `\` e as 4 verificações
> seguintes deixaram de rodar **em silêncio** (20 → 16), além de deixar o
> servidor de teste órfão segurando as portas — o que na execução seguinte
> virou um `rotina ja' existe` que parecia defeito novo. O comentário foi para
> fora da receita, com o aviso registrado ali.

### 4.2 `pgcheck`: divergência de arquitetura, agora declarada

`BEGIN; CREATE TABLE ...; ROLLBACK` deixa a tabela de pé (vazia: os **dados**
voltam, a **estrutura** não). Medi: vale para **qualquer** `CREATE TABLE` em
transação, não só no slot reciclado do caso de teste.

Não é descuido. `Tdb_trans_checkpoint()` confirma o que a transação gravou
**antes** de cada DDL, de propósito — sem isso o `ROLLBACK` restaurava
registros de catálogo com o layout antigo sobre a tabela já reconstruída e o
banco inteiro deixava de abrir (o comentário da função em `dbschip.c` narra o
caso). Tornar o catálogo transacional como o do PostgreSQL é trabalho de
arquitetura, não ajuste de teste.

A verificação passou a ser uma **divergência declarada**, com um mecanismo
novo em `pgtest.c` (`check_divergencia()`, no espírito do `t_divergencia()`
do `dialetocheck`): não derruba a suíte, mas **acusa sozinha** se o
comportamento um dia passar a casar com o PostgreSQL — assim o registro não
apodrece nem esconde um conserto futuro.

`pgcheck`: **333 verificações, 0 falhas, 1 divergência declarada**.

> Nenhuma das duas exigiu mudar código de servidor: só `Makefile` e
> `test/pgtest.c`. A `0.5.6~audit16` em produção já roda o código certo.

## Estado final das suítes PostgreSQL

| suíte | resultado |
|---|---|
| `pgcheck` | 333 verificações, 0 falhas, 1 divergência declarada |
| `pgdumpcheck` | 20 verificações, 0 falhas |
| `pgdialetocheck` | 530/532 (99%), **0 divergem** |
| `jdbccheck` | 28 verificações, 0 falhas |
| `dadocheck`, `lotecheck` | ok |
| `fuzzcheck` | 383 comparações, 0 recusadas, 0 defeito de dado |

## Aberto

- Lacunas honestas do dialeto, recusadas com erro (não respostas erradas):
  `= ANY(subconsulta)` e o literal `DATE '...'`.
- DDL não é transacional — divergência declarada, item de arquitetura.
- Ruído de collation no `fuzzcheck`: criar a base de referência com
  `LC_COLLATE=C` para a comparação ser entre iguais.
