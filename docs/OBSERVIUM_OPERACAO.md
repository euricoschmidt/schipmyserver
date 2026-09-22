<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Observium em SchipMyServer: registro operacional

Atualizado em 2026-08-27 após a auditoria integral de índices no host
`192.168.0.7`.

Este documento registra o que foi **verificado em produção**. Não é uma
declaração de compatibilidade total do MySQL: o comportamento fora das consultas
e dos fluxos aqui testados deve continuar coberto por regressão antes de ser
anunciado como suportado.

## Contrato SQL preservado no compat15 — 2026-09-06

O modo MySQL sem STRICT continua aceitando INSERT simples com NULL explícito
em NOT NULL por dependência legada documentada do Observium. Essa aceitação
difere do MySQL real. Nos casos numéricos/texto testados, a coerção usa o
default implícito do tipo; colunas omitidas preservam o DEFAULT declarado.
STRICT e PostgreSQL recusam NULL explícito com os códigos próprios.

A regressão SQL passou em `make dmlcheck` (98 verificações) e foi repetida
com o compat15 instalado no subspace. O fluxo real do Observium e a topologia
abaixo não foram revalidados nesta etapa. Ver
[auditoria de compatibilidade](../test/compat_audit.md).

## Topologia implantada

- O HAProxy já ocupa a porta 3306; o `schipmyserverd` atende o banco Observium
  em **3316**. Não mover nem parar o HAProxy como parte da operação do banco.
- O Observium no destino está em `/opt/observium` e conecta a `127.0.0.1:3316`.
- O nginx publica o frontend por `observium.vsp.local` no `cli000-px`.
- O banco ativo fica em `/var/lib/schipmyserver/observium`. Antes de limpeza
  corretiva foi preservada a cópia
  `/var/lib/schipmyserver/observium.pre-orphan-clean-20260822-1445`.
- Antes do reparo de unicidade de 2026-08-23 foi preservado também o snapshot
  recuperável
  `/var/lib/schipmyserver/observium/data.pre-20260823-dashboard-repair`.
- Polling é protegido por `flock` em
  `/run/lock/observium-poller-wrapper.lock`, evitando dois wrappers simultâneos.

## Reimportação limpa de 2026-08-23

O banco foi reimportado de um dump consistente da produção após uma auditoria
detectar defaults, geradores e índices de uma importação antiga divergentes.
Antes da troca, o cron e o PHP-FPM foram pausados e o estado anterior foi
preservado em `/root/schipmyserver-data-before-observium-import-20260823-170107.tar.gz`.
O dump-fonte da produção também permanece em `/root` para rollback.

Não use `dbschip-admin -r` para preparar uma reimportação limpa: ele preserva
arquivos de recuperação (`*.bak`, `*.droptable`, `*.migr`) e tentativas
repetidas chegaram a ocupar 746 MB. Com o daemon parado e um backup validado,
remova somente `/var/lib/schipmyserver/observium`, crie o banco vazio pelo
administrador SQL local e então importe o dump. O resultado desta operação foi
118 tabelas, 79,7 MB físicos e nenhum arquivo residual.

Após a reimportação, a aplicação consultou o destino normalmente; a amostra
foi 37 devices, 1.857 ports, 3.880 sensors, 2 users e 75.864 eventos. O cron,
PHP-FPM, nginx e `schipmyserverd` foram reativados. A coleta é considerada
ativa quando `poller-wrapper.py`/`poller.php` estão em execução e
`last_polled` avança; não use somente o cache do dashboard como evidência.

## Compatibilidade exercitada

O import e o funcionamento do frontend exigiram, entre outros:

- índices MySQL com `USING BTREE`, introdutor `_binary`, índices compostos e
  comprimento de chave limitado pelo tamanho físico, não apenas pelo número de
  colunas;
- `ALTER TABLE` e metadados usados pelo upgrade do Observium;
- expressões usadas no dashboard, incluindo `CASE`, `JOIN`, nove agregações
  `SUM(CASE ...)` em uma consulta e funções de data/string;
