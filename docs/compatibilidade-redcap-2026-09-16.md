> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Compatibilidade REDCap 17.1.0 — instalação completa (2026-09-16)

## Contexto

REDCap 17.1.0 baixado e instalado em `/var/www/redcap` no subspace,
banco `redcap` via porta MySQL (3316) do schipmyserver. O instalador
do REDCap (`install.php`) é um assistente PHP legado que GERA um
script SQL (schema + dados de 15 projetos de demonstração + 2 contas)
que o administrador roda manualmente contra o banco — não há execução
automática pelo próprio instalador. Esse script real (~8300 linhas,
745 KB) foi extraído da textarea `#install-sql` gerada pelo assistente
e executado ponta a ponta contra o schipmyserver.

Quirk do próprio REDCap (não é bug do schipmyserver): `install.php`
não chama `System::defineFixedConstants()` — que `upgrade.php` chama —
causando fatal `undefined constant VANDERBILT_SERVER` em instalação
nova. Contornado inserindo a chamada faltante direto no `install.php`
vendorizado.

## Achados no motor (versões 0.4.70 → 0.4.80)

Todos verificados com reprodução isolada antes da correção e
reconfirmados depois. Nenhum é específico de REDCap — todos batem em
qualquer aplicação que use a mesma construção MySQL válida.

### 1. `SHOW ENGINES` só devolvia uma linha

REDCap consulta engines disponíveis durante o install check. Corrigido
emitindo duas linhas (SchipDB e InnoDB) em `My_intro_query`
(`myintro.c`).

### 2. `SHA1()` não existia

Função ausente no dispatcher de `dbsql.c`. Adicionado `FN_SHA1`
(digest de 20 bytes via OpenSSL EVP, espelhando `FN_MD5` já existente).

### 3. `@variavel` não era aceito em `INSERT ... VALUES` nem em expressão geral

O dispatcher de "expressão constante" nos VALUES do INSERT não incluía
`TK_AT`. Também faltava um ramo `TK_AT` no parser de expressão primária
(`sql_ex_prim`) que lê `@var` via `Tsql_uvar_read()` e materializa como
literal. Ambos corrigidos em `dbsql.c`.

### 4. `SET @var = LAST_INSERT_ID()` e `SET @var = (SELECT ...)` gravavam texto CRU, não avaliado

Bug de "dado errado silencioso": o handler de `SET @x = ...` em
`myintro.c` armazenava o lado direito como texto literal sempre que
não reconhecia uma forma simples — sem erro, sem aviso. Só virou
bloqueante quando o texto cru (uma subconsulta inteira) estourou o
tamanho da coluna destino (`unique_report_name`), forçando a correção
real em vez de deixar como lacuna documentada.

Corrigido avaliando de verdade o lado direito via execução interna
(`Tsql_exec_cb`, que roda SQL sem efeito colateral no protocolo —
deliberadamente não `Srv_sql_run`, que escreveria um resultset pro
cliente no meio de um `SET`). Cobre `(SELECT ...)` e chamadas de
função como `upper(concat(...))`.

Como parte do mesmo trabalho, `LAST_INSERT_ID()` passou a existir
como função SQL de verdade (`FN_LAST_INSERT_ID` em `dbsql.c`), não só
como substituição textual no protocolo — via novo hook
`Tsql_lastid_hook`/`Tsql_lastid_read` em `dbroutine.c`, simétrico ao
`Tsql_uvar_hook` já existente, armado por conexão em
`Srv_engine_hooks()` (`schipmyserverd.c`) e desarmado em
`Srv_conn_free()` (`srvwire.c`).

### 5. `My_set_comma()` e o laço de cópia de valor não sabiam contar parênteses

Uma vírgula DENTRO de uma chamada de função aninhada no RHS de um
`SET @a = f(x, y), @b = ...` era lida como separador da lista de SET —
causando ora um crash pro engine geral ("comando nao reconhecido:
'set'"), ora truncamento do valor no mesmo ponto (bug separado, exposto
só depois de corrigir o primeiro). As duas correções seguem a mesma
lógica: rastrear profundidade de parênteses além do estado de aspas.

### 6. `LEFT`, `RIGHT`, `MOD`, `REPLACE`, `TRUNCATE` não eram aceitos como início de expressão em `INSERT VALUES`

Palavras reservadas do lexer (`TK_LEFT`, `TK_RIGHT`, `TK_MOD`,
`TK_REPLACE`, `TK_TRUNCATE`) faltavam no mesmo dispatcher do achado #3,
mas só apareciam quando usadas como chamada de função DIRETA no valor
(`VALUES (LEFT(sha1(rand()),64))`), não aninhadas dentro de outra
função. Ampliado o mesmo `if` para incluir esses tokens.

### 7. `tabela.PALAVRA_RESERVADA` — qualificação de coluna rejeitava nome pós-`.` que fosse palavra reservada

Sintoma: REDCap crashava em TODA carga de página (inclusive a home,
antes do login) porque `ExternalModules::getSystemwideEnabledVersions()`
roda em toda inicialização e executa:

```sql
SELECT directory_prefix, s.project_id, s.key, s.value, s.type
FROM redcap_external_modules m
JOIN redcap_external_module_settings s
  ON m.external_module_id = s.external_module_id
WHERE true and (s.key IN ('version', 'enabled'))
```

