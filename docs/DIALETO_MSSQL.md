<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Dialeto MSSQL (T-SQL) e Protocolo TDS 7.4 — Decisões de Arquitetura

**Introdução em 2026-09-17:** protocolo TDS/T-SQL incorporado na versão 0.5.0.

**FKs na 0.5.5 (21/09/2026):** MSSQL usa o mesmo motor de listas agrupadas de
MySQL/PostgreSQL: até dois arquivos por tabela, slots fixos de 16 bytes e
gerações no cabeçalho, sem `.ready`. Os dois pacotes instalados passaram em
16 testes TDS, 107 T-SQL e 29 de FKs por servidor, incluindo JOIN, CASCADE,
SET NULL, rollback e alteração de constraints. A cobertura não é garantia
de compatibilidade total com SQL Server. Ver [atualizacao-0.5.5.md](atualizacao-0.5.5.md).

Clientes validados: ferramentas e bibliotecas compatíveis com Microsoft SQL Server (`sqlcmd`, Azure Data Studio, DBeaver com driver MSSQL, conexões JDBC/ODBC e aplicações T-SQL) conectam na porta padrão **1416** via protocolo **TDS 7.4**. O servidor opera simultaneamente atendendo conexões MySQL (porta 3316) e PostgreSQL (porta 5416) sobre o mesmo motor **SchipDB** e o mesmo catálogo unificado de contas (`myauth`).

```bash
# Iniciar daemon com suporte simultâneo aos 3 protocolos
schipmyserverd -p 3316 -P 5416 -M 1416 -d meubanco

# Conexão via sqlcmd ou cliente TDS
sqlcmd -S 127.0.0.1,1416 -U root -P segredo -d meubanco -Q "SELECT TOP 5 [id], [nome] FROM [dbo].[itens]"

# Baterias de teste automatizadas
make mssqlcheck   # 107 verificações exaustivas do dialeto T-SQL em 11 famílias
make tdscheck     # 16 verificações de conexão, handshake e protocolo TDS 7.4
```

---

## 1. Arquitetura do Protocolo TDS 7.4

A implementação do protocolo TDS (Tabular Data Stream 7.4) segue o mesmo padrão desacoplado e zero-alloc dos protocolos MySQL e PostgreSQL do `schipmyserverd`:

```
                       ┌─────────────────────────┐
                       │  Clientes SQL (TDS 7.4) │
                       └────────────┬────────────┘
                                    │ (Porta 1416)
                                    ▼
                       ┌─────────────────────────┐
                       │   Tds_wire (tdswire.c)  │
                       │   Tds_proto (tdsproto.c)│
                       └────────────┬────────────┘
                                    │
       ┌────────────────────────────┼───────────────────────────┐
       ▼                            ▼                           ▼
┌──────────────┐             ┌──────────────┐            ┌──────────────┐
│  Normalizador│             │ Autenticação │            │  Emulador de │
│    T-SQL     │             │    myauth    │            │   Catálogo   │
│ (tdswire.c)  │             │  (myauth.c)  │            │ (tdsmeta.c)  │
└──────┬───────┘             └──────┬───────┘            └──────┬───────┘
       │                            │                           │
       └────────────────────────────┼───────────────────────────┘
                                    ▼
                       ┌─────────────────────────┐
                       │  Srv_wire Abstraction   │
                       └────────────┬────────────┘
                                    ▼
                       ┌─────────────────────────┐
                       │  SchipDB Storage Engine │
                       └─────────────────────────┘
```