- `NOW()`/`CURRENT_TIMESTAMP`, `UNIX_TIMESTAMP(argumento)` e
  `UNIX_TIMESTAMP()` em predicados com aritmética, como
  `last_polled > UNIX_TIMESTAMP()-900`; `TIMEDIFF(NOW(), UTC_TIMESTAMP())`
  e o conjunto de funções adicionado para
  o bootstrap do Observium;
- `LAST_INSERT_ID()` por sessão e o `insert_id` real no protocolo MySQL.
- `PRIMARY KEY`/`UNIQUE` e o UPSERT MySQL 8
  `INSERT ... AS mvalues ON DUPLICATE KEY UPDATE`, usado pelo poller para
  atualizar sensores e status sem criar uma segunda linha.

As validações mínimas depois de qualquer atualização são:

```bash
make createdbcheck       # atualmente 202 verificações
make sqlcheck
make observiumquerycheck # 133 formas de consulta, autocontido
```

O artefato a testar em servidor é sempre o `.deb` gerado por `make deb`; copiar
somente o binário deixa bibliotecas e ABI fora de sincronia.

## Correção de integridade de 2026-08-23

Foi observado no dashboard que sensores e status sem dispositivo (`device_id=0`)
inflavam os totais. A causa concreta foi a perda da unicidade de `sensor_id` e
`status_id` no schema importado. O Observium faz atualizações em lote por
`INSERT ... AS mvalues ON DUPLICATE KEY UPDATE`; sem uma chave única, cada
atualização era inserida como uma linha parcial e recebia os defaults, incluindo
`device_id=0`.

Com o cron pausado, foi criado o snapshot
`data.pre-20260823-dashboard-repair`, removidas 915 linhas parciais de
`sensors` e 636 de `status`, e criadas as chaves únicas
`schip_repair_sensor_id` e `schip_repair_status_id`. Em seguida, o cron foi
reativado. A versão instalada em produção é `0.3.20`.

O host **subspace** roda o Zabbix sobre o SchipMyServer desde 2026-08-29: o
esquema foi reimportado do MariaDB (451 MB, 207 tabelas, 275 chaves
estrangeiras) em 46 segundos, sem erro, com as 275 constraints registradas no
catálogo e a integridade referencial **imposta**. Inventário de órfãos: uma
única constraint com 4 linhas, surgidas em operação e não na carga.

Há ainda duas proteções relevantes na libschip:

1. quando a escrita de uma inserção nova perde uma chave `UNIQUE`,
   `Tdb_write()` devolve o slot físico à lista livre — reduzir apenas `count`
   deixava uma imagem rejeitada disponível para reaparecer;
2. a iteração sequencial consulta a lista de slots livres também para o formato
   `Binary` (exceto `Raw`), onde não existe recid embutido para rejeitá-los.

Após a limpeza, foi executado o mesmo UPSERT parcial que o poller usa contra um
sensor e um status reais; ambos atualizaram a linha existente e
`COUNT(*) WHERE device_id=0` permaneceu `0`. Os contadores ativos voltaram a
coincidir com a produção: 37 devices, 260 sensors e 106 statuses.

## Como verificar o painel sem confundir cache com dados

O Observium de origem continua com cron ativo. Portanto um `F5` não exige que
dois painéis tenham valores idênticos no mesmo instante: polling e discovery
ocorrem em momentos diferentes. Compare consultas, não apenas a tela:

```sql
SELECT COUNT(*) FROM sensors WHERE sensor_deleted = 0;
SELECT COUNT(*) FROM status  WHERE status_deleted = 0;
SELECT COUNT(*) FROM sensors WHERE device_id = 0;
SELECT COUNT(*) FROM status  WHERE device_id = 0;
SHOW INDEX FROM sensors;
SHOW INDEX FROM status;
```

Os dois últimos devem ser zero; o `SHOW INDEX` deve informar `Non_unique = 0`
para as chaves de ID. Se não forem, pause o cron, preserve um snapshot do
diretório do banco e capture a consulta causadora antes de apagar novamente.

## Auditoria de schema antes do cron