`key` é uma coluna real da tabela `redcap_external_module_settings`
mas também é a palavra reservada `TK_KEY` no lexer. O parser de
qualificação `sql_nome_qualificado()` (compartilhado por ~8 pontos de
chamada em `dbsql.c`: WHERE, GROUP BY, ORDER BY, expressão geral,
agregação, etc.) exigia estritamente `l->cur==TK_IDENT` depois do `.`,
rejeitando qualquer token com forma de palavra reservada mesmo usado
de modo inambíguo como nome de coluna — o mesmo padrão que já havia
batido antes em `TK_TABLES`, `TK_LEFT`, `TK_RIGHT`, `TK_MOD`,
`TK_REPLACE`, `TK_TRUNCATE` em pontos específicos.

Em vez de continuar enumerando palavra por palavra, corrigido de forma
geral: nova função `sql_token_e_palavra()` em `dbsql.c` aceita
qualquer token cujo texto capturado (`l->val`) tenha cara de palavra
(começa com letra ou `_`), EXCETO tokens de literal de verdade
(`TK_STRING`, `TK_NUMBER`, `TK_HEX`, `TK_NULL`) — palavras reservadas
mantêm o texto originalmente casado em `l->val` independente da
classificação léxica. `sql_nome_qualificado()` passou a usar esse
predicado no lugar do `TK_IDENT` estrito.

Havia um QUARTO ponto de chamada com a mesma mensagem de erro
("campo esperado apos '.'") que NÃO passava pelo helper compartilhado
— o parser de coluna de agregação (`COUNT(...)`/`GROUP_CONCAT(...)`,
por volta da linha 1072 de `dbsql.c`) tinha sua própria checagem
`l->cur!=TK_IDENT` duplicada. Corrigido separadamente com o mesmo
predicado. Os outros três pontos de chamada (linhas ~1000, ~1886,
~5198) já roteavam por `sql_nome_qualificado()` e foram cobertos só
pela mudança no helper.

## Verificação

- A consulta EXATA de `getSystemwideEnabledVersions()` (capturada do
  código-fonte do REDCap) roda sem erro contra o banco `redcap` real.
- `https://redcap.schip.com.br/` responde HTTP 200, título `REDCap`,
  sem `Fatal error`/`Parse error`/`Uncaught` no corpo nem no log do
  PHP-FPM.
- O script de instalação COMPLETO do REDCap (~8300 linhas, schema de
  ~265 tabelas + dados de 15 projetos de demonstração + 2 contas)
  executa do início ao fim com ZERO erros de SQL; dados conferidos
  como semanticamente corretos (nomes de projeto variados, contas de
  usuário corretas), não só "não travou".
- Suítes locais sem regressão: `sqlcheck` 817/817, `dmlcheck` 118/118,
  `dumpcheck` ok, `pgcheck` 333/333, `dialetocheck` 502/506 (mesmas 4
  divergências pré-existentes, trigger `CREATE OR REPLACE`, não
  relacionadas).
- Apps de produção confirmados saudáveis depois do deploy: Zabbix
  (`monitor.schip.com.br` 200), GLPI (200), WordPress (200), Drupal
  (200).

Implantado em produção (subspace) como **0.4.80** (versão anterior:
0.4.79, confirmada via `dpkg -l` antes de publicar).

## Configuração do nginx: `ERR_TOO_MANY_REDIRECTS` no login (não é bug do motor)

Depois do deploy da 0.4.80, o login real (usuário `admin`) entrava,
pedia troca de senha obrigatória, e a tela travava em loop de
redirecionamento. Causa: `System::redirectHome()` do próprio REDCap
calcula o destino como `dirname(dirname($_SERVER['PHP_SELF']))` — para
o `index.php` de topo (um nível só abaixo do domínio,
`/redcap_v17.1.0/index.php`), essa conta sempre dá `/` (raiz nua), e a
raiz nua caía de volta no mesmo `index.php` via fallback do nginx,
formando o ciclo `index.php → / → index.php → ...`.

Corrigido criando um `index.php` REAL em `/var/www/redcap/` (a raiz,
acima da pasta versionada) que redireciona incondicionalmente para
`/redcap_v17.1.0/Home/index.php?action=myprojects` — a página real de
"Meus Projetos", que não chama `redirectHome()` e por isso não fecha o
ciclo. Também removido o `location = /` antigo do nginx que mandava a
raiz de volta para o `index.php` causador do loop. Verificado com
login real ponta a ponta: 2 redirects, termina em 200.

## Achados do motor, 2ª rodada — varredura de páginas reais (0.4.81–0.4.84)

Depois do login funcionando, uma varredura ampla por Control Center,
projeto demo, Data Entry, Reports etc. (via log de "SQL recusado" do
schipmyserverd, mesma técnica de sempre) achou mais cinco bugs reais,
nenhum específico de REDCap:

- **`TIMESTAMP(expr)` como função não existia** — só o tipo de dado.
  REDCap usa `SELECT TIMESTAMP(MAX(ts))` pra normalizar uma data pra
  DATETIME completo. Adicionada como função escalar de verdade
  (`FN_TIMESTAMP`, 1 ou 2 argumentos — 2 argumentos soma um horário).
- **`ALTER TABLE t DROP coluna` sem a palavra `COLUMN`** — forma curta
  que o MySQL real aceita; o parser exigia `DROP COLUMN` por extenso.
  Corrigido reaproveitando o predicado `sql_token_e_palavra()` (da
  correção de `s.key` da 1ª rodada) num novo ramo de fallback.