### Arquivos de Implementação:
1. **`src/tdsproto.h`:** Definições dos tipos de pacotes TDS (`TDS_PKT_SQL_BATCH`, `TDS_PKT_RPC`, `TDS_PKT_PRELOGIN`, `TDS_PKT_LOGIN7`, `TDS_PKT_TABULAR`), tokens de fluxo (`TDS_TOK_COLMETADATA`, `TDS_TOK_ROW`, `TDS_TOK_DONE`, `TDS_TOK_ERROR`, `TDS_TOK_ENVCHANGE`, `TDS_TOK_LOGINACK`) e tipos de dados TDS.
2. **`src/tdsproto.c`:** Parser e encoder do fluxo TDS. Implementa o leitor de mensagens assíncrono `Tds_msg_read_step` orientado ao pool epoll do worker, codificação e decodificação UTF-16LE ↔ UTF-8, desofuscação de senhas do Login7 (inversão de nibbles com XOR `0xA5`) e construtores de resposta de controle (`LOGINACK`, `ENVCHANGE`, `DONE`, `ERROR`).
3. **`src/tdswire.c`:** Interface de transporte `Srv_wire` (`conn_init`, `conn_free`, `result_start`, `result_row`, `result_end`, `result_more`, `send_ok`, `send_err`), despacho de pacotes SQL batch / RPC e pipeline de normalização sintática de T-SQL.
4. **`src/tdsmeta.c`:** Provedores de metadados do SQL Server 2022 (`@@VERSION`, `SERVERPROPERTY`, `DB_NAME()`, `@@TRANCOUNT`, `@@SPID`, `@@OPTIONS`) e emulação de tabelas de sistema (`sys.tables`, `sys.columns`, `sys.databases`, `sys.types`, `sys.schemas`, `INFORMATION_SCHEMA.TABLES`, `INFORMATION_SCHEMA.COLUMNS`).

---

## 2. Normalização do Dialeto T-SQL

A transformação de consultas T-SQL para a representação interna da SchipDB é executada em `Tds_sql_normalize` em uma única passagem rápida sobre a string, com alocação zero:

### 2.1 Identificadores e Delimitadores
- **Colchetes `[...]`:** São os delimitadores canônicos do T-SQL. São substituídos por crases (`` `...` ``) ou identificadores padrão, com normalização para minúsculas para garantir case-insensitivity em tabelas físicas no sistema de arquivos Linux (ex: `[ITENS]` -> `itens`).
- **Prefixos de esquema `[dbo].` e `dbo.`:** O esquema padrão do SQL Server é `dbo`. Como as tabelas na SchipDB pertencem diretamente ao catálogo da base de dados ativa, prefixos `[dbo].` e `dbo.` são removidos transparentemente antes do envio ao motor SQL.

### 2.2 Literais e Strings Unicode
- **Literais `N'...'`:** Em T-SQL, o prefixo `N` indica strings Unicode (UCS-2/NVARCHAR). O normalizador valida a fronteira de palavra e remove o prefixo `N` preservando o literal em UTF-8.
- **Escape de aspas simples `''`:** Mantido e aceito nativamente em todo o pipeline.

### 2.3 Cláusula TOP
- No T-SQL, a limitação de linhas é feita com `SELECT TOP <n>` ou `SELECT TOP (<n>)` no início da projeção.
- O normalizador detecta a cláusula `TOP`, extrai a quantidade e a anexa como `LIMIT <n>` ao final da instrução SQL, preservando cláusulas `ORDER BY`, `WHERE` e `GROUP BY`.

### 2.4 DDL T-SQL e Índices
- **`IDENTITY` e `IDENTITY(seed, incr)`**: Normalizado transparentemente para `AUTO_INCREMENT`, gerando chaves auto-incrementais no padrão da SchipDB sem necessidade de alterar scripts de criação de tabelas.
- **`CLUSTERED` e `NONCLUSTERED`**: Palavras-chave decorativas de índices do SQL Server são suprimidas na normalização (`CREATE [NON]CLUSTERED INDEX` -> `CREATE INDEX`), mantendo compatibilidade direta com ferramentas de migração.

### 2.5 Funções Escalares
- `LEN(str)` -> convertida para `length(str)`.
- `ISNULL(val, default)` -> convertida para `ifnull(val, default)`.
- `GETDATE()` -> convertida para `now()`.
- `GETUTCDATE()` -> convertida para `utc_timestamp()`.
- `CHARINDEX(needle, haystack)` -> convertida para `locate(needle, haystack)`.
- `IIF(cond, true_val, false_val)` -> convertida para `if(cond, true_val, false_val)`.
- `LEFT(str, n)` e `RIGHT(str, n)` -> suportadas nativamente pelo motor.

### 2.6 Comandos de Sessão (SET)
Drivers e conectores MSSQL disparam diversos comandos de configuração no handshake e durante a sessão. O servidor reconhece e responde com sucesso sem intervenção desnecessária:
- `SET NOCOUNT ON / OFF`
- `SET QUOTED_IDENTIFIER ON / OFF`
- `SET ANSI_NULLS ON / OFF`
- `SET ANSI_PADDING ON / OFF`
- `SET ANSI_WARNINGS ON / OFF`
- `SET CONCAT_NULL_YIELDS_NULL ON / OFF`
- `SET ARITHABORT ON / OFF`
- `SET NUMERIC_ROUNDABORT OFF`
- `SET TRANSACTION ISOLATION LEVEL ...`
- `SET LOCK_TIMEOUT ...`
- `SET TEXTSIZE ...`
- `SET LANGUAGE ...`
- `SET DATEFORMAT ...`
- `SET IDENTITY_INSERT ... ON / OFF`