O alvo `make observiumschemacheck` compara diretamente a origem MariaDB e o
destino SchipMyServer por `SHOW TABLES`, `SHOW FULL COLUMNS` e `SHOW INDEX`.
Ele falha para diferença em tabela, coluna, tipo, nulidade, default,
`AUTO_INCREMENT`, `PRIMARY KEY`, `UNIQUE` ou índice. `ENUM`/`SET` e as
variações de `TEXT` são normalizados como texto, pois esse é o mapeamento
deliberado da SchipDB; o restante permanece estrito.

Como o MariaDB de produção escuta somente em loopback, crie um túnel SSH sem
expor a porta e execute o teste no ambiente de desenvolvimento:

```bash
ssh -fN -L 13307:127.0.0.1:3306 root@192.168.0.7
export SCHEMA_SRC_PASSWORD='senha-do-observium'
export SCHEMA_DST_PASSWORD="$SCHEMA_SRC_PASSWORD"
make observiumschemacheck \
  SCHEMA_SRC_HOST=127.0.0.1 SCHEMA_SRC_PORT=13307 \
  SCHEMA_DST_HOST=10.100.2.50 SCHEMA_DST_PORT=3316
```

`SCHEMA_ROWS=1` acrescenta contagens como avisos — elas podem divergir durante
polling, por isso não decidem sozinhas a integridade. Para investigar uma tabela
antes de uma correção, chame o script com `--table sensors` ou `--table status`.
Não use `--allow-primary-unique` na validação de uma migração nova: ele existe
apenas para diagnosticar uma instalação antiga que tenha uma `UNIQUE`
equivalente, mas ainda não reproduza a identidade de uma `PRIMARY KEY`.

## Desempenho

O benchmark operacional de 2026-08-22 está em
[benchmark-observium-2026-08-22.md](benchmark-observium-2026-08-22.md). Ele
mede consultas reais localmente em cada servidor e mostra ganho de 2,85x na
agregação de portas, 2,38x na contagem de sensores e 1,74x em oito conexões
simultâneas. É evidência do serviço implantado, não um benchmark de engine em
hardware idêntico.

## Auditoria e reparo de índices (2026-08-27)

`CHECK TABLE tabela [, ...]` agora é suportado pelo protocolo MySQL. Ele
verifica a estrutura de cada árvore e confirma que todo registro físico ativo
é recuperável pelos seus índices; não altera dados. `SHOW TABLES LIKE
'padrão'` também passou a respeitar `%` e `_`.

Na primeira execução sobre o Observium foram encontrados índices secundários
legados incompletos em 13 tabelas e uma árvore primária inválida em
`observium_processes`. A origem foi a versão antiga da engine, que podia
deixar a imagem física de uma escrita rejeitada ou omitir entradas `NULL` em
índices não únicos. Foram reconstruídos os índices afetados, inclusive o
primário de `observium_processes`, após confirmar `COUNT(*) =
COUNT(DISTINCT process_id)` (74/74). A auditoria integral posterior não
retornou nenhuma falha.

O reparo foi precedido pelo dump validado
`/root/observium-before-index-rebuild-20260827.sql.gz` no host destino. Para
reconstruções, pause nginx, PHP-FPM e cron, mantenha um `trap` para reativá-los
e use `ALTER TABLE ... DROP INDEX` seguido por um `ALTER TABLE ... ADD INDEX`
separado. O parser foi corrigido para não reportar erro enganoso quando o
schema já foi publicado após um `DROP INDEX`; ações múltiplas com o mesmo nome
na mesma instrução ainda não devem ser usadas.

`CHECK TABLE` pula silenciosamente slots da free-list: versões iniciais da
auditoria registravam slots já deletados como erros no syslog, mas eles não
representavam corrupção. Ao término, conferir:

```bash
mysql --skip-ssl -h 127.0.0.1 -P3316 -u observium -p observium \
  -e 'CHECK TABLE devices,ports,eventlog,vlans_fdb,observium_processes'
systemctl is-active schipmyserverd nginx php8.4-fpm cron
```

## Regressão das formas de consulta: `make observiumquerycheck`

Este alvo é **autocontido**: ele cria o banco, um recorte do schema do
Observium com os nomes de coluna reais e uma carga conhecida, e então afirma
**valor**, não apenas ausência de erro. Roda em qualquer máquina, sem túnel e
sem Observium instalado — ao contrário de `observiumschemacheck`, que compara
schema contra a produção. São complementares: um cobre estrutura, o outro
cobre as consultas.