- **`SELECT <literal> FROM (subconsulta) alias WHERE ...`** — o
  reconhecedor de tabela derivada (`sql_exec_derived`) só aceitava
  `COUNT(*)`, agregado, `*` ou lista de colunas na projeção externa;
  um literal constante (`SELECT 1 FROM (...) x WHERE ...`, usado por
  `Stats.php`/`CronStatusService.php` só pra contar linhas) caía fora
  de todos os casos e a consulta inteira ia pro parser geral, que não
  entende `FROM (`. Adicionado um modo de projeção literal, emitido
  uma vez por linha que passar no filtro (não agregado como
  `COUNT`, porque o chamador conta as linhas ele mesmo).
- Na mesma função: o filtro externo (`WHERE <coluna> <op> <valor>`) só
  aceitava nome de coluna NU; `WHERE x.coluna > n` (qualificado pelo
  alias da própria derivada) recusava com "operador nao suportado".
  Corrigido aceitando e descartando o qualificador (só há uma tabela
  ali, sem ambiguidade a resolver).
- **`CAST(x AS SIGNED INTEGER)` / `CAST(x AS UNSIGNED INTEGER)`** — o
  parser de CAST lia `SIGNED`/`UNSIGNED` e esperava `)` direto; a
  palavra `INTEGER` opcional depois (sinônimo sem efeito no MySQL real)
  sobrava e quebrava com "')' esperado". Esse CAST especificamente
  quebrava o cache de "próximo ID de registro" do REDCap
  (`ExternalModules`/`DataEntry`), rodado em toda carga de projeto —
  não crashava a página, mas a funcionalidade de cache falhava
  silenciosamente em toda consulta.
- **`@var := expr` (atribuição como expressão, não só como comando)**
  — usado por `CronStatusService`/relatórios pra renumerar em massa
  (`UPDATE t SET ordem = @n := @n + 1 ... ORDER BY ...`). Precisou de
  token novo no lexer (`TK_ASSIGN` pra `:=`, sempre no fim do enum por
  ABI), um novo par `Tsql_uvar_write`/hook (contraparte de escrita do
  `Tsql_uvar_read` já existente) exposto de `dbroutine.c` pra
  `dbsql.c`, e um nó de execução novo (`FN_UVAR_ASSIGN`) que escreve na
  variável de sessão E devolve o mesmo valor — porque o valor MUDA a
  cada linha, não pode ser resolvido uma vez só no parse (diferente da
  leitura simples de `@var`, que já era resolvida assim). Também
  faltava `TK_AT` no despachante do lado direito de `UPDATE ... SET`,
  que caía no ramo de literal simples e nunca chegava no avaliador
  geral de expressão.

Verificado: as quatro consultas exatas capturadas do log real rodam
sem erro contra o banco `redcap`. Suítes locais sem regressão em cada
etapa: `sqlcheck` 817/817, `dmlcheck` 118/118, `pgcheck` 333/333,
`dialetocheck` 502/506 (mesmas 4 divergências de sempre), `joinncheck`
27/27. Implantado como 0.4.81 → 0.4.84 (uma versão por achado,
`dpkg -l` conferido antes de cada publish). Apps de produção (Zabbix,
GLPI, WordPress, Drupal) confirmados saudáveis depois de cada deploy.

## Achado 6 — `SET SESSION x=..., SESSION y=..., SESSION z=...` recusava o 2º item em diante (0.4.85)

Varredura por mais páginas de Control Center achou fatal error de
verdade em 3 páginas (`create_user.php`, `pub_matching_settings.php`,
mais uma): `RedCapDB.php` roda, na primeira consulta de toda conexão
própria dela,

```sql
SET SESSION sql_mode = 'NO_ENGINE_SUBSTITUTION', SESSION sql_safe_updates = 0,
SESSION collation_connection = 'utf8mb4_unicode_ci'
```

repetindo `SESSION` pra CADA variável (forma válida do MySQL, incomum
mas real). `My_sql_mode_set()` (`myintro.c`) extrai e valida o valor de
`sql_mode` quando presente no `SET`, mas depois de ler o valor entre
aspas exigia que NADA mais viesse depois (só um `;` opcional) — uma
vírgula seguida de mais itens do `SET` batia direto em "unsupported or
invalid sql_mode", derrubando a conexão inteira antes de qualquer
consulta de verdade rodar. Corrigido aceitando vírgula como fim válido
da parte que esta função entende (o resto do `SET` já é aceito e
ignorado por quem chama) — mesmo ajuste replicado nos 4 pontos que
tinham a checagem idêntica (`DEFAULT`, `@variável`, subconsulta,
string entre aspas).

Verificado: a consulta exata roda sem erro; as 3 páginas voltaram a
200 sem fatal error. Suítes sem regressão (sqlcheck 817/817, dmlcheck
118/118, pgcheck 333/333, dialetocheck 502/506). Implantado como
**0.4.85**.

## Achados 8–11 — `check.php` e o cron real (0.4.90–0.4.91)

Pedido do usuário: "percorra check.php e o cron". Achados reais:

- **`TIMESTAMPDIFF(unidade, dt1, dt2)` não existia** — função de data
  bem comum do MySQL, ausente do motor inteiro. O cron do REDCap usa
  `TIMESTAMPDIFF(SECOND, ...)` para decidir qual job rodar a seguir —
  sem ela, **o cron inteiro morria** antes de rodar um único job.
  Implementada com suporte a SECOND/MINUTE/HOUR/DAY/WEEK (aritmética
  de época) e MONTH/QUARTER/YEAR (aritmética de calendário, truncada
  em direção a zero, igual ao MySQL real). A unidade é palavra solta
  (não expressão) — mesmo padrão de `campo` livre já usado por CAST e
  pelo `INTERVAL` do DATE_ADD/DATE_SUB.
- **`COUNT(1)` dentro de tabela derivada não era aceito** — o
  farejador de `FROM (subconsulta) alias` só reconhecia `COUNT(*)`
  como agregado externo. O `TotalConcurrentJobsGuard` do cron usa
  `SELECT COUNT(1) FROM (...) x` para contar jobs em execução.
  Corrigido aceitando qualquer literal numérico em `COUNT(n)`, que o
  MySQL real trata de forma idêntica a `COUNT(*)`.
- **`ControlCenter/check.php` crashava com `DivisionByZeroError`** em
  `Classes/MySQLTuner.php` — a ferramenta de recomendação de ajuste do
  MySQL lê `SHOW GLOBAL STATUS`/`SHOW VARIABLES` e faz contas tipo
  `Created_tmp_disk_tables / (Created_tmp_tables + Created_tmp_disk_tables)`
  e `Sort_merge_passes / (Sort_scan + Sort_range)`. Em MySQL/MariaDB
  real isso nunca dá 0/0 porque alguma consulta já precisou de
  ordenação/tabela temporária antes do admin abrir a página; aqui esses
  contadores eram estáticos e ficavam todos em "0", ou nem existiam
  (`Sort_scan`, `Sort_range`, `Sort_merge_passes`, `max_heap_table_size`,
  `tmp_table_size`, `read_rnd_buffer_size`, `sort_buffer_size` —
  ausentes por completo do `SHOW STATUS`/`SHOW VARIABLES`). Adicionados
  com um piso honesto e não-zero (`Created_tmp_tables=1`,
  `Sort_range=1`, resto com defaults do MySQL real) — evita a divisão
  por zero sem inventar dado falso sobre o que o motor realmente faz
  (nunca derrama tabela temporária pro disco, por exemplo).
- **`SHOW CREATE TABLE` numa linha só, sem quebra de linha** — bug
  achado ao investigar por que o `check.php` acusava "estrutura do
  banco incorreta" com um `CREATE TABLE` inteiro para uma tabela que
  JÁ EXISTIA. O parser do `SQLTableCheck.php` (linha a linha, como o
  MySQL/MariaDB real formatam) lia a linha inteira como se fosse só o
  nome da tabela, porque o motor emitia TODAS as colunas concatenadas
  numa única linha (`CREATE TABLE t (col1 ..., col2 ..., ...) ENGINE=...`)
  em vez de uma coluna/chave por linha com recuo de 2 espaços — que é
  o formato real do MySQL, e que as cláusulas de FOREIGN KEY/CHECK
  deste mesmo motor JÁ seguiam (inconsistência interna). Corrigido
  igualando o loop principal de colunas e os dois loops de chaves ao
  mesmo padrão. Confirmado: 0 tabelas "faltando" depois do fix (eram
  todas, na real, mal-interpretadas por essa falta de quebra de linha).
- **Restam diferenças cosméticas de metadado** (não corrigidas,
  documentadas como gap separado): `tinyint(1)` vs `tinyint` (largura
  de exibição, sem efeito funcional — obsoleta até no MySQL 8+ real),
  `COLLATE` explícito por coluna quando já é o padrão da tabela, e
  `COMMENT` de coluna (não implementado neste motor). Nenhum afeta
  dado ou comportamento de consulta; só fazem o "Test 3" do check.php
  continuar acusando "incorreto" byte a byte contra o schema de
  referência do REDCap. Corrigir isso por completo é um projeto de
  fidelidade de metadado bem maior — decisão de escopo, não bug.
- **Cron job real não estava configurado** (não é bug do motor):
  faltava a entrada de crontab (`* * * * * php
  redcap_v17.1.0/cron.php`). Depois de corrigir TIMESTAMPDIFF e
  COUNT(1), rodado manualmente com sucesso: 22 jobs enfileirados, 22
  completados.
- **Arquivos "não-versionados" desatualizados** (não é bug do motor):
  os arquivos de topo (`index.php`, `cron.php`, `ehr.php`,
  `redcap_connect.php`, `upgrade.php`, `api/`, `surveys/`) tinham sido
  copiados de OUTRO servidor com versão diferente do REDCap.
  Substituídos pelos oficiais da própria distribuição 17.1.0
  (`Resources/nonversioned_files/`, já incluídos no pacote baixado).

Verificado: `TIMESTAMPDIFF`/`COUNT(1)` testados isoladamente e via
`check.php`/cron reais; suítes sem regressão em cada etapa (sqlcheck
817/817, dmlcheck 118/118, pgcheck 333/333, dialetocheck 502/506,
dumpcheck ok). `check.php` agora carrega sem NENHUM fatal error.
Implantado como 0.4.90 → 0.4.91. Apps de produção confirmados
saudáveis depois de cada deploy.

## Achado 12 — extensão do catálogo para largura/COLLATE/COMMENT de coluna (0.4.92–0.4.94)

