> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Varredura diferencial contra MariaDB 11.8 e PostgreSQL 17 (2026-09-15)

Objetivo: achar, antes dos clientes, os defeitos do schipmyserver nas aplicações
que já estão em produção (Zabbix, GLPI, WordPress, Drupal, Observium),
comparando com os motores reais — e não esperar o próximo alerta.

## Método

1. **Mesmas bases nos dois lados** (subspace, `/root/cmp`): cópia de cada base
   no MariaDB/PostgreSQL real (`ref_*`) e no schipmyserver (`cmp_*`). Observium
   de produção por dump só de leitura; Zabbix com o esquema oficial via `pg_dump`
   real e os dados num único fluxo COPY entregue aos dois lados; Drupal por um
   copiador que lê pelo protocolo e grava por COPY com escape completo.
2. **SQL real das aplicações** capturado com `SCHIPMY_CORPUS` (0.4.62): Zabbix
   server em funcionamento, CLIs das aplicações (`wp`, `drush`, console do GLPI)
   e navegação pública. Sem login: a criação de usuário de teste nas aplicações
   foi negada pela permissão e aguarda decisão.
3. **Reprodução comparada** (`difrep.py`): cada forma de consulta roda nos dois
   lados; leitura compara linhas e valores, escrita compara linhas afetadas e o
   estado da tabela dentro de transação desfeita.

Primeira rodada: 794 formas, ~20 mil instruções capturadas. Boa parte dos
achados apareceu já na montagem das bases (backup/restauração).

## Achados