São 133 verificações, agrupadas por família: contadores do dashboard,
`SUM(CASE ...)` na mesma consulta, JOIN e anti-join, agrupamento e ordenação,
data/hora/rede, escrita do poller (UPSERT, `LAST_INSERT_ID`), metadados e
sessão/transação.

Um teste que só checa `mysql_query() == 0` não vê a falha cara. Foi
exatamente essa diferença que expôs, na primeira execução, um defeito que a
evidência de produção não tinha pego: **`LAST_INSERT_ID()` parava de ser
reportado a partir da quinta tabela com `AUTO_INCREMENT` do banco**. O
caminho do INSERT consultava o catálogo de geradores com um vetor local de
quatro posições; da quinta tabela em diante o campo não era encontrado, o ID
era gerado corretamente no disco e o cliente recebia zero — em silêncio. Com
118 tabelas, isso valia para quase todo o Observium. A correção trocou o
inventário por uma consulta dirigida (`Tsql_auto_field`), que também evita um
`open`+`flock` de `.seq` por tabela a cada linha inserida.

## Compatibilidade ainda pendente

O Observium atual opera com as formas SQL verificadas, mas isso não equivale a
paridade integral com MySQL/MariaDB.

Fechados desde a auditoria de 2026-08-27, todos cobertos por
`make observiumquerycheck`:

- `ORDER BY` sobre agregado escrito diretamente (`ORDER BY COUNT(*) DESC`),
  inclusive quando o agregado **não** está no `SELECT` — a forma de todo
  top-N em PHP;
- `MIN()`/`MAX()` sobre coluna de texto, que antes devolvia `0` em silêncio;
- `SET [SESSION|GLOBAL] TRANSACTION ISOLATION LEVEL`: `READ COMMITTED` e
  `READ UNCOMMITTED` são aceitos; `REPEATABLE READ` e `SERIALIZABLE` são
  **recusados com erro 1235**, e não aceitos e ignorados. `START TRANSACTION
  WITH CONSISTENT SNAPSHOT` também passou a recusar. `mysqldump
  --single-transaction` continua indisponível, mas agora falha dizendo por
  quê, em vez de produzir algo com cara de snapshot;
- `SHOW [FULL] PROCESSLIST`, com a listagem atravessando todos os workers, e
  `KILL [CONNECTION|QUERY] <id>`, inclusive de conexão ociosa em outro worker;
- **id de conexão único no servidor.** Era um contador por worker começando em
  zero: com quatro workers, quatro conexões se chamavam `1`. A coluna `Id` do
  `SHOW PROCESSLIST` era ambígua e o `KILL` derrubava a primeira que casasse —
  em teste, a própria sessão que pediu. `CONNECTION_ID()` também devolvia a
  constante `1`;
- **`HAVING` sobre `DECIMAL` e sobre texto.** Comparava dois inteiros crus: o
  acumulador de `DECIMAL` guarda inteiro escalado e o literal passava por
  `atol`, então `HAVING SUM(v) > 2.0` comparava `80 > 2` e devolvia **todos**
  os grupos; em texto os dois lados viravam `0` e o filtro eliminava tudo.
  `COUNT` e agregados de coluna inteira sempre estiveram certos, que é por que
  o defeito durou. `HAVING ... IS NULL` também não funcionava;
- **`HAVING` escolhia o agregado errado.** O argumento era descartado, então
  `HAVING SUM(b)` casava com `SUM(a)` quando as duas estavam no `SELECT` — o
  filtro rodava sobre a coluna errada, sem erro. `COUNT(DISTINCT x)` no
  `HAVING` também passou a ser aceito;
- `ANALYZE`/`OPTIMIZE`/`REPAIR TABLE` com a resposta padrão do MySQL
  (`Msg_type` = `note`), em vez de erro de sintaxe;
- **`HAVING` sobre agregado fora do `SELECT`** — `SELECT g FROM t GROUP BY g
  HAVING COUNT(*)>1`, a forma que um relatório escreve quando não quer a
  contagem na saída. A condição monta a própria árvore de agregação, sem
  coluna oculta. Coluna não agregada segue recusada;