Retomando o gap documentado no Achado 8–11 ("Restam diferenças
cosméticas de metadado"): o botão "Auto-Fix" do `check.php`
(`Upgrade::autoFixTables()`) só se considera bem-sucedido quando uma
SEGUNDA verificação (`SQLTableCheck->build_table_fixes()`), rodada
logo depois de aplicar os `ALTER TABLE`, vem completamente vazia — e
isso nunca acontecia, porque o motor recebia `tinyint(1)`, `COLLATE
utf8mb4_unicode_ci` e `COMMENT '...'` e descartava os três em
silêncio. O usuário via o log de "registro de 13 bytes menor que o
piso de 16" (auto-cura de índice do próprio REDCap rodando a cada
minuto via cron sobre tabela vazia, mensagem informativa — não é
sintoma disto) e reportava que o Auto-Fix nunca convergia.

Investigação inicial cogitou reaproveitar o byte `dec` de `s_field`
(já overloadado por tipo, documentado em `dbvar.h`) para guardar a
largura de exibição de tinyint/smallint/int — **tentativa abandonada**:
mesmo para `Type_int` puro (sem overload documentado), gravar um `dec`
não-zero corrompeu JOIN/comparação (`dumpcheck`: "JOIN entre as duas"
foi de 4 linhas pra 0 com uma FK `int(11)` real do `mysqldump.sql`).
Confirma que esse byte é lido de forma genérica em algum ponto de
formatação/comparação numérica, além dos overloads documentados —
**não reaproveitar `s_field.dec` para nada além do que já está
documentado em `dbvar.h`**.

Solução final: arquivo lateral por tabela, mesmo padrão já usado por
CHECK constraints (`dbsql_check.inc`/`<tabela>.checks`) — `<tabela>.colmeta`
(magic `SCOLM001`), guardando `{largura, COLLATE, COMMENT}` por coluna.
Sem lock/transação/cache própria (nada aqui é avaliado linha a linha;
quem chama já roda dentro do caminho de DDL). Parseado nos 4 pontos de
CREATE/ADD/CHANGE/MODIFY COLUMN, emitido em `SHOW CREATE TABLE`
(`mymeta.c`), com backup/limpeza em `Tdb_migrate_backup_table_files`/
`Tdb_migrate_unlink_table_files` (`dbschema.c`) — mesma linha do
`.checks`.

Rodando o Auto-Fix de verdade contra o `redcap` real (backup a frio
prévio, `/root/redcap-pre-colmeta-autofix-20260917.tar.gz`) revelou
mais dois gaps genuínos, corrigidos na mesma rodada:

- **`DEFAULT NULL` ausente**: MySQL real sempre mostra `DEFAULT NULL`
  explícito pra coluna anulável sem outro default; o motor omitia a
  cláusula inteira. Sem isso o diff nunca zerava mesmo com
  largura/COLLATE/COMMENT corrigidos.
- **`COMMENT` usava escape errado**: o motor emitia `\'` (barra
  invertida) pra aspa simples dentro de COMMENT; o `SHOW CREATE TABLE`
  real do MySQL (confirmado contra o próprio `install.sql` do REDCap,
  `'Hash of user''s password'`) dobra a aspa, não usa barra.

Resultado: das 264 tabelas com diferença reportadas originalmente,
196 convergiram. As que sobraram são causas DIFERENTES, pré-existentes,
fora do escopo desta rodada (ver "Aberto").

Verificado: suítes sem regressão em cada uma das 3 versões
(`sqlcheck` 817/817, `dmlcheck` 118/118, `dumpcheck` ok — incluindo o
JOIN antes corrompido pela tentativa abandonada —, `pgcheck` 333/333,
`dialetocheck` 502/506, mesmas 4 divergências de sempre). Teste manual
de CREATE/ADD/CHANGE/MODIFY/DROP COLUMN e DROP TABLE (limpeza de
`.colmeta` confirmada). Implantado como **0.4.92 → 0.4.94**
(`dpkg -l` conferido antes de cada publish). Apps de produção
confirmados saudáveis depois do deploy: Zabbix (200), GLPI (200),
WordPress (200), Drupal (200), REDCap (200).

## Achado 13 — churn de índice e PK falso-positivo (0.4.95)

Continuação do Achado 12: com o usuário pedindo pra seguir pelo maior
impacto, investigados os dois maiores grupos restantes.

- **Churn de índice** (729 ocorrências): comparando o `SHOW CREATE
  TABLE` deste motor contra `install.sql` byte a byte, achado: o motor
  emitia a lista de colunas de `KEY`/`UNIQUE KEY`/`PRIMARY KEY` com
  espaço depois da vírgula (`` (`status`, `alert_type`)``); o MySQL
  real e o `install.sql` gerado a partir dele NUNCA usam esse espaço
  (`` (`status`,`alert_type`)``). Diferença de um caractere, mas
  `SQLTableCheck` compara a linha inteira como string — bastava pra
  disparar `DROP INDEX` + `ADD KEY` a cada Auto-Fix, pra sempre, sem
  nunca convergir. Corrigido em `mymeta.c` (dois pontos: chaves
  nativas do catálogo e `s_index`).
