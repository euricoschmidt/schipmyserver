> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# SchipMyServer 0.5.15

Release de 29/09/2026, **gerada e validada localmente; ainda não instalada**.
Pacotes em `public/`: `schipmyserver_0.5.15_amd64.deb` (autocontido, SHA-256
iniciado por `406d6f9d9362bcb5`), `libschip_0.5.15` (`07a0ad9b61beaa0c`) e
`libschip-base_0.5.15` (`b3f1df8f4aea3980`); ABI 3, sem mudança de struct pública.

Validação feita: suítes locais (38 rodadas, incluindo as de concorrência, `pgcheck`,
`tdscheck`) e os 11 testes novos contra o **binário extraído do pacote**;
comparação de espaço final conferida em MariaDB 11.8 e PostgreSQL 17.11 reais.
**Antes de instalar**: `dpkg -l` nos três servidores, backup frio, diferencial
do MariaDB no subspace, diferencial do GLPI no lab e `CHECK TABLE` depois.

## O que a 0.5.15 corrige (sobre a 0.5.14)

- **`EXISTS`/`NOT EXISTS` correlato** por uma igualdade de inteiro ou `VARCHAR`
  vira semi-junção (conjunto calculado uma vez): 1,6–21 s → 2–45 ms em
  5.000 × 20.000 linhas. Ver `sql_sub_semijoin`; teste `test/semijoin_check.sh` (37 consultas comparadas
  com a forma por linha).
- **`IN (SELECT ...)` com valores negativos** deixava de materializar o conjunto
  (leitor de inteiros sem sinal); agora materializa.
- **Banco recriado** (`DROP` + `CREATE DATABASE` por outra conexão): o worker
  que já tinha o banco aberto seguia com o handle velho e respondia "tabela não
  encontrada" logo após um `CREATE TABLE`. Agora compara a identidade do
  diretório (inode + data de criação) e recarrega.
- **`DROP DATABASE` com outra conexão do mesmo worker usando o banco** soltava o
  bloqueio e deixava ponteiros pendentes; agora recusa ("in use").
- **`COM_STMT_CLOSE`/`RESET`** ficavam estacionados atrás de transação alheia e o
  1205 caía no comando seguinte; agora não esperam.
- **Leitura por tabela em statement preparado (MySQL) e protocolo estendido
  (PostgreSQL)**, antes só valia para consulta simples. `make leituraprepcheck`.
- Testes vencidos atualizados (o motor está certo, o teste esperava o
  comportamento antigo): ambiguidade de coluna (1052, como o MariaDB),
  `DECIMAL(21,4)`, função embutida em corpo de rotina, `UNIQUE` composto com
  nulo usando o índice.

- **Espaço final em `VARCHAR`/`TEXT` segue o protocolo da conexão**, em toda
  comparação (`WHERE` com e sem índice, `IN`, `JOIN`, `EXISTS`, `GROUP BY`,
  `DISTINCT`): MySQL e MSSQL ignoram o espaço final (PAD SPACE, `'a' = 'a '`);
  PostgreSQL compara exato. `CHAR(n)` ignora o preenchimento nos dois e
  `VARBINARY` é exato nos dois. Antes o `WHERE` por índice era exato em qualquer
  porta e, no PostgreSQL, `WHERE`/`JOIN`/`IN` sem índice ignoravam o espaço:
  o mesmo `WHERE` respondia diferente conforme houvesse índice. Conferido contra
  **MariaDB 11.8 (as duas collations) e PostgreSQL 17.11 reais**: 14 casos,
  todos iguais. Teste: `test/pad_space_check.sh`. **A porta PostgreSQL passa a
  se comportar como o PostgreSQL real** (deixa de casar valores com espaço
  sobrando).

## Decisões em aberto

- **`UNIQUE` em `VARCHAR` compara bytes exatos nos dois protocolos:** no MySQL
  `'a'` e `'a '` coexistem numa coluna `UNIQUE` (o MariaDB recusaria) e a busca
  por `'a'` devolve os dois. Corrigir exige mudar o formato das chaves
  (reindexar as bases existentes) ou sondar a árvore durante a gravação.
- **Funções de texto** (`LEFT`, `CONCAT`) ainda param no NUL: exige mudar uma
  struct pública (ABI).
- **Conexão presa ao worker que a aceitou** e **escritor esperando leitura longa
  da mesma tabela**.
- **Cache de plano com mais de um literal** foi tentado e **descartado**: sem
  ganho mensurável (70,0 contra 68,8 µs; 137,5 contra 134,4 µs em tabela de 40
  colunas).
- `glpi_standard` do lab sumiu em 29/09 às 10:08 (cópia no backup da 0.5.13).

## Testes novos

`pad_space_check.sh`, `semijoin_check.sh` e `make leituraprepcheck`
(`leitura_prep.c`); os da 0.5.14 seguem valendo.