- **`HAVING` sem `GROUP BY` era ignorado.** O ramo de grupo único nunca
  consultava o filtro: `SELECT ... HAVING COUNT(*)>99` devolvia a linha
  assim mesmo. Sem `HAVING`, o agregado sobre conjunto vazio continua
  devolvendo uma linha com zero.

- **Crash em `ALTER TABLE ... DROP PRIMARY KEY`.** Era um *use-after-free*:
  todo sítio que monta o descritor-modelo (`want`) faz cópia **rasa** dos
  `Tvar`, e dois recursos por campo — o descritor do arquivo externo (`varfd`)
  e o buffer temporário de varlen (`var_tmp`) — passavam a ser fechados duas
  vezes. Só disparava com coluna varlen **já materializada** (`var_tmp` nasce
  na primeira leitura do valor), então o mesmo `ALTER` passava numa tabela
  recém-criada e derrubava o worker depois de um `SELECT` sobre a coluna — o
  que fazia a falha parecer vir do comando **seguinte** (`DROP TABLE`). Havia
  nove sítios de montagem e só um neutralizava esses campos; a invariante
  passou a ser imposta num ponto só, em `Tdb_schema_replace`. Com isso
  `make dialetocheck` foi de **324/396 (81%) para 396/396 (100%)**.

- **Espera por transação alheia sem prazo.** Um comando que precisasse do banco
  enquanto outra conexão o mantinha em transação ficava estacionado **para
  sempre** — sem erro, sem log e sem fim. Agora vence em `SCHIPMY_LOCK_WAIT`
  (padrão 50 s, o de `innodb_lock_wait_timeout`) com erro **1205**. Era o que
  travava `make schemaworkerscheck`.

- **`LIKE` ignorava caixa no dialeto PostgreSQL.** `ILIKE` tinha entrado como
  apelido de `LIKE`, porque o comparador do motor já ignorava caixa sempre —
  então os dois coincidiam e `LIKE` devolvia linhas a mais, em silêncio. Agora
  a sensibilidade sai do operador **e** do dialeto: pela porta MySQL os dois
  continuam ignorando (é a colação padrão de lá, e o Observium conta com
  isso); pela porta PostgreSQL só `ILIKE` ignora.

- **`DROP TABLE` corrompia a linha de catálogo de OUTRA tabela.** Era a
  origem, até então desconhecida, da "linha fantasma" de nome vazio que
  derrubava o worker ao abrir o banco. Reprodução: criar 3 tabelas, derrubar
  2, criar 2 (que reaproveitam os slots), criar e derrubar mais uma — uma das
  reaproveitadas ficava inalcançável.

  A lista de registros livres mora **dentro dos próprios registros apagados**:
  `Tflat_deleted_add()` grava o ponteiro "próximo" nos bytes do registro que
  está na cauda. O catálogo grava a linha da tabela num recid **escolhido**
  (`Tdb_write(db->ptable, cnt)`), sem passar por `Tflat_flg_newrec` e portanto
  sem desenfileirar o slot — então um slot reaproveitado seguia listado como
  livre, e o `DROP` seguinte escrevia por cima de uma linha viva. As linhas de
  campo usam `Tflat_flg_newrec` e por isso nunca corromperam.

  Corrigido nas duas pontas: `Tflat_writerec()` desliga o slot da lista ao
  gravar num recid explícito, e `Tflat_deleted_add()` recusa escrever numa
  cauda que não esteja livre — este segundo é reparo para imagens **já**
  corrompidas em campo, que sem ele continuariam perdendo uma tabela por
  `DROP`. Regressão em `make createdbcheck`.

- **`SHOW TABLES` listava buracos de catálogo como linha em branco.** Um
  `DROP TABLE` de tabela que não era a última deixa o slot vazio até um
  `CREATE` reaproveitá-lo, e a listagem trazia uma linha sem nome. Era
  cosmético, mas foi o que disfarçou a perda de tabela acima: a linha em
  branco parecia ser a tabela corrompida. Vale também para
  `information_schema.tables`.