- **`ADD PRIMARY KEY` recusado com "restricao ja existe"** (54
  ocorrências): pelo menos 3 tabelas (`redcap_metadata`,
  `redcap_metadata_temp`, `redcap_record_list`) tinham, por histórico
  anterior a esta sessão (causa exata não localizada — reproduzido
  isoladamente que `CREATE TABLE` com PK composta cria a chave
  corretamente, e uma sequência simples de `ALTER ... CHANGE` não a
  corrompe; a corrupção real deve ter vindo de uma tentativa anterior
  de `ADD PRIMARY KEY`/`ADD UNIQUE KEY` numa versão antiga do motor),
  um índice ÚNICO só, sem nunca virar chave primária de verdade — e
  esse índice, sem nome explícito, herdava o nome da própria tabela
  (`redcap_metadata`). Quando o Auto-Fix tentava `ADD PRIMARY KEY`
  (também sem nome, também cai no nome da tabela), o motor recusava
  por colisão de NOME do índice, achando que já existia uma restrição
  com aquele nome — sem nunca checar se as colunas batiam com o que
  estava sendo pedido. Corrigido em `dbsql.c` (handler de `ALTER TABLE
  ADD [CONSTRAINT] PRIMARY KEY`): antes de recusar por nome duplicado,
  se o índice existente tiver exatamente as MESMAS colunas, na MESMA
  ordem, e a tabela ainda não tiver chave primária, promove esse
  índice a `PRIMARY` em vez de recusar — mesma semântica que o `ADD
  PRIMARY KEY` pediu, sem duplicar índice.

Resultado: das 195 tabelas restantes depois do Achado 12, caiu pra
**78** depois desta rodada (churn de índice foi a ZERO, PK
falso-positivo de 54 pra 1 — a única restante é subproduto do
`redcap_projects` tratado como tabela "faltando", ver abaixo).

Verificado: reprodução isolada do cenário exato (tabela com UNIQUE KEY
homônima da tabela + `ADD PRIMARY KEY` sem nome convergindo pra
`PRIMARY` de verdade, confirmado via `SHOW KEYS`). Suítes sem
regressão (`sqlcheck` 817/817, `dmlcheck` 118/118, `dumpcheck` ok,
`pgcheck` 333/333, `dialetocheck` 502/506). Implantado como **0.4.95**.
Apps de produção saudáveis depois do deploy (Zabbix, GLPI, WordPress,
Drupal, REDCap, todos 200).

## Achado 14 — `ADD FOREIGN KEY` repetido colidia de nome com o próprio índice que ele mesmo criou (0.4.96)