### 2.7 Gerenciamento de Transações T-SQL
- Comandos transacionais `BEGIN TRAN`, `BEGIN TRANSACTION`, `COMMIT`, `COMMIT TRANSACTION`, `ROLLBACK` e `ROLLBACK TRANSACTION` são interceptados em `Tds_exec_query` e despachados diretamente ao subsistema de transações do servidor (`Srv_mysql_trans`).
- A variável de sistema `@@TRANCOUNT` reflete com exatidão o estado de transação da conexão (0 fora de transação, 1 dentro de bloco transacional).

---

## 3. Catálogos e Metadados do Sistema

Ferramentas gráficas (DBeaver, SSMS, Azure Data Studio) e ORMs inspecionam tabelas e colunas através de visões em `sys.*` e `INFORMATION_SCHEMA.*`. Consultas que tocam essas entidades são interceptadas por `Tds_meta_query` e respondidas em formato tabular padrão TDS:

| Tabela / Visão | Função / Colunas Atendidas |
|---|---|
| `sys.tables` | Lista tabelas do usuário (`name`, `object_id`, `schema_id`, `type`, `type_desc`). |
| `sys.columns` | Lista colunas, IDs e tipos de cada tabela (`name`, `object_id`, `column_id`, `system_type_id`, `max_length`, `is_nullable`). |
| `sys.databases` | Lista bancos de dados conhecidos (`name`, `database_id`, `create_date`). |
| `sys.types` | Mapeamento de tipos T-SQL (`int`, `bigint`, `smallint`, `tinyint`, `float`, `nvarchar`, `varchar`, `bit`, `varbinary`). |
| `sys.schemas` | Lista esquemas (`dbo`, `sys`, `INFORMATION_SCHEMA`). |
| `INFORMATION_SCHEMA.TABLES` | Compatibilidade padrão ANSI/ISO (`TABLE_CATALOG`, `TABLE_SCHEMA`, `TABLE_NAME`, `TABLE_TYPE`). |
| `INFORMATION_SCHEMA.COLUMNS` | Metadados de colunas (`TABLE_NAME`, `COLUMN_NAME`, `DATA_TYPE`, `IS_NULLABLE`). |

---

## 4. Autenticação e Resolução de Banco de Dados

- **Autenticação compartilhada:** O TDS 7.4 utiliza o catálogo de contas `myauth` já existente. Contas com hash em `account_auth_string.auth` têm a senha em claro desofuscada comparada transparentemente via SHA1.
- **Contas sem senha:** Contas com hash zerado (como a conta padrão `root` em instalações recém-configuradas) são aceitas quando o cliente envia senha em branco.
- **Banco padrão:** Quando o cliente não especifica banco de dados no Login7 (ou solicita `master`/`tempdb`), a conexão herda automaticamente a base configurada via `-d <banco>` ou `SCHIPMY_DATABASE` (ex: `mysql`).

---

## 5. Suítes de Validação Automatizadas

A conformidade do dialeto e do protocolo TDS 7.4 é coberta por duas suítes automatizadas:

1. **`make tdscheck` (`test/tdstest.c`):**
   - 16 verificações de baixo nível do protocolo: connect TCP, Pre-Login, Pre-Login response, Login7 com senha incorreta (erro 18456), Login7 autenticado, escalares e comandos DML básicos.
2. **`make mssqlcheck` (`test/mssqldialeto.c`):**
   - 107 verificações exaustivas distribuídas em 11 famílias de teste:
     1. Delimitadores e Identificadores T-SQL
     2. Literais e Tipos T-SQL
     3. Funções de String e Expressões
     4. Funções Condicionais e Matemáticas
     5. Funções de Sistema e Escalares MSSQL
     6. Comandos de Sessão e Configuração (SET)
     7. Cláusula TOP e Filtros de Consulta
     8. Agregação e Joins
     9. DDL e DML Completo T-SQL
     10. Transações T-SQL (BEGIN TRAN, COMMIT, ROLLBACK, @@TRANCOUNT)
     11. Catálogos e Metadados do Sistema T-SQL

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*