- **Dicas de índice recusavam a consulta inteira.** Visto no log de produção
  como `nao suportado a partir de 'INDEX'`. `USE`/`FORCE`/`IGNORE` não são
  palavras-chave, então em `FROM t USE INDEX (x)` o `USE` virava alias e o
  `INDEX` sobrava. Agora são consumidas e ignoradas — elas são advisórias no
  próprio MySQL e este motor tem planejador próprio, então o resultado é o
  mesmo. Um alias legitimamente chamado `use` continua valendo.

Restam, de maior prioridade prática:
- semântica completa de isolamento/locks de linha/deadlock e DDL transacional;
- **CTE**: a forma não recursiva de uma cláusula com projeção passou a valer
  (`WITH x AS (Q) SELECT campos FROM x`), reescrita para tabela derivada.
  Continuam de fora, **recusadas com mensagem** e não ignoradas: cláusula
  externa (`WHERE`/`ORDER BY`/`GROUP BY`/`LIMIT` depois do `FROM x`), CTE em
  `JOIN`, mais de uma CTE e `WITH RECURSIVE`. Todas exigem materializar o
  resultado intermediário, que o motor ainda não tem;
- funções de janela, `CHECK` constraints, views e colunas geradas;
- PostgreSQL: `schemas` além de `public`, operadores de array e de JSONB
  (`->`, `->>`, `@>`) e um `pg_catalog` mais amplo. Já entraram o cast `::`,
  `||`, `ILIKE`, `ON CONFLICT`, `DISTINCT ON` e a divisão inteira — ver as
  seções 10.1 e 10.2 do MANUAL.

## Defeitos que só o syslog de produção revelou (2026-08-28)

Quatro defeitos apareceram no syslog do host de produção e nenhum deles era
alcançável pelas suítes de então. O padrão vale mais que os casos: **a carga
real exercita formas que nenhum teste sintético gerou**, e a linha
`schipmyserverd.c:1283: SQL recusado:` é a fonte que os expõe, porque nomeia a
operação, o banco e o motivo.

| Sintoma no log | Causa | Correção |
|---|---|---|
| `nao suportado a partir de 'INDEX'` | `USE`/`FORCE`/`IGNORE INDEX` não são palavras do lexer, então `USE` virava alias e `INDEX` sobrava | `sql_skip_index_hints()` (0.3.5) |
| `expressao complexa demais: ','` | cada item de `IN (...)` custava três nós do plano e estourava `SQL_MAX_NOS` | lista literal de inteiros vira um nó com vetor ordenado (0.3.6) |
| `falha ao iniciar statement atomico` | o laço de repetição desistia por uma segunda checagem depois do fato | decisão passa a usar `_db_erro_cod`, a causa do próprio `Tdb_begin()` (0.3.8) |
| `')' esperado no USING`, `campo esperado no ON`, `expressao esperada: '0a320064'` | `USING` de uma coluna só, `ON` sem parênteses, hexadecimal fora de `INSERT VALUES` | três correções no parser (0.3.9) |

O terceiro merece registro à parte pelo volume: **1.624 recusas em duas horas**,
quase todas `falha ao iniciar statement atomico`. Era escrita do Observium
sendo perdida. Depois da correção, 3h12min de operação deram **116 disputas
absorvidas e zero recusas** — a disputa continua acontecendo, e agora é
absorvida pela repetição em vez de virar erro.

### Como conferir

```sh
T=$(systemctl show schipmyserverd -p ActiveEnterTimestamp --value | cut -d' ' -f2)
journalctl -u schipmyserverd --since "$T" | grep "SQL recusado" \
  | sed 's/.*usuario=.observium.: //' | sort | uniq -c | sort -rn
```

`dbschip.c(949)` aparecendo **sem** `SQL recusado` junto é o comportamento
correto: disputa de posse sendo absorvida. Os dois juntos significam que os 5 s
de repetição não bastaram.

## Chaves estrangeiras do Observium não estão registradas (2026-08-28)

