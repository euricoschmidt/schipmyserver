# Atualização 0.5.7 — 23/09/2026

Pacote `schipmyserver_0.5.7_amd64.deb`. Fecha o ciclo aberto em 22/09 com a
auditoria de desempenho e continuado em 23/09 com a verificação de conformidade
dos **três dialetos** contra especificação e contra motores de referência reais.

A versão anterior publicada foi a 0.5.5; as 0.5.6~audit1..17 foram builds de
trabalho, nunca liberadas. Tudo o que elas carregavam está aqui.

Build limpo obrigatório: `Tsql_plan` mudou de layout (campos movidos para
depois da marca de zeragem) e isso é ABI. `libschip`, `libschipbase`,
`libschiptree` e o servidor foram reconstruídos do zero.

## 1. Desempenho

Detalhe e medições em [parecer-desempenho-2026-09-22.md](parecer-desempenho-2026-09-22.md).

| Cenário (CPU do worker por consulta) | 0.5.5 | 0.5.7 | ganho |
|---|---:|---:|---:|
| SELECT por PK, até 8 formas | 18,0 µs | 18,0 µs | — |
| SELECT por PK, **9 ou mais formas** | 202,5 µs | 24,5 µs | **8,3×** |
| 2.000 linhas × 4 colunas | 2.000 µs | 1.033 µs | 1,9× |
| 10.000 linhas × 4 colunas | 9.500 µs | 4.417 µs | 2,2× |
| 10.000 linhas, só inteiros | 6.333 µs | 1.417 µs | 4,5× |

Três causas, nenhuma arquitetural:

- **Penhasco na 9ª forma de consulta.** `SQL_PLAN_CACHE` vale 8 e cada *miss*
  pagava um `memcpy` de 3,1 MB (84,6 µs) mais um `memset` de 392 KB. A cópia
  era vestígio de quando o plano nascia na pilha; o cache passou a **adotar** o
  ponteiro. `jt[]` e `dupcols[]` saíram da faixa zerada: 392.488 → 33.832 bytes.
  Em vazão, 3.886 → 18.488 QPS com 64 formas.
- **Todo inteiro era formatado como ponto flutuante.** `Tvar_val()` mandava
  `INT`/`BIGINT`/`rec` por `%*.*Lf` — ~40% do CPU em ponto flutuante numa
  consulta *sem uma única coluna de ponto flutuante*. Agora há caminho inteiro,
  com `tvar_itoa()` verificada contra `snprintf` em 4.004.248 casos.
- **`Tbuf`.** Crescimento geométrico, sem zerar o incremento. E uma **correção
  de corrupção**: `Tbuf_delete` escrevia fora do buffer (`Tbuf_delete(b,8,5)`
  num buffer de 10 bytes ia até SIGSEGV). Suíte nova `make tbufcheck`.

O que foi investigado e **não** era o problema: `libschiptree` (0,69% do
perfil), contenção de mutex (0,52%), a lista encadeada de FK e os prepared
statements.

## 2. Conformidade MSSQL/TDS

Detalhe em [verificacao-mssql-2026-09-23.md](verificacao-mssql-2026-09-23.md).
Verificado com o `sqlcmd` real da Microsoft, não só com a suíte da casa.

O mais grave era **perda silenciosa de dado**: um `INSERT` cujo *valor* citasse
`sys.tables` era sequestrado pelo despachante de metadado, devolvia o catálogo,
dizia "1 row affected" e **não gravava a linha**. Corrigido com busca ciente de
literal (`Tds_fora_de_literal`), sem apagar o conteúdo dos literais — que os
próprios handlers precisam ler.

Também: `+` concatenava errado (`'5'+'5'` dava `10`); lote devolvia só o
primeiro result set; `CREATE DATABASE`, `sys.databases`, `USE` (Msg 911, como
especificado — conferido na documentação da Microsoft antes de implementar) e
quatro funções T-SQL. `make mssqlcheck`: **175 testes, 0 falhas**.

## 3. Conformidade PostgreSQL

Detalhe em [verificacao-postgres-2026-09-23.md](verificacao-postgres-2026-09-23.md).

- `DEFAULT ''::character varying` era **recusado** — a forma que *todo*
  `pg_dump` emite. `character` colidia com a cláusula `CHARACTER SET`; corrigido
  nas 4 cópias do parser.
- O cabeçalho de licença com `#` quebrava 17 fixtures `.sql`: `#` é comentário
  no MySQL, **não** no PostgreSQL. Convertido para `--`.
- Duas falhas de suíte que **não eram defeito de código**: o teste de FK
  auto-referenciada do `pgdumpcheck` afirmava o contrário do que o PG 17.11
  real faz, e o `ROLLBACK` de DDL virou divergência **declarada** (com
  `check_divergencia()`, que acusa se um dia passar a casar).

## 4. Conformidade MySQL/MariaDB

Detalhe em [verificacao-mysql-2026-09-23.md](verificacao-mysql-2026-09-23.md).