Log real do usuário, horas depois do Achado 13: `ALTER TABLE
redcap_projects ADD FOREIGN KEY (created_by) REFERENCES
redcap_user_information (ui_id) ...` recusado com "nao foi possivel
criar o indice da FOREIGN KEY". `redcap_projects` é uma das tabelas
que `SQLTableCheck` nunca considera convergida (ver "tabela inteira
não reconhecida" em Aberto), então toda vez que o Auto-Fix roda ele
tenta de novo os mesmos `ADD FOREIGN KEY`.

Causa: a checagem que decide se já existe índice utilizável na coluna
local da FK só olhava a flag nativa `Ix` (`dbsql.c`, handler de `ADD
FOREIGN KEY`) — não olhava se já havia um índice qualquer (nomeado,
em `f->indexes[]`) cobrindo a mesma coluna. Na PRIMEIRA vez que o
Auto-Fix rodou essa ALTER, `Ix` não estava setada, então o motor criou
com sucesso um índice `fk_redcap_projects_created_by`. Numa tentativa
SEGUINTE (mesma ALTER, reenviada porque a tabela nunca converge por
outro motivo), `Ix` continuava sem estar setada (o índice criado
antes não é nativo) — o motor tentou criar `fk_redcap_projects_created_by`
DE NOVO e bateu de nome com o índice que ele mesmo tinha criado da vez
anterior, recusando a ALTER inteira (a mesma família de bug do Achado
13: uma operação pensada como idempotente falhando por colisão de
NOME em vez de checar se o que já existe já satisfaz o pedido).

Corrigido junto no mesmo handler: antes de criar o índice de suporte
da FK, verifica se QUALQUER índice existente (nativo `Ix` ou
`f->indexes[]`) já começa por essa coluna (mesmo raciocínio de
prefixo esquerdo usado para aproveitar índice em JOIN) — se sim, trata
como já satisfeito em vez de tentar criar de novo.

Verificado: reprodução isolada (mesma `ADD FOREIGN KEY` duas vezes
seguidas na mesma coluna) — primeira cria o índice, segunda não
recusa mais e não duplica índice. Suítes sem regressão (`sqlcheck`
817/817, `dmlcheck` 118/118, `dumpcheck` ok, `pgcheck` 333/333,
`dialetocheck` 502/506). Implantado como **0.4.96**. Apps de produção
saudáveis depois do deploy (Zabbix, GLPI, WordPress, Drupal, REDCap).
Os índices `fk_redcap_projects_created_by`/`fk_redcap_projects_ehr_id`
já criados nas tentativas anteriores continuam no ar — redundantes com
`created_by`/`ehr_id` mas inofensivos, não removidos.

## Achado 15 — `SHOW CREATE TABLE` voltava VAZIO em tabela grande (0.4.97–0.4.98)

Usuário reportou: "o processo dá erro não finalizando, e não resolve".
No log, o Auto-Fix tentava `CREATE TABLE redcap_projects` — numa
tabela que existe e tem dados. Causa raiz, e é **regressão do
Achado 12**: `My_show_create_table` montava o texto num vetor FIXO de
16 KiB na pilha (`Tchar create[16384]`); o `redcap_projects` do
`install.sql` de referência já nasce com **15,3 KiB**, a 1 KiB do
teto, e quando o motor passou a devolver COLLATE/COMMENT por coluna e
`DEFAULT NULL` explícito, a tabela estourou o limite. O
`SHOW CREATE TABLE` então voltava VAZIO (o erro 1105 "definicao da
tabela grande demais" não chegava a virar exceção no cliente), o
`SQLTableCheck` concluía que a tabela não existia, o Auto-Fix emitia
o `CREATE TABLE` inteiro do install.sql, e o REDCap ainda crashava com
fatal error na página. Nada disso aparecia como erro de SQL no log —
só o sintoma a jusante.

Corrigido tornando o buffer dinâmico (heap, dobrando quando precisa),
com os argumentos passados por `va_list` de propósito: o chamador usa
expressões com efeito colateral (`col++ ? ... : ...`), que uma macro
que reexecutasse o `snprintf` para crescer avaliaria duas vezes. O
comprimento declarado da coluna no resultset passou a sair do tamanho
real em vez do 16384 fixo.

Na mesma rodada, dois acertos de fidelidade que o diff expôs em
seguida:

- **`bigint unsigned(20)`**: a largura do colmeta era colada no FIM do
  tipo, mas `My_sqltype` já devolve `"bigint unsigned"` — saía
  `bigint unsigned(20)` em vez do `bigint(20) unsigned` do MySQL real.
  Passou a entrar logo após o NOME do tipo.
- **`timestamp NULL DEFAULT NULL`**: TIMESTAMP é o único tipo em que o
  MySQL trata a ausência de `NULL` como NOT NULL implícito, por isso o
  `SHOW CREATE TABLE` real sempre imprime o `NULL` explícito quando a
  coluna aceita nulo. Sem ele, recarregar o dump noutro MySQL mudava a
  coluna de anulável para obrigatória.

Resultado: `redcap_projects` voltou a ser reconhecida (17,4 KiB, 228
linhas, antes 0), o crash do REDCap sumiu, e das 78 tabelas restantes
caiu para **73** — com o grupo "diversos" indo de 18 para 9 linhas.

Verificado: reprodução isolada (tabela de 120 colunas gerando 17,6 KiB
de saída, que o buffer antigo não comportava) e os 4 casos de tipo
(`bigint(20) unsigned`, `timestamp NULL DEFAULT NULL`, `timestamp NOT
NULL DEFAULT CURRENT_TIMESTAMP` sem ganhar `NULL` indevido, `int(11)`).
Suítes sem regressão (`sqlcheck` 817/817, `dmlcheck` 118/118,
`dumpcheck` ok, `pgcheck` 333/333, `dialetocheck` 502/506). Implantado
como **0.4.97 → 0.4.98**. Apps de produção saudáveis (Zabbix, GLPI,
WordPress, Drupal, REDCap, todos 200).

## Achado 16 — tipo declarado no catálogo lateral, e a perda silenciosa de dados em `CHAR` (0.4.99–0.4.100)

**O Auto-Fix do `check.php` passa. O diff vem VAZIO.** É o fim do
problema que abriu esta investigação.

Duas correções fecharam as 73 tabelas que ainda divergiam:

### `decl`: guardar o tipo como o cliente escreveu

Restavam três sintomas que eram o MESMO problema — o motor não guarda o
NOME declarado do tipo, só o físico: ENUM/SET viram `char(N)`,
`MEDIUMINT` vira `int`, e `CHARACTER SET` não era rastreado (só o
COLLATE). Sozinho o ENUM respondia por 134 das 143 linhas restantes.

O `.colmeta` (Achado 12) ganhou dois campos: `decl`, com o TEXTO do tipo
recortado da origem pelo lexer (`enum('LH','LV','RH','RV')`,
`mediumint(7)`), e `charset`. Quem emite prefere `decl` quando existe e
cai no tipo reconstruído quando não. O `unsigned` continua vindo do tipo
reconstruído, porque é atributo e não entra no recorte.

Como o arquivo lateral JÁ estava em produção, o formato foi versionado
de verdade: magic `SCOLM001` → `SCOLM002`, com leitor explícito do
layout antigo (`Tsql_colmeta_v1`) que converte na leitura; a primeira
gravação regrava em v2. Sem isso, todo `.colmeta` existente viraria
lixo — o `fread` do tamanho novo passaria do fim do arquivo. Mesma
disciplina das duas quebras de catálogo anteriores do projeto: versão
nova ganha leitor próprio, nunca reinterpretação silenciosa de bytes.
Testado com um banco criado pelo binário 0.4.98 (v1) e aberto pelo novo:
largura/COLLATE/COMMENT preservados, e promovido a v2 na primeira
escrita.

### `Tchar_check` comia ponto e espaço do início de todo `CHAR`

Perseguindo o último `enum('.',',') NOT NULL DEFAULT '.'` que insistia
em voltar `DEFAULT ''`, o teste isolado mostrou algo bem pior que um
metadado errado:

```
INSERT INTO t (c) VALUES ('.'), ('.abc'), ('  espaco');
                  c CHAR(12)  ->  '', 'abc', 'espaco'
                  c VARCHAR(12) ->  '.', '.abc', '  espaco'
```

`Tvar_fromchar` mandava todo valor de tamanho fixo por
`movestr(...,ch=0)`, que chama `Tchar_check()` — e esta come os espaços
**e os pontos** do INÍCIO do valor. É convenção do formatador de
relatório (onde `....123` é preenchimento), mas em dado SQL é **perda
silenciosa**: qualquer `CHAR` começando com ponto ou espaço era gravado
truncado, sem erro nenhum. VARCHAR nunca sofreu disso porque segue pelo
ramo varlen, que copia cru — era só o tamanho fixo que divergia.

Corrigido só no caminho de dado SQL (`Tvar_fromchar`, ramo
`Tchar_like`): cópia direta com corte apenas do RABO (que `CHAR(n)` do
SQL exige mesmo). `Type_string`/`Type_memo` continuam pelo `movestr`
legado — a semântica COBOL ali é intencional.

Isto é muito maior que REDCap: atinge qualquer aplicação que guarde em
`CHAR` um valor começando por ponto ou espaço (versão, extensão, IP
mascarado, caminho relativo).

### Verificação

- Diff do `SQLTableCheck` contra o banco `redcap` real: **0 bytes**,
  `Upgrade::autoFixTables()` devolve **true**.
- Round-trip byte a byte dos 7 casos que faltavam (`enum` curto e longo,
  `CHARACTER SET latin1 COLLATE latin1_general_cs`, `mediumint(7)`,
  `bigint(20) unsigned`, `timestamp NULL DEFAULT NULL`, `int(11)`),
  com INSERT/SELECT/WHERE sobre a coluna ENUM conferidos.
- Compatibilidade v1→v2 testada com binário antigo de verdade.
- Suítes: `sqlcheck` 817/817, `dmlcheck` 118/118, `dumpcheck` ok,
  `pgcheck` 333/333, `dialetocheck` 502/506, `observiumquerycheck`
  174 ok/2 falhas — todas na linha de base conhecida. (`make check`
  segue com o "Access denied para 'teste'" ambiental de sempre.)
- **Suíte nova `make metacheck`** (`test/metadados.sql` + alvo no
  Makefile): 30 verificações que afirmam o TEXTO do `SHOW CREATE
  TABLE` byte a byte, mais os casos de DADO do `CHAR`. Validada
  contra código antigo — com o `mymeta.c` de 0.4.67 acusa 15 falhas,
  e revertendo só `dbvar.c` acusa as 5 do `CHAR`.
- Apps de produção 200 depois do deploy: Zabbix, GLPI, WordPress,
  Drupal, REDCap.

Implantado como **0.4.99 → 0.4.100**.

## Aberto

- **Nenhuma tabela diverge mais** depois do Achado 16 — o diff do
  `SQLTableCheck` vem vazio. O que segue abaixo são lacunas de OUTRAS
  áreas, sem relação com o esquema:

- **Tabela derivada com JOIN adicional** (`FROM (subconsulta) x, tabela
  y WHERE x.col = y.col` ou `... JOIN tabela y ON ...`): o
  reconhecedor de derivada (`sql_exec_derived`) só entende UMA derivada
  sozinha no FROM, sem outro item — é um limite arquitetural deliberado
  (motor não materializa derivada como tabela real, "criar tabela por
  consulta" custaria demais pra' cada SELECT), documentado desde antes
  deste trabalho. Duas ocorrências reais encontradas: `Stats.php`
  (`getExternalModuleCounts()`, só usado em cron de estatísticas
  opcionais — não bloqueia uso normal) e `DataQuality.php`
  (`fieldsWithDataResHistory()`, mostra os ícones de "consulta de dados
  aberta" nos campos — degrada silenciosamente, não derruba a página).
- **`UPDATE`/`DELETE` não aceitam `ORDER BY`** — só `LIMIT`. Usado por
  `CronStatusService::fixReportOrder()` (relatórios) e por uma rotina
  equivalente pra `redcap_project_dashboards` — pelo menos DUAS tabelas
  diferentes usam o mesmo padrão de renumeração; sem `ORDER BY` a
  consulta é recusada (não dá resultado errado silencioso, é recusa
  explícita). Implementar direito exige coletar todos os recids
  correspondentes (já acontece, ver `sql_collect_recids`), ordenar por
  coluna ANTES de aplicar o `LIMIT`/mutação (hoje o `LIMIT` corta
  durante a coleta, na ordem do índice/tabela) — fora do escopo desta
  rodada, função administrativa rara (renumerar depois de drift), não
  usada no fluxo normal de login/entrada de dados/relatório.
- **`ControlCenter/dashboard_ip_location.php` crasha com `count(): ...
  null given`** — bug do PRÓPRIO REDCap (variável global `$gps` nunca
  inicializada no caminho não-AJAX da página), não do schipmyserver;
  aconteceria do mesmo jeito contra MySQL/MariaDB real. Não corrigido
  (fora do escopo: motor SQL, não o código PHP vendorizado do REDCap).
- Login/home e a varredura de Control Center (~35 páginas) + projeto
  demo (Data Entry, Reports, Design, User Rights, Randomization,
  Alerts) foram verificados; salvar um registro de verdade (fluxo AJAX
  de Data Entry) e criar um projeto novo pelo assistente NÃO foram
  exercitados nesta rodada.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