| # | gravidade | onde | achado | estado |
|---|---|---|---|---|
| 1 | alta (backup/migracao) | pg_dump zabbix_pg | aborta: `unrecognized table OID 8` | CORRIGIDO 0.4.66 (gatilhos saiam fora da ordem de tabela; `make backupcheck`) |
| 2 | alta (backup/migracao) | pg_dump drupal_pg | COPY watchdog: coluna `link` sem aspas lida como palavra-chave (`expressao esperada: 'link'`) | CORRIGIDO 0.4.66 (LINK virou palavra-chave so' entre duas tabelas) |
| 3 | baixa | PROCESSLIST | conexao PG ociosa aparece como `Query` com a ultima instrucao (nao `Sleep`) | aberto |
| 4 | alta (migracao de volta) | SHOW CREATE TABLE / mysqldump | indices saem `USING schip32`/`schip64`; MariaDB recusa (1064) todo dump feito pelo schipmyserver | CORRIGIDO 0.4.66 (indice que herda o modelo sai sem `USING`) |
| 5 | alta (migracao/fidelidade) | SHOW CREATE TABLE | `varbinary(4)` do Observium sai `longblob`; indice nele e' recusado pelo MariaDB (1071) | CORRIGIDO 0.4.66 (`varbinary(n)`, `blob`, `mediumblob` e `longblob` distintos) |
| 6 | alta (backup) | COPY ... TO STDOUT (pg_dump) | `bytea` sai em binario cru, nao escapado; PostgreSQL recusa ("0x89 invalido para UTF8") — `images` do Zabbix nao restaura | CORRIGIDO 0.4.64 (`\\x<hex>` como o PG; `make dadocheck`) |
| 7 | media (restauracao) | CREATE TRIGGER no formato do pg_dump real | `... EXECUTE FUNCTION public.changelog_x();` recusado ("CREATE TRIGGER invalido"): 65 gatilhos do Zabbix | CORRIGIDO 0.4.66 (`ON public.t`, `EXECUTE FUNCTION public.fn()` e as rotinas no dump) |
| 8 | alta (escrita valida recusada) | FK sob concorrencia | COPY/INSERT valido falha intermitente com `failed to verify FOREIGN KEY` (1/20) enquanto outra conexao le | CORRIGIDO 0.4.64 (causa em 8b; copyrep 0/60 no subspace) |
| 7b | (detalhe do 7) | CREATE TRIGGER | `ON public.tabela` recusado; `EXECUTE FUNCTION public.fn()` nao acha a funcao | CORRIGIDO 0.4.66 |
| 9 | media (ferramentas) | pg_proc | `select proname from pg_proc` devolve 5 colunas fixas, ignora a projecao | aberto |
| 10 | media | funcoes PG | `encode(bytea,'hex')` desconhecida (e provavelmente `decode`) | aberto |
| 6b | (impacto do 6) | COPY TO de bytea | imagens do Zabbix (979.902 bytes) viram 1.496 bytes na copia: backup por pg_dump TRUNCA binarios | aberto |
| 11 | media | funcoes PG | `length(bytea)` conta errado (1122 p/ 1496 bytes); `octet_length` desconhecida | aberto |
| 12 | CRITICA (corrupcao silenciosa) | literal bytea na porta PG | `'\x000189504e47'::bytea` grava o TEXTO `\x0001...` (14 bytes) em vez de 6 bytes; afeta psycopg2, pg_escape_bytea do PHP, pg_dump --inserts (bind do PDO ja' corrigido em 0.4.6) | CORRIGIDO 0.4.64 (`make dadocheck`) |
| 12b | alta (corrupcao) | COPY FROM de bytea | formato escape octal (`\000\001\211`) vira texto `000001211`; so' o hex `\\x..` funciona | CORRIGIDO 0.4.64 (escapes do COPY texto; NUL recusado como o PG) |
| 13 | media | COPY TO | `COPY tabela TO STDOUT` sem lista de colunas: "comando nao reconhecido" (psql \copy e ferramentas usam) | CORRIGIDO 0.4.66 (e CSV/binario recusados em vez de sair como texto) |
| 14 | ALTA (dado diferente em silencio) | string E'...' na porta PG | escapes nao processados: `E'a\tb'` grava `\t` literal; `E'e\\f'` grava duas barras | CORRIGIDO 0.4.64 (`make dadocheck`) |
| 15 | alta (backup PG) | pg_class.reloptions | `WITH (default_index=schip32)` vaza no pg_dump; PostgreSQL recusa todo CREATE TABLE | CORRIGIDO 0.4.66 (so' schip64 sai em reloptions) |
| 2b | (amplia o 2) | CREATE TABLE | coluna `link text` recusada ("coluna esperada"): schipmyserver nao restaura o proprio dump do Drupal | CORRIGIDO 0.4.66 |
| 17 | alta (backup PG) | pg_depend / pg_dump | CREATE SEQUENCE sai DEPOIS das tabelas cujo DEFAULT nextval() depende dela; PostgreSQL recusa essas tabelas | CORRIGIDO 0.4.66 (pg_depend da coluna serial; o pg_dump separa o DEFAULT) |
| 4b | (amplia o 4, porta PG) | pg_indexes / pg_constraint | `USING schip32` nos indices e `WITH (index_type=...)` nas restricoes vazam no pg_dump; PostgreSQL recusa indices e PKs | CORRIGIDO 0.4.66 |
| 18 | media (restauracao PG) | pg_indexes | nomes de indice no estilo MySQL (`PRIMARY`, nome da coluna) repetidos entre tabelas; PostgreSQL exige unico no esquema | CORRIGIDO 0.4.66 (so' o nome que colide ganha o prefixo da tabela) |
| 19 | media | INSERT multi-tupla (porta PG) | linhas afetadas = 1 para INSERT de 2 tuplas com texto JSON (as 2 sao gravadas) | aberto |
| 20 | media | pg_is_in_recovery() | devolve texto 'f', nao booleano (driver tipado recebe string) | aberto |
| 21 | baixa | SHOW default_transaction_read_only | devolve '' em vez de 'off' | aberto |
| 22 | baixa | pg_type | 17 tipos contra 1031 do PostgreSQL | aberto |
| 23 | ALTA (dado errado em silencio) | INSERT sem valor em NOT NULL sem DEFAULT (porta MySQL) | MariaDB (strict) recusa 1364; schipmyserver grava 1970-01-01 / zero | CORRIGIDO 0.4.64 (modo estrito padrao, 1364 como o MariaDB) |
| 24 | media (ferramentas, GLPI integridade) | information_schema.columns.column_default | CURRENT_TIMESTAMP aparece como 'NULL' ou '1970-01-01 00:00:00' | aberto |
| 25 | media | FULLTEXT KEY | indice FULLTEXT descartado em silencio no CREATE TABLE (6 do GLPI) | aberto |
| 26 | ALTA (dano de esquema em producao) | conversao TIMESTAMP (0.4.55-0.4.57) | `DEFAULT CURRENT_TIMESTAMP` virou literal '1969-12-31 21:00:01' em 7 colunas do GLPI (tabelas ainda vazias; proxima linha sem data nasce em 1969) | REPARADO na base glpi do subspace (7 colunas; integridade 30 -> 23 divergencias) |
| 27 | ALTA (ORMs/migracoes) | SHOW COLUMNS / DESCRIBE | colunas `Key` (PRI/MUL) e `Extra` (auto_increment) vem vazias | aberto |
| 28 | media (WordPress dbDelta) | DESCRIBE / SHOW COLUMNS | tipo sem largura: `bigint unsigned` contra `bigint(20) unsigned` do MariaDB | aberto |
| 29 | media (recusa) | DELETE multi-tabela | `DELETE a, b FROM wp_options a, wp_options b WHERE ...` recusado (limpeza de transients do WordPress) | aberto |
| 30 | media | pg_tables | `SELECT 1 FROM pg_tables WHERE ...` ignora a projecao (como o 9) | aberto |
| 31 | media | pg_available_extensions | informa `pg_trgm` instalado; nao esta' | aberto |
| 32 | ALTA (causa do 23) | @@sql_mode padrao | `NO_ENGINE_SUBSTITUTION`; o MariaDB 11.8 padrao e' `STRICT_TRANS_TABLES,ERROR_FOR_DIVISION_BY_ZERO,NO_AUTO_CREATE_USER,NO_ENGINE_SUBSTITUTION` | CORRIGIDO 0.4.64 |
| 33 | baixa | SHOW FULL COLUMNS | numero de colunas diferente do MariaDB | aberto |
| 8b | CRITICA (seguranca) | causa do 8: contexto de conexao no COPY FROM | `Pg_copy_linha` executava cada linha sem armar o contexto do motor: a autorizacao usava a conexao que o worker atendeu por ultimo, ou uma JA LIBERADA (`denied to user 'ڱ'@'%'`, `''@''`, e ate' o conteudo da linha lido como nome de usuario) — recusa falsa e confusao de privilegio | CORRIGIDO 0.4.64 (`Srv_engine_hooks` em `Srv_sql_run`; ganchos que NEGAM ao liberar a conexao; `make copyctxcheck`: 0.4.63 falha 3/4, 0.4.64 0/8) |
| 12c | (parte do 12) | cast `'\x..'::bytea` / `CAST(... AS bytea)` no VALUES | gravava o texto; o literal sem cast numa coluna bytea ja' decodificava | CORRIGIDO 0.4.64 |
| 34 | CRITICA (perda silenciosa) | valor de texto em expressao | `sql_val_de_col` aparava espaco/\t/\r/\n finais de todo texto: `UPDATE t SET c=CONCAT(c,'X')` sobre 'abc  ' gravava 'abcX' (MariaDB: 'abc  X') | CORRIGIDO 0.4.64 (comparacao PAD SPACE mantida no dialeto MySQL) |
| 35 | media | length(bytea) | parava no primeiro byte nulo | CORRIGIDO 0.4.64 |
| 36 | media | funcoes PG | `chr()` desconhecida | aberto |
| 37 | media (Drupal depende) | bytea_output | padrao `escape`; PostgreSQL >= 9.0 e' `hex` | aberto |
| 38 | baixa | etiqueta de comando PG | `DROP`/`CREATE` em vez de `DROP TABLE`/`CREATE TABLE` | aberto |
| 39 | media (Observium roda sem modo estrito) | data zero | NOT NULL datetime sem valor em modo permissivo grava 1970-01-01; MariaDB grava 0000-00-00 00:00:00 | aberto |
| 40 | baixa | @@variavel em expressao | `select @@sql_mode = 'x'` da' 1193 | aberto |
| 41 | media | FK: verificacao que ERRA | dois chamadores de `sql_fk_pai_existe` tratam erro de leitura como "pai existe" | aberto |
| 42 | ALTA (contagem errada para ORM) | etiqueta de comando na porta PG | todo INSERT de exatamente 2 linhas respondia `INSERT 0 1` (remendo `n==2 -> 1` feito para o upsert); upsert que altera contava 2 por linha; upsert sem mudanca e `UPDATE` que casa sem mudar valor respondiam 0 (PG 17: 1 por linha atingida) — `rowCount` do PDO/psycopg2 errado. Achado pelo `difrep` (history_text do Zabbix) | CORRIGIDO 0.4.65 (porta PG usa linhas casadas; `sql_insert_casadas`; casos novos no `make lotecheck` com referencia do PG 17/MariaDB 11.8) |
| 43 | CRITICA (perda silenciosa de coluna) | nome de coluna que e' palavra-chave daqui mas nao do PostgreSQL | `CREATE TABLE t (id integer, key character varying(100), status text)` respondia CREATE e criava SO' a coluna `id`; `key`, `drop`, `set`, `update`, `index` e afins sumiam sem erro, e SELECT/INSERT/UPDATE sobre elas eram recusados. Base do GLPI (`glpi_dashboards.key`) | CORRIGIDO 0.4.66 (`sql_como_nome` onde so' cabe nome; `key`/`index` no CREATE TABLE so' sao indice quando seguem `(` ou `nome (`) |
| 44 | alta (backup) | COPY com coluna reservada | `COPY t (id, key, drop) FROM stdin` do pg_dump falhava ("expressao esperada: 'key'") e abortava o backup | CORRIGIDO 0.4.66 (a lista vira nomes citados no SELECT/INSERT) |
| 45 | alta (backup PG) | pg_proc no pg_dump | respondia VAZIO: toda rotina armazenada sumia do backup, e os gatilhos `EXECUTE FUNCTION` vinham sem a funcao | CORRIGIDO 0.4.66 (getFuncs e dumpFunc com assinatura, corpo e linguagem) |
| 46 | alta (backup PG) | `PREPARE` de consulta ao catalogo | o pg_dump prepara `dumpFunc`; o parser do motor recusava a consulta e o backup abortava em qualquer banco com rotina | CORRIGIDO 0.4.66 |
| 47 | alta (backup PG) | `format_type(oid, NULL)` | sem linha, o pg_dump aborta ("query returned 0 rows instead of one") ao nomear os tipos dos argumentos de uma rotina | CORRIGIDO 0.4.66 |
| 48 | alta (restauracao PG) | marca interna de `UPDATE OF` | vazava no `CREATE TRIGGER` do dump (`FOR EACH ROW \002of name`): o PostgreSQL recusava o gatilho de `hosts.name_upper` do Zabbix | CORRIGIDO 0.4.66 (`Tsql_trigger_update_of`; sai `UPDATE OF name`) |
| 49 | alta (restauracao) | CHECK declarado pela porta MySQL no dump PG | `CHECK (json_valid(`col`))` do GLPI saia com crase e funcao do MySQL; o PostgreSQL recusava o CREATE TABLE inteiro | CORRIGIDO 0.4.66 (vira `(col IS JSON)`, e o motor passou a entender `IS JSON`) |
| 50 | ALTA (driver nao conecta) | conexao sem banco na porta MySQL | o driver manda `SET AUTOCOMMIT = 0` no handshake, antes de qualquer `USE`: a forma com espacos nao era reconhecida e caia no executor, que exige banco (1046). O pymysql nao conectava sem `database`. Junto com isso, a transacao implicita nao era reaberta depois do commit implicito da DDL, e o `ROLLBACK` do cliente nao desfazia a escrita seguinte | CORRIGIDO 0.4.66/0.4.67 (o `SET` so' marca a sessao, como o MariaDB: `@@in_transaction=0` ali; a transacao abre no comando seguinte, nunca na DDL. `make dadocheck` e `make transwirecheck`) |
| 51 | baixa (metadados) | forma do CHECK de coluna JSON | MariaDB escreve `longtext ... CHECK (json_valid(col))` na coluna; aqui volta como `CONSTRAINT t_checkN` no fim da tabela. Mesma regra imposta, mesmo dado | aberto |
| 52 | baixa | identificador acima de 64 bytes | recusado pelo lexer ("identificador excede 64 bytes"); o MariaDB lexa e recusa depois, com 1059 (criacao) ou 1054 (consulta). Os dois recusam; muda a mensagem e o momento | aberto |
| R1 | recusa em producao (GLPI) | SET NAMES ... COLLATE ... | 39x/7 dias | aberto |
| R2 | recusa em producao (GLPI) | GET_LOCK() | 16x/7 dias | CORRIGIDO 0.5.14 (trava real entre workers; `test/lock_check.sh`) |
| R3 | recusa em producao (GLPI) | tabela derivada `((SELECT ...) UNION ...)` e `information_schema` com DISTINCT | 21x/7 dias | aberto |
| R4 | recusa em producao (Drupal) | COMMENT ON TABLE; CREATE INDEX com 8 colunas | 14x/7 dias | aberto |
| R5 | recusa em producao (Observium) | subconsulta com tabela `stp_bridge` inexistente (3.929x) e DELETEs longos que o cliente abandona (~1.300x) | a verificar | aberto |

Legenda de gravidade: CRÍTICA/ALTA = dado errado ou perdido em silêncio, backup
que não restaura, escrita válida recusada; média = ferramentas, metadados,
recusas; baixa = cosmético.

## Prioridade proposta

1. Corrupção/dado errado: 12, 12b, 14, 6, 23 (+32), 26 (reparar as 7 colunas do GLPI), 8. **FEITO em 0.4.64** (+8b, 12c, 34, 35); 42 em 0.4.65.
2. Backup e restauração: 1, 2/2b, 4/4b, 5, 13, 15, 17, 18, 7/7b. **FEITO em 0.4.66** (+43 a 49).
3. Metadados para ORMs e ferramentas: 27, 28, 24, 25, 9, 30, 31, 19, 20, 10, 11, 21, 22, 33.
4. Recusas vistas em produção: R1–R5, 29.

## Verificação do grupo 1 (0.4.64/0.4.65)

- `copyrep.sh` no subspace: 0/60 perdas (0.4.63: 2/20).
- `difrep` do corpus completo (913 formas): das 794 formas em comum com a rodada
  anterior, só 5 mudaram de categoria. Quatro dependem de dado vivo (ids do
  changelog do Zabbix, estado depois de DELETE/UPDATE, ordem sem ORDER BY). A
  quinta era o achado 42. As 445 DIVERGE do GLPI são as mesmas da rodada anterior
  (grupo 3).
- Fuzz diferencial (semente 7, 1141 comparações): resultado IDÊNTICO na 0.4.63,
  na 0.4.64 e na 0.4.67 (esta última já com as mudanças de lexer e parser do
  grupo 2 — 6 com dado diferente, 45 só de ordem, 2 recusas, mesmos casos).
  As 7 causas já existiam:
  - NULL em ORDER BY com LIMIT;
  - DISTINCT com ORDER BY fora da lista;
  - `IN (subconsulta)` recusado por tipo;
  - ordem por collation.

## Verificação do grupo 2 (0.4.66)

Ciclo completo com as bases reais, contra os motores de verdade:

| base | caminho | resultado |
| --- | --- | --- |
| Drupal | PG 17 -> schip -> pg_dump -> PG 17 | 0 erros; dump do PG 17 original e o da base restaurada IDÊNTICOS (2.833 linhas, esquema e dados) |
| Zabbix | PG 17 -> schip -> pg_dump -> PG 17 | 0 erros; 207 tabelas com as mesmas contagens |
| WordPress | MariaDB -> schip -> mariadb-dump -> MariaDB | dumps idênticos (399 linhas) |
| Observium | MariaDB -> schip -> mariadb-dump -> MariaDB | dumps idênticos (298.405 linhas) |
| GLPI | MariaDB -> schip -> mariadb-dump -> MariaDB | só difere a FORMA do CHECK das colunas JSON (achado 51); dados idênticos |
| WordPress, GLPI, Observium | base criada pela porta MySQL -> pg_dump -> PG 17 | 0 erros |

Cobertura versionada: `make backupcheck` (29 verificações; com `PGREF=` restaura
no PostgreSQL 17 real e confere que o gatilho restaurado dispara lá).
Os scripts do ciclo com base real ficam em `test/varredura_rt_local.sh`
(porta PG) e `test/varredura_rt_my.sh` (porta MySQL).

## Estado do ambiente

- Captura ligada no subspace: drop-in `/etc/systemd/system/schipmyserverd.service.d/corpus.conf`,
  arquivo `/var/lib/schipmyserver/corpus/corpus.jsonl`.
- Bases de comparação: `ref_*` (MariaDB 3306 / PostgreSQL 5432) e `cmp_*` (schipmyserver),
  usuário `cmp` com senha em `/root/cmp/.cmp_pass`.
- Ferramentas em `/root/cmp`: `difrep.py`, `copiador_pg.py`, `zbx_pg.sh`, `exercita.sh`, `mapa.json`.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