- **`GROUP_CONCAT` devolvia `CHAR` com o preenchimento** (`'a          ,bb'`).
  Só esse caminho não aparava; `SELECT c`, `CONCAT`, `LENGTH`, `WHERE` e o
  `GROUP_CONCAT` de VARCHAR já estavam certos. Corrigido com a mesma guarda
  `Tchar_like` do resto — VARCHAR fica de fora de propósito, ali o espaço final
  é dado.
- **Literal de texto em gatilho derrubava o comando que o dispara.** Um corpo
  com `VALUES (NEW.id, 'txt')` fazia o `INSERT` falhar com
  `ERROR 1064: FROM esperado`; com número, `NEW.v` ou `upper('ab')`, passava.
  `trg_expr_motor()` avaliava cada valor montando `SELECT <expr>` **no motor**,
  e o motor recusa item de `SELECT` sem `FROM` (quem atende `SELECT 'x'` de um
  cliente é o `srvsel.c`, que o gatilho não percorre). Agora o literal é
  resolvido no próprio avaliador — corrige e ainda poupa um parse e uma
  execução de SQL por valor, a cada linha.

`make dialetocheck`: **502/506 → 506/506 (100%), 0 divergências.**

## Suítes em 0.5.7

| suíte | resultado |
|---|---|
| `sqlcheck` | 823 verificações, 0 falhas |
| `dialetocheck` | 506/506 (100%), 0 divergem |
| `pgcheck` | 333 verificações, 0 falhas, 1 divergência declarada |
| `mssqlcheck` | 175 testes, 0 falhas |
| `tdscheck` | 16 testes, 0 falhas |
| `dmlcheck` | 118 verificações, 0 falhas |
| `coltypescheck` | 105 verificações, 0 falhas |
| `transcheck` | 43 verificações, 0 falhas |
| `triggercheck` | 29 verificações, 0 falhas |
| `joinncheck` | 27 verificações, 0 falhas |
| `tbufcheck` | 24 verificações, 0 falhas (suíte nova) |
| `scramcheck`, `metacheck`, `dumpcheck` | passam |
| `check` | falha de ambiente conhecida (`Access denied` para `teste`) |

## Implantação

Instalada no `root@subspace` sobre a 0.5.6~audit17, versão conferida por
`dpkg -l` antes de instalar. Serviço ativo, três dialetos no ar (MySQL 3316,
PostgreSQL 5416, MSSQL 1416). O Zabbix ao vivo reconectou sozinho: a rajada de
`Z3005` é a queda das conexões no restart e cessa em ~45 s — **0 erros de banco
no minuto seguinte**. As mensagens de `host not found` do agente são anteriores
ao upgrade (60 ocorrências antes das 15:37) e não têm relação com o banco.

O **`observium`** (segundo host de produção, porta 3316) **não** foi atualizado
nesta rodada — continua onde estava. Ele já ficou 24 versões atrás sem ninguém
notar; vale decidir explicitamente se sobe agora.

## Aberto

Três itens são do **motor** e atingem as três portas de uma vez:

- `IDENTITY`/`AUTO_INCREMENT` não reinicia no `DROP TABLE` (dá 3 onde o MariaDB
  real dá 1).
- `CAST(x AS CHAR(n))` ignora o comprimento; o MariaDB real trunca.
- Coluna de expressão sintetizada é sempre declarada com 255
  (`sql_cb_synth()`), o que impede declarar a largura real no TDS — ver a nota
  no `tdswire.c`.

Por dialeto: `sp_executesql` ausente (necessário para o SqlClient do .NET) e
sequestro de metadado por **nome de coluna** no MSSQL; `= ANY(subconsulta)` e
literal `DATE '...'` no PostgreSQL (recusas honestas); as 2 falhas conhecidas do
`observiumquerycheck` no MySQL.

Dois achados **novos**, da validação do pacote instalado (não do build local),
ambos confirmados como independentes das correções desta versão:

- **`INSERT INTO t VALUES (...)` sem lista de colunas no corpo de um gatilho é
  recusado** com `ERROR 1064: INSERT da trigger invalido`. Não depende do valor:
  falha igual com `123` e com `'txt'`. Com lista explícita
  (`INSERT INTO t (a,b) VALUES (...)`) funciona. O MariaDB real aceita as duas
  formas. É limitação anterior, do parser de `INSERT` do interpretador de
  gatilho — foi o que mascarou a verificação e quase me fez concluir que a
  correção do literal não tinha pegado.
- **`GROUP_CONCAT` aninhado dentro de outra função é recusado** —
  `UPPER(GROUP_CONCAT(c))` e `CONCAT('[',GROUP_CONCAT(c),']')` dão
  `expressao esperada: 'GROUP_CONCAT'`. É específico dele: `CONCAT('[',COUNT(*),']')`
  funciona, então agregado aninhado em geral está certo.

Fora de escopo, anotado: a tabela `changelog` do Zabbix está vazia (0 linhas).
Verificado que **não** é o defeito do gatilho — os gatilhos dela não usam
literal de texto.