A partir da **0.3.15** o servidor guarda o metadado de `FOREIGN KEY` e o mostra
em `SHOW CREATE TABLE` — mas **só do que for declarado a partir dali**. O
esquema do Observium foi importado antes disso, então as constraints foram
validadas e descartadas, e o banco de produção **não tem nenhuma registrada**:

```sh
ls /var/lib/schipmyserver/observium/sets/fkey   # nao existe
```

Isso importa por duas razões. Um `mysqldump` do banco atual sai **sem as
constraints declaradas** — uma migração para outro servidor perderia as 275.
E o inventário de órfãos, que é o passo obrigatório antes de qualquer
imposição de integridade, não tem de onde sair.

**Como registrar.** Reimportar o dump do esquema num servidor 0.3.15 ou mais
novo grava tudo: a FK declarada dentro do `CREATE TABLE`, que é a forma que o
`mysqldump` emite, passa a ser guardada. Verificado ponta a ponta no
`make dumpcheck`. Para o banco que já existe, sem reimportar, basta reaplicar
as declarações:

```sql
ALTER TABLE <filho> ADD CONSTRAINT <nome> FOREIGN KEY (<col>)
  REFERENCES <pai> (<col>) ON DELETE CASCADE;
```

O `ALTER` valida o alvo, cria o índice local e agora **grava o metadado**. Não
impõe a restrição, então reaplicar é seguro para dado existente: nenhuma linha
é recusada nem apagada.

## Manutenção dos arquivos `.var` (2026-08-24)

Campos `VARCHAR`/`TEXT` que excedem o prefixo inline usam o arquivo externo
`<tabela>.<campo>.var`. Cada bloco agora registra sua **capacidade alocada**:
uma atualização menor pode reutilizar o mesmo bloco, e uma maior recebe novo
bloco. O formato anterior é compatível, pois seus blocos tinham capacidade
igual ao comprimento.

Em transação, a reutilização salva os bytes anteriores no undo em memória; um
`ROLLBACK` restaura a cauda externa e a imagem do registro. Fora de transação,
o motor conserva copy-on-write. Não remova arquivos `.var` manualmente: os
registros contêm offsets para eles.

Antes da conversão foram preservados e validados
`/root/observium-pre-varcap-20260824-222801.sql.gz` no `cli000-px` e
`/root/zabbix-pre-varcap-20260824-222844.sql.gz` no `subspace`. A conversão
foi feita com o banco fora do ar, não por remoção/reimportação:

```bash
SCHIP_DBROOT=/var/lib/schipmyserver dbschip-admin -d <banco> -o trim
```

No Observium,
o procedimento liberou 599.314.761 bytes; `snmp_errors.oid.var` passou de
535.470.587 para 202.832 bytes e os valores foram conferidos após a volta do
serviço. No Zabbix, liberou 17.291.720 bytes.

`mysqldump --single-transaction` ainda não é um snapshot válido contra este
motor: ele exige `REPEATABLE READ`, isolamento que a SchipDB não anuncia nem
finge aplicar. Para backup lógico atual use `--skip-lock-tables` e trate o
resultado como cópia lógica; para consistência estrita, pare os escritores ou
use uma janela de manutenção.

### Proteções contra crescimento de varlen

O executor agora abre uma transação curta quando `INSERT`/`REPLACE`/UPSERT
escreve uma coluna varlen, além do caso anterior de triggers. Isso permite
reutilizar a cauda do valor sem comprometer o rollback; a regressão está em
`make transwirecheck` (47 verificações).

A investigação do crescimento residual encontrou a causa direta em
`snmp_errors.oid.var`: o parser cria valores temporários para literais de
`WHERE`, por exemplo o `oid` consultado pelo Observium. O caminho de varlen
tratava esse valor temporário como persistente e anexava uma cópia à cauda a
cada consulta. Valores com `Tvar_flg_tmp` agora ficam somente em memória e
usam um marcador que o leitor reconhece, sem tocar no arquivo `.var`.
Na ocorrência foram encontrados 434.789 blocos (58.543.384 bytes) para cerca
de 1.925 linhas reais. Após instalar a correção e executar `trim`, foram
liberados 65.374.477 bytes; o arquivo ficou em 209.024 bytes e permaneceu
inalterado na verificação posterior, com o serviço ativo.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

