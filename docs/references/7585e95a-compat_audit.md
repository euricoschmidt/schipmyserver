<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Auditoria diferencial SQL

Estado observado em 2026-09-06: instalado no subspace e observium o pacote oficial
`0.3.81`. As referencias a versoes e pendencias anteriores abaixo sao historicas.

## Auditoria e Validação: Suporte a Nós de 32 bits na Schiptree (`rec32`) e Testes de Integridade (2026-09-06)

- Introduzido suporte a nós compactos de 32 bits no `libschiptree` (`Tschiptree_flg_rec32` / `Tschiptree_setup_rec32`), reduzindo as células de nó em disco de 32 bytes para 16 bytes.
- Diagnóstico e correção crítica no `libschiptree` (`Tschiptree_map_init` em `schiptree.c`):
  - Na versão preliminar, `m->recsize` recebia 16B ou 32B dependendo de `setup & Tschiptree_setup_rec32`.
  - Como tabelas planas de dados (`.db`) passam por `Tschiptree_map_init` através de cast de ponteiro, essa atribuição sobrescrevia indevidamente o tamanho de registro (`recsize`) de arquivos de dados, corrompendo a leitura do catálogo relacional (`k != nf` / `Unknown database`).
  - A atribuição foi corrigida para permanecer unicamente em `Tschiptree_open`, garantindo isolamento estrito entre arquivos de dados planos e arquivos de índice.
- Nova suíte de testes de integridade estrutural e funcional `rec32check` (`test/rec32check.c` e `make rec32check`):
  - 29 verificações cobrindo:
    1. Criação e autodetecção de nós 32-bit (`recsize=16`) vs 64-bit (`recsize=32`).
    2. 2.000 point lookups conferidos com 100% de integridade (chaves simples e duplicatas com sufixo Little-Endian).
    3. Rejeição segura de `recid > INT32_MAX` (ex.: 3.000.000.000) em 32-bit com retorno `Tschiptree_erro` sem corrupção da árvore; aceitação e busca correta em 64-bit.
    4. Reciclagem de nós de 16B na free-list (500 DELETEs seguidos de 500 INSERTs sem crescimento de nós).
    5. Verificação física de tamanho em disco: economia exata de 50,0% no arquivo `.idx` (7,48 MB vs 14,96 MB em 500k chaves).
    6. Validação SQL transacional via protocolo MySQL wire (SELECT WHERE, SELECT BETWEEN, JOIN entre tabelas 32-bit e 64-bit, UPDATE, DELETE).
- Execução no ambiente de produção `root@subspace`:
  - `rec32check`: 29 de 29 verificações aprovadas (100% OK, 0 falhas).
  - `stress_concurrent` (8 writers + 8 readers simultâneos, 2.000.000 de chaves, 2 rodadas completas): 100% aprovado, 0 recids errados (`wrong=0`), 0 leituras inconsistentes (`torn=0`), validação estrutural perfeita por `Tschiptree_check`.
  - DDL SQL SchipMySQL: comprovado em produção que `CREATE TABLE` e `CREATE INDEX` criam índices em 32-bit (`rec32`) por padrão (`setup: 0x40` para PK e `setup: 0xc8` para secundárias).
  - Regressão relacional: `make dialetocheck` (506/506 OK), `sqlcheck` (784/784 OK), `pgcheck` (264/264 OK), `transcheck` (43/43 OK) e `joinncheck` (27/27 OK) sem qualquer regressão.

## Versão oficial: 0.3.81 (2026-09-06)



- Consolidada versão oficial 0.3.81 trazendo desduplicação de código, lazy allocation
  de recursos por conexão (redução de 42% no RSS observável de conexões ociosas MySQL,
  de ~1,71 MB para ~0,98 MB por conexão ociosa), chunking em streams de buffers e
  reuso de buffer em resultados.
- Correção de tipagem de intro/meta (`Srv_selitem.tipo`), zerando regressão de `createdbcheck`.
- Correção de subconsultas com parênteses em `sql_exec_set`, zerando regressão de `sqlcheck`.
- Paridade de 100% no `make dialetocheck` (506 de 506 testes aceitos, 0 faltam, 0 divergem): validação de paridade em CTEs com ORDER BY/GROUP BY externos, JOIN de CTEs, CTEs múltiplas e WITH RECURSIVE, além de desduplicação de colunas repetidas em `USING (...)` compatível com MariaDB.
- Pacote `schipmyserver_0.3.81_amd64.deb` gerado e instalado via dpkg em produção
  no subspace e no observium, preservando arquivos de configuração e serviços ativos.

## Triagem corrigida: compat15 (2026-09-06)

- PREPARE: a consulta de prova usa um literal numerico positivo, que cabe
  em LIMIT/OFFSET e nao produz ordinal zero em ORDER BY. Valores reais
  continuam validados no EXECUTE; limites negativos e colunas inexistentes
  continuam recusados. O parser aceita `tables` depois do qualificador em
  `information_schema.tables`, resolvendo a falha nos dois protocolos.
- NOT NULL: INSERT passa pelo mesmo tratamento de modo de sql_literal_store.
  STRICT e PostgreSQL recusam NULL explicito com MySQL 1048/23000 e PG
  23502. No modo permissivo, numericos/texto recebem o default implicito
  do tipo; colunas omitidas preservam o DEFAULT declarado. Testes verificam
  INSERT simples/multiplo, UPDATE, valores, SQLSTATE e atomicidade.
- Excecao intencional: INSERT de UMA linha com NULL explicito continua
  permissivo sem STRICT, para preservar o contrato legado documentado do
  Observium. Isso diverge do MySQL real; nao deve ser contado como MATCH
  em uma auditoria diferencial. O fluxo real do Observium nao foi exercitado
  nesta etapa, apenas sua regressao SQL documentada.
- forupdcheck: substituido o controle negativo que exigia perda de dados
  por verificacoes de espera de BEGIN, liberacao no COMMIT e leitura do
  valor confirmado. Falhas SQL e de processos filhos agora reprovam o teste.
  Nenhuma alteracao no bloqueio do motor: a serializacao por banco continua.
- pg_dump -t/-T: expansao de nomes/padroes/schema para OIDs; atributos,
  defaults, indices e triggers respeitam a lista de relacoes solicitada.
  COPY preserva qualificacao e aspas, inclusive o ponto em `"Dump.Mixed"`.
  A nova suite `make pgdumpselectcheck` usa pg_dump/psql reais, cobrindo nome
  exato, schema, curinga, exclusao, nome citado, ausencia, dump completo e
  restauracao de dados com CHECK NOT VALID.
- Build: dependencias de bibliotecas respeitam SCHIP_LIB, permitindo testar
  em diretorio isolado sem deixar o executavel ligado a uma biblioteca antiga.
  A biblioteca SQL estatica do SDK e o build padrao tambem foram atualizados.

Validacao local: 784 verificacoes SQL, 264 PostgreSQL, 98 DML, 72 PREPARE,
10 prepared statements binarios e 5 de concorrencia, sem falhas.
pgdumpcheck e pgdumpselectcheck passaram. Logs em `/tmp/compat-fix-sql-final.log`,
`/tmp/compat-fix-pg-final.log`, `/tmp/compat-fix-dml.log`,
`/tmp/compat15-default-prep.log`, `/tmp/compat-fix-stmt.log`,
`/tmp/compat-fix-forupd.log`, `/tmp/compat15-pgdump.log` e
`/tmp/compat15-dump-final.log`.

Pacote `0.3.80+compat15` instalado via dpkg no subspace, preservando o hash
do arquivo de configuracao. Os servicos SQL e Zabbix permaneceram ativos
apos a atualizacao. O binario instalado passou novamente as 72 verificacoes
PREPARE, 98 DML e pgdumpselect em bases temporarias separadas da producao.
Logs no subspace: `/tmp/compat15-installed-checks.log` e
`/tmp/compat15-checks/`. Observacao de CPU por /proc em tres intervalos de
20 s: maximo de 0,25% por processo, sem saturacao nessa janela. Isso nao
constitui prova de ausencia de SIGSEGV ou de futuras falhas de indices.
Na base de producao `zabbix_pg` (configurada no Zabbix), o item 71091
continuou retornando `FS [/]: Get data` nos dois protocolos. CHECK TABLE
de item_rtname e item_rtdata retornou OK. Log no subspace:
`/tmp/compat15-production-checks.log`.

Estado: falhas reproduzidas desta triagem corrigidas, com a excecao legada
explicitada acima. A serializacao por banco e os limites dos provedores de
catalogo continuam; compatibilidade SQL total nao esta declarada. Os 377
casos diferenciais historicos nao foram repetidos integralmente neste lote.

O diagnostico anterior e suas ressalvas estao em [compat_review.md](3d90e565-compat_review.md).

## Incidente dos dois workers a 100% (2026-09-06)

O compat12 e o pacote anterior 0.3.80 apresentaram o problema. Restaurar
0.3.80 nao resolveu: os workers voltaram a saturar. A captura de pilha e
da consulta mostrou um IN nao correlacionado do Zabbix, com uma juncao
de triggers/functions/items/item_discovery executada novamente para cada
trigger externo. As copias de cursor tambem reabriam indices: cada abertura
aumentava indevidamente o arquivo e repetia fallocate sobre o arquivo.

O compat13 materializa uma vez por instrucao o IN escalar numerico
independente, preservando NULL/NOT IN e impedindo reutilizacao do resultado
entre instrucoes. A biblioteca de indices arredonda corretamente o tamanho
do mapeamento e evita pre-alocacao quando o arquivo ja tem espaco, mantendo
a extensao sem truncar escritores concorrentes. Tambem foi corrigida a
resolucao de referencias externas nao qualificadas, como objectid na
consulta de problemas do Zabbix.

Validacao local: 771 verificacoes SQL e 253 PostgreSQL sem falhas;
377 casos diferenciais, 332 MATCH e 45 BOTH_ERROR, sem divergencias.
Teste com 10.000 triggers externos e quatro tabelas internas: 0,092 s,
100 resultados; apos inserir outra correspondencia, 101 resultados em
0,092 s. Testes de indices: 32 reaberturas sem crescimento; duas rodadas
de 100.000 registros com quatro escritores e quatro leitores, integras.
Logs em `/tmp/compat13-final-check.log`, `/tmp/compat13-replay2.log`,
`/tmp/compat13-membership-load.log` e `/tmp/compat13-stress.log`.

No subspace, os servicos SQL e Zabbix estao ativos. CHECK TABLE de
item_rtname/item_rtdata retornou OK; o item 71091 conserva
`FS [/]: Get data`. Tres janelas de 60 segundos, amostradas a cada 10 s,
mostraram no maximo 0,4% de CPU por worker; nao houve recorrencia do erro
objectid no log observado. Valgrind sobre as 771 verificacoes: zero erros,
nenhum vazamento (`/tmp/compat13-valgrind.log`). Auditoria instalada concluida:
381 casos, 335 MATCH e 46 BOTH_ERROR, sem divergencias. PostgreSQL:
179 MATCH/27 BOTH_ERROR; MySQL: 156 MATCH/19 BOTH_ERROR. Logs e resultados
em `/tmp/compat13-installed-audit.log` e `/tmp/compat13-installed-audit.json`.
CPU: `/tmp/compat13-production-cpu.log`, `/tmp/compat13-production-cpu2.log`
e `/tmp/compat13-production-cpu3.log`.

## Fechamento solicitado (em andamento)

### Etapa compat14 (instalada e verificada)

- CHECK: ADD CONSTRAINT ... NOT VALID, ADD CHECK sem nome e VALIDATE
  CONSTRAINT; o estado persiste no catalogo SCHCK001 sem alterar o tamanho
  do registro. NOT VALID protege novas gravacoes e adia apenas a verificacao
  dos dados anteriores. VALIDATE e transacional, incluindo rollback do estado.
- information_schema.check_constraints executa projecao, WHERE, ORDER BY,
  LIMIT e agregacao pelo motor SQL nos dois protocolos. pg_constraint tem
  esse caminho para consultas de CHECK com filtro contype='c'; as consultas
  pg_get_constraintdef/pg_dump continuam no provedor especifico.
- Booleanos de CAST/UNION e o tipo PostgreSQL name preservam seus tipos
  no protocolo. O sqlsmoke agora depende tambem da biblioteca SQL estatica,
  evitando executar testes ligados a uma versao anterior da implementacao.

Comparacao nova contra referencias reais: 13 casos, 10 MATCH e 3 BOTH_ERROR,
sem divergencias (`/tmp/compat14-check-catalog.json`). Regressao dos 377 casos
anteriores sem divergencias (`/tmp/compat14-replay.log`). pg_dump/psql
preservou NOT VALID, uma linha antiga invalida e a rejeicao de novo INSERT
invalido (`/tmp/compat14-nv-roundtrip2.log`). O teste da consulta que saturava
os workers continua em 0,093--0,094 s para 10.000 linhas externas.

Limites que permanecem explicitos: o novo provedor aceita ate 256 CHECKs
visiveis por consulta; os demais catalogos e pg_constraint sem filtro de
CHECK ainda usam os provedores anteriores, nao um catalogo SQL completo.
O teste de pg_dump com selecao -t nv_dump nao encontrou a tabela; o dump
completo e a restauracao passaram. Essa selecao por padrao ainda precisa
de correcao. As anotacoes seguintes sao o historico dos lotes anteriores.

Suites locais finais: 784 verificacoes SQL, 261 PostgreSQL, 43 transacionais
e 28 JDBC, sem falhas; dumpcheck passou. Valgrind sobre os 784 casos:
zero erros e nenhum vazamento. Pacote instalado via dpkg no subspace,
com os servicos SQL e Zabbix ativos. Logs locais em
`/tmp/compat14-final-suites.log`, `/tmp/compat14-pgcheck4.log` e
`/tmp/compat14-valgrind.log`; verificacoes instaladas em
`/tmp/compat14-installed-check.log` e `/tmp/compat14-production-cpu.log`.
Os 13 casos novos passaram tambem no pacote instalado (10 MATCH,
3 BOTH_ERROR). CHECK TABLE de item_rtname/item_rtdata retornou OK e
o item 71091 manteve sua descricao. A janela de 60 s de observacao
de CPU nao mostrou recorrencia dos workers saturados.

O usuario ampliou explicitamente o fechamento para TODOS os recursos
listados, alem das divergencias reproduzidas. A resposta anterior que
resumia as pendencias a metadados e LAG/LEAD estava incompleta.

Base de comparacao completa do compat11: `/tmp/compat12-before.json`
(243 casos no arquivo salvo; 124 PG e 119 MySQL). Falhas de preparacao e recusas de recursos
validos continuam pendencias, nao excecoes aprovadas.

Escopo restante a verificar/implementar:

- Validacao: divisao/conversao, agrupamento, NOT NULL, CHECK, datas,
  nomes citados, WHERE booleano, PREPARE e alvo de ON CONFLICT.
- Metadados: VARCHAR/TEXT, texto calculado longo, escalar vazio,
  GREATEST com NULL e nomes de agregados MySQL.
- SQL: FULL/NATURAL JOIN, IN correlacionado, construtores de linha,
  CTE recursiva, LATERAL, FILTER, JSON/arrays, UPDATE FROM,
  ON DUPLICATE KEY UPDATE e SAVEPOINT.
- Dialeto MySQL: <=>, XOR, BINARY, ANSI_QUOTES e PIPES_AS_CONCAT.
- Limites: mais argumentos/chaves de ordenacao, FETCH WITH TIES e
  contagens calculadas; composicoes de operadores de conjunto.
- Janelas: deslocamentos calculados, projecao com estrela/DISTINCT e
  expressoes, janelas nomeadas, quadros com deslocamento/EXCLUDE,
  COUNT(DISTINCT), composicoes com CTE/derivadas e IGNORE NULLS.

As alteracoes locais deste fechamento ainda nao foram publicadas. O pacote
instalado permanece compat11 ate completar a validacao do proximo lote.

Repeticao local em 2026-09-05, antes da validacao do alvo de ON CONFLICT:
203 MATCH, 28 BOTH_ERROR, 8 REJECTS_VALID, 3 SETUP_GAP e 1 ACCEPTS_INVALID.
Este resultado usa as referencias salvas; nao substitui a auditoria final
contra os servidores de referencia nem a verificacao do pacote instalado.
IN correlacionado, JSON/arrays basicos, PREPARE com coluna inexistente e
ON DUPLICATE KEY UPDATE com VALUES(coluna) passaram nessa repeticao.
As suites locais imediatamente anteriores passaram 486 verificacoes SQL
e 244 verificacoes PG. Os recursos adicionais do escopo acima continuam
pendentes ate implementacao e testes especificos.

Atualizacao em 2026-09-06: a repeticao dos 243 casos salvos chegou a
209 MATCH, 29 BOTH_ERROR, 3 REJECTS_VALID e 2 SETUP_GAP. Restam nesse
conjunto CTE recursiva (ambos os dialetos), CHECK (ambos) e LATERAL (PG).
O conjunto adicional de recursos, agora permanente em compat_audit.py,
passou 41 MATCH e 6 BOTH_ERROR contra as referencias reais. Cobre joins
FULL/NATURAL/USING, construtores de linha, arrays/JSON, SAVEPOINT e UPDATE
FROM. As ultimas suites passaram 586 verificacoes SQL, 246 PG e 43 de
transacao. Valgrind sobre sqlsmoke: zero erros e nenhum bloco pendente.
Esses resultados ainda nao encerram os demais recursos do escopo, nem
substituem a validacao final do pacote instalado.

CHECK, em validacao local em 2026-09-06: implementados catalogo persistente
por tabela, CREATE/ALTER ADD/DROP, validacao dos registros existentes e de
INSERT/UPDATE pela API nativa, NULL permitido no predicado e rollback do
catalogo. Insercoes de varias linhas e atualizacoes com CHECK usam rollback
da instrucao tambem dentro de transacoes ja abertas. O SHOW CREATE MySQL e
as consultas de CHECK do pg_dump/psql exportam as definicoes; round-trip de
ambos os formatos passou, com erros MySQL 3819 e PG 23514 e recuperacao da
conexao. Reinicio do servidor preservou a restricao.

Os 243 casos salvos passaram a 209 MATCH, 31 BOTH_ERROR e 3 REJECTS_VALID:
restam CTE recursiva em ambos os dialetos e LATERAL em PG nesse conjunto.
A comparacao ampliada, com seis novos casos de CHECK, passou 43 MATCH e
10 BOTH_ERROR contra as referencias reais. Suites locais: 650 SQL, 248 PG
e 43 de transacao, incluindo tabela nativa sem Nullmap. Valgrind sobre os
650 casos: zero erros e zero blocos pendentes. Ainda faltam os
demais recursos do escopo inicial e ampliar CHECK para composicoes de DDL,
NOT VALID/VALIDATE e consultas genericas de information_schema/catalogos.
Nenhum pacote novo foi instalado nesta etapa.

Atualizacao local em 2026-09-06: CTEs recursivas e multiplas, LATERAL
correlacionado e tabelas derivadas agora usam relacoes temporarias por
consulta. A repeticao dos 243 casos salvos passou 212 MATCH e 31 BOTH_ERROR.
Foram acrescentados FETCH WITH TIES, contagens calculadas, janelas nomeadas,
projecoes com estrela/DISTINCT, expressoes de janela, quadros ROWS/RANGE/GROUPS
com deslocamento e EXCLUDE, FILTER, COUNT/SUM DISTINCT e IGNORE NULLS.
Tambem foram implementadas composicoes de UNION/INTERSECT/EXCEPT, incluindo
ALL e ramos parentetizados com limites proprios. Esses recursos ainda estao
em comparacao ampliada contra as referencias; nao constituem declaracao
de compatibilidade integral nem validacao do pacote instalado.

Suites do lote: 732 verificacoes SQL, 248 PostgreSQL e 43 de transacao,
sem falhas (`/tmp/compat12-filter-tests.log`). Valgrind nos 732 casos:
zero erros e nenhum vazamento (`/tmp/compat12-set-valgrind.log`). A primeira
comparacao ampliada encontrou falhas de nomes em expressoes de janela,
corrigidas localmente; a repeticao e as coercoes entre tipos dos operadores
de conjunto permanecem em andamento. O pacote instalado continua compat11.

`compat_audit.py` compara cada dialeto do SchipMyServer com sua referencia:
PostgreSQL para a porta PG e MySQL/MariaDB para a porta MySQL. Requer Python,
`psycopg2` e `pymysql`. Para verificar o classificador sem servidores:

```sh
python3 test/compat_audit_test.py
```

Crie previamente uma base descartavel `sql_audit_*` em cada servidor. A
auditoria recria as tabelas `ca_a`, `ca_b`, `ca_c` e `ca_mut` nessa base.
Use o pacote `.deb` instalado no subspace como servidor sob teste.

```sh
python3 test/compat_audit.py --db sql_audit_20260905 --output /tmp/audit.json
```

As portas padrao sao 16416 (Schip PG), 16316 (Schip MySQL), 16432
(referencia PG) e 16306 (referencia MySQL), todas em localhost. Podem ser
alteradas pelas opcoes `--schip-pg-port`, `--schip-my-port`, `--pgref-port`
e `--myref-port`. Credenciais: `AUDIT_SCHIP_USER`, `AUDIT_SCHIP_PASSWORD`,
`AUDIT_PG_PASSWORD` e `AUDIT_MY_PASSWORD`; veja os padroes em `connect()`.

`--only ID` repete um caso sem recriar as tabelas base; as precondicoes do
proprio caso ainda sao executadas. Cada caso usa conexoes novas, preservadas
somente entre seus proprios passos. Isso impede que uma resposta malformada
ou uma sessao quebrada contamine os casos seguintes.

O JSON registra consultas, valores, nomes, tipos e erros a cada caso concluido.
Os resultados sao classificados assim:

| Status | Significado |
| --- | --- |
| MATCH | Valores e metadados coincidem |
| BOTH_ERROR | Ambos devolveram erro SQL; nao implica equivalencia dos erros |
| DATA | Valores ou quantidade de linhas afetadas diferem |
| METADATA | Valores coincidem, mas nomes ou tipos diferem |
| ACCEPTS_INVALID | Somente a referencia rejeitou a consulta |
| REJECTS_VALID | Somente o Schip devolveu erro SQL |
| SETUP_GAP | Uma precondicao falhou no Schip |
| REFERENCE_SETUP_ERROR | Uma precondicao falhou na referencia |
| CLIENT_ERROR | Falha de conexao, protocolo ou decodificacao no cliente do Schip |
| REFERENCE_CLIENT_ERROR | Falha equivalente no cliente da referencia |

`DATA` tambem pode refletir um tipo anunciado incorretamente: texto `7` e
numero `7` permanecem distintos. `CLIENT_ERROR` exige investigar o servidor
e o cliente; nao demonstra que a sintaxe SQL foi rejeitada. Referencia
indisponivel nunca conta como sucesso. O processo retorna 1 se algum caso
divergir, e 0 apenas quando todos forem `MATCH` ou `BOTH_ERROR`.

## Execucao de 2026-09-05

Pacote instalado no subspace: 0.3.80. Base: `sql_audit_20260905`.
204 casos concluidos; nenhum erro de cliente ou preparacao na referencia.
O caso `check_constraint` foi repetido depois de incluir os codigos SQL
MySQL/MariaDB a partir de 3000 na classificacao de erros do servidor.

| Status | PostgreSQL | MySQL |
| --- | ---: | ---: |
| MATCH | 26 | 31 |
| BOTH_ERROR | 4 | 5 |
| METADATA | 23 | 18 |
| DATA | 10 | 16 |
| ACCEPTS_INVALID | 14 | 6 |
| REJECTS_VALID | 23 | 20 |
| SETUP_GAP | 3 | 3 |
| CLIENT_ERROR | 1 | 1 |
| Total | 104 | 100 |

Achados prioritarios reproduzidos na porta PostgreSQL:

- `INSERT INTO ca_mut SELECT id+10,n+100,s FROM ca_mut` insere apenas uma
  das duas linhas esperadas no caso `insert_select`.
- `LENGTH(CONCAT(REPEAT('x',300),'y'))` retorna 255, contra 301 na referencia.
- `GREATEST(1,NULL,2)` retorna 1, contra 2 na referencia.
- A soma de dois `DECIMAL(20,10)` causa tentativa de decodificar
  `0.3000000000` como inteiro no cliente; reproduzida tambem na porta MySQL.

O relatorio anterior reutilizava conexoes e registrava 62 erros MySQL
`(0, '')` depois da desincronizacao. Esses erros em cascata desapareceram
com conexoes independentes. Os defeitos do servidor listados acima ainda
nao foram corrigidos por esta alteracao do auditor.

JSON completo desta execucao: `/tmp/schip-compat-audit-resumed.json`.

## Correcao de GREATEST/LEAST — 2026-09-05

Corrigido o tratamento de `NULL` em `lib/libschip/src/dbsql.c`: PostgreSQL
ignora os argumentos nulos; MySQL devolve nulo se qualquer argumento for
nulo, descartando o valor parcial. Todos os argumentos nulos continuam
produzindo nulo. Um primeiro argumento `NULL` literal tambem deixou de
forcar o tipo texto quando os argumentos restantes sao numericos.

Validacao: `make sqlcheck`, 112 verificacoes sem falhas. A regressao cobre
GREATEST e LEAST, nulo no inicio/meio/fim, todos nulos e nenhum nulo, com
e sem tabela, nos dois dialetos; verifica tambem o tipo no streaming.

Pacote `0.3.80+greatest2` instalado no subspace, servico ativo. Comparacao
pelos protocolos com PostgreSQL e MariaDB: 40 casos, zero falhas de valores.
Ainda ha 36 diferencas nos codigos de tipos anunciados em relacao as
referencias; equivalencia completa de metadados permanece pendente.
Log: `/tmp/greatest-wire-final.log`.

Naquela etapa, INSERT SELECT, texto longo e decimais ainda estavam pendentes.

## Correcao dos tres casos restantes — 2026-09-05

Resolvidos os tres casos acima:

- `INSERT ... SELECT` materializa a fonte antes das gravacoes, preservando
  todas as linhas quando origem e destino sao a mesma tabela. A copia
  tambem preserva texto longo, sem reaplicar escapes SQL aos valores.
- `CONCAT` e `REPEAT` preservam resultados acima de 255 bytes. Valores longos
  ficam em memoria da execucao SQL, com liberacao ao fim da consulta; a
  leitura de colunas TEXT/VARCHAR e a emissao pelo callback preservam esses
  valores, inclusive acima de 32 KiB. O limite por valor calculado e 16 MiB;
  excesso produz erro explicito.
- CAST para DECIMAL/NUMERIC com escala e aritmetica decimal anunciam tipo
  numerico adequado. A soma `0.1 + 0.2` deixa de ser decodificada como inteiro
  e preserva `0.3000000000` nos clientes dos dois protocolos.

`make clean` e rebuild do servidor realizados. `make sqlcheck`: 167
verificacoes, zero falhas. Casos adicionais incluem copia da propria tabela,
ORDER BY/LIMIT, NULL, erro de chave duplicada, aridade com fonte vazia,
texto de 40.001 bytes, copia desse texto a partir de coluna, consultas
repetidas, tipo decimal no streaming e UPDATE recusado sem alterar o texto.

Auditoria completa de 204 casos no pacote intermediario `0.3.80+compat1`:

| Status | PostgreSQL | MySQL |
| --- | ---: | ---: |
| MATCH | 29 | 35 |
| BOTH_ERROR | 4 | 5 |
| METADATA | 26 | 20 |
| DATA | 5 | 11 |
| ACCEPTS_INVALID | 14 | 6 |
| REJECTS_VALID | 23 | 20 |
| SETUP_GAP | 3 | 3 |
| CLIENT_ERROR | 0 | 0 |

Nenhum caso anteriormente MATCH ou BOTH_ERROR regrediu nessa auditoria.
As versoes seguintes completaram a cobertura de colunas longas e sua copia.
JSON: `/tmp/schip-compat-audit-fixed.json`.

Valgrind na suite final: nenhum acesso invalido ou uso de valor nao
inicializado registrado. Ainda reporta 937 bytes definitivamente perdidos
em 35 blocos, em rotinas de tabelas e parsing fora dos trechos alterados;
por isso a verificacao de vazamentos retorna 99. Log:
`/tmp/compat-valgrind-3.log`. Esses vazamentos e as demais divergencias SQL
da tabela acima permanecem pendentes.

A materializacao do INSERT SELECT usa memoria proporcional a fonte.
O suporte de texto longo validado aqui cobre os caminhos descritos acima;
outras funcoes e limites da engine nao foram auditados integralmente.

Pacote final `0.3.80+compat3` instalado no subspace, servico ativo. Os 20
testes finais contra PostgreSQL/MariaDB passaram: valores e linhas afetadas
coincidem, incluindo resultados de 40.001 bytes com/sem tabela, aritmetica
decimal, CONCAT/COALESCE sobre coluna TEXT e copia dessa coluna na propria
tabela. Log: `/tmp/compat-long-wire-final.log`.

## Incidente: nomes ausentes no Zabbix — 2026-09-05

A tela de dados recentes usa PostgreSQL, base `zabbix_pg`. O registro
`item_rtname.itemid=71091` continha `FS [/]: Get data` na varredura completa,
mas a busca por igualdade no indice nao o encontrava. Isso fazia o LEFT JOIN
devolver NULL, convertido em nome vazio por COALESCE.

`CHECK TABLE` confirmou estrutura invalida no indice `itemid` de
`item_rtname` e de `item_rtdata`. `hosts` e `items` passaram na verificacao.
Com Zabbix e servidor SQL temporariamente parados, os arquivos das duas
tabelas foram copiados para
`/var/backups/schipmyserver/runtime-indexes-20260905` no subspace e apenas
seus indices foram reconstruidos. Os dois servicos foram retomados.

Validacao: CHECK TABLE retorna OK nas duas tabelas; a busca por 71091 volta
a encontrar o nome; a consulta PostgreSQL do host `schip` retorna 153 itens
com flags 0/4, nenhum com nome resolvido vazio. O pacote permanece
`0.3.80+compat3`. A origem da corrupcao dos indices ainda nao foi determinada;
o backup preserva a evidencia anterior ao reparo.

## Segunda rodada: compatibilidade e memoria — 2026-09-05

A investigacao da origem da corrupcao dos indices fica por ultimo, conforme
solicitado. Esta rodada altera a engine e os protocolos:

- Libera os buffers `data`/`old` das chaves ao fechar tabelas e os SQLs de
  subconsultas ao destruir planos ou retirar planos do cache. Na transferencia
  para o cache, a propriedade dos ponteiros acompanha o plano.
- Preserva tipos e aliases ao encaminhar SELECT de literais para a engine;
  corrige tipos de inteiros, decimais, CASE, COALESCE, EXTRACT, SUM e AVG.
  Comparacoes e booleanos PostgreSQL anunciam boolean e saem como `t`/`f`.
- Aceita TRUE/FALSE e NULL em listas IN; CHAR_LENGTH conta caracteres UTF-8
  tambem no MySQL. CAST de inteiro negativo para UNSIGNED preserva os 64 bits.
- Corrige comentarios `--`/`#` do MySQL, comentarios aninhados do PostgreSQL,
  aspas duplicadas em identificadores e recusa strings/comentarios sem fechar.
- Implementa TRIM com BOTH/LEADING/TRAILING e FROM, incluindo texto longo,
  NULL e as regras distintas de conjunto de caracteres (PG) e substring (MySQL).
- Recusa coluna inexistente no lado direito do WHERE e subconsulta escalar
  com mais de uma linha ou coluna, em vez de produzir valor silenciosamente.

Validacao local: 231 verificacoes SQL e 242 verificacoes do protocolo PG,
sem falhas. Os testes de LIKE/ILIKE do protocolo passaram a exigir `f`/`t`.
O classificador da auditoria passou seus quatro testes.

Valgrind da suite ampliada: todos os blocos liberados, zero vazamentos e
zero erros. Isso encerra os vazamentos reproduzidos na rodada anterior;
nao equivale a uma prova sobre todos os caminhos do servidor em producao.
Logs: `/tmp/compat5-valgrind.log`, `/tmp/compat5-sqlcheck.log` e
`/tmp/compat4-pgcheck.log`.

Auditoria completa do lote compat4 (204 casos):

| Resultado | PostgreSQL | MySQL/MariaDB |
| --- | ---: | ---: |
| MATCH | 57 | 64 |
| BOTH_ERROR | 8 | 9 |
| METADATA | 8 | 4 |
| DATA | 0 | 3 |
| ACCEPTS_INVALID | 10 | 2 |
| REJECTS_VALID | 18 | 15 |
| SETUP_GAP | 3 | 3 |
| CLIENT_ERROR | 0 | 0 |

JSON completo: `/tmp/compat-final-audit.json`. A comparacao com a rodada
anterior encontrou uma regressao de metadados em `projection_star` MySQL:
aritmetica inteira sobre coluna precisa anunciar BIGINT. Corrigida no
compat5, preservando INT para constantes pequenas; os testes agora cobrem
ambos, expressoes compostas e tipos dos agregados.

**A compatibilidade SQL ainda nao esta encerrada.** Restam divergencias de
validacao (divisao por zero, conversao invalida, agrupamento, NOT NULL,
PREPARE e outras), metadados de VARCHAR/subconsulta vazia, modos de sessao
MySQL e recursos SQL ausentes. Entre estes estao CTE recursiva, funcoes de
janela, LATERAL e operadores JSON/arrays. A auditoria ainda retorna codigo
1 por essas divergencias; nao tratar os testes aprovados como compatibilidade
integral. Os vazamentos reproduzidos foram corrigidos; a causa da corrupcao
dos indices continua reservada para a ultima etapa.

Pacote final `0.3.80+compat5` instalado no subspace; schipmyserverd e
zabbix-server ativos. Os 121 MATCH da auditoria mais `projection_star` MySQL
foram repetidos contra o pacote instalado: **122 casos, zero falhas**, com
comparacao de valores, nomes e tipos com os resultados das referencias.
Log: `/tmp/compat5-installed-check.log`. Os 20 testes de texto longo tambem
passaram no compat4, antes do ajuste final de metadados aritmeticos MySQL.
O item `71091` continuou retornando `FS [/]: Get data` apos essa instalacao.

## Recursos novos autorizados — primeiro lote

O escopo foi ampliado para incluir os recursos ausentes, mantendo a
investigacao da corrupcao dos indices por ultimo. Este lote implementa:

- ORDER BY externo em tabelas derivadas, CTEs nao recursivas e resultados
  de UNION/INTERSECT/EXCEPT. Aceita colunas projetadas, aliases ou posicoes,
  varias chaves, ASC/DESC, NULLS FIRST/LAST, LIMIT e OFFSET. A ordenacao e
  a paginacao sao aplicadas ao resultado combinado, nao ao ultimo ramo.
- FETCH FIRST/NEXT com contagem inteira ou contagem omitida (uma linha),
  ROW/ROWS ONLY e OFFSET. No PostgreSQL, OFFSET tambem pode vir depois de
  FETCH; no dialeto MariaDB deve vir antes. LIMIT e FETCH juntos sao recusados.
- Uma camada de resultados intermediarios em `libschip/src/dbsql_rows.inc`,
  com propriedade explicita dos valores, comprimentos e metadados. O limite
  e de 64 MiB de dados armazenados por resultado; ultrapassa-lo produz erro.
  Inteiros/decimais sao comparados sem conversao a ponto flutuante.

A validacao encontrou e corrigiu dois problemas adicionais: CAST de inteiro
para inteiro perdia bits ao passar por double; e o protocolo relia o ultimo
registro fisico em vez de usar a copia de cada linha materializada. TEXT,
VARCHAR e BLOB agora usam o valor e o comprimento do snapshot. O protocolo
MySQL tambem passa a anunciar charset binario para BLOB.

Testes locais: 286 verificacoes SQL e 242 de protocolo PostgreSQL, sem falhas;
Valgrind com zero vazamentos e zero erros. Os testes cobrem valores diferentes
em cada linha, texto de 40.001 bytes, BLOB com byte zero, inteiros acima de
2^53, decimais negativos, nulos, resultados vazios e sintaxe invalida.
Logs: `/tmp/features-final-sqlcheck.log`, `/tmp/features-pgcheck.log` e
`/tmp/features-final-valgrind.log`.

Comparacao com referencias: 152 casos, sendo 150 identicos em valores,
nomes e tipos. Dois preservam divergencias anteriores de metadados:
VARCHAR PostgreSQL anunciado como text e texto calculado longo MySQL
anunciado como VAR_STRING em vez de BLOB. Seus valores coincidem. Log:
`/tmp/features-ready-compare.log`. Collations das referencias podem diferir
da ordenacao binaria da engine; este lote nao implementa novas collations.

Limites deste lote: ORDER BY externo usa colunas que aparecem na projecao;
FETCH WITH TIES e contagens calculadas ainda nao sao suportados. A contagem
maxima e INT_MAX, conforme o limite atual do plano.

Ainda nao implementados: CTEs recursivas, funcoes de janela, LATERAL,
operadores JSON/arrays e as demais extensoes apontadas pela auditoria.
A infraestrutura de resultados intermediarios esta pronta para apoiar
essas proximas etapas; nao equivale a implementa-las.

Pacote `0.3.80+compat6` instalado no subspace, com schipmyserverd e
zabbix-server ativos. A repeticao dos 152 casos no pacote instalado teve
o mesmo resultado: 150 MATCH e as duas divergencias de metadados descritas
acima, sem divergencias novas de valores. Log:
`/tmp/features-installed-compare.log`.

O limite de materializacao tambem foi exercitado localmente: uma consulta
que excede 64 MiB foi recusada e a mesma conexao continuou respondendo.
O item Zabbix `71091` continua retornando `FS [/]: Get data`. Nenhuma
reconstrucao ou investigacao adicional de indices foi feita neste lote.

## Recursos novos — segundo lote: funcoes de janela

Implementados em `libschip/src/dbsql_window.inc`: ROW_NUMBER, RANK,
DENSE_RANK, SUM e COUNT com OVER inline, PARTITION BY e ORDER BY.
O quadro padrao acumula por grupos de empate (RANGE); ROWS permite
acumular por linha. Quadros explicitos comecam em UNBOUNDED PRECEDING
e terminam em CURRENT ROW ou UNBOUNDED FOLLOWING. Sem ORDER BY, o quadro
padrao abrange a particao inteira. COUNT ignora nulos no argumento e
COUNT(*) conta todas as linhas; SUM de uma particao sem valores e NULL.

WHERE e agregacoes por GROUP BY/HAVING antecedem as janelas; ordenacao
externa e LIMIT/OFFSET sao posteriores. Varias janelas podem usar ordens
diferentes na mesma consulta. Inteiros e decimais acumulam em __int128
com verificacao de overflow, sem perder precisao ao passar por double.
SUM de double usa ponto flutuante. A materializacao mantem o limite de
64 MiB de dados por resultado. Quadros ROWS nao reexaminam todos os
empates a cada linha.

Validacao local: 329 verificacoes SQL, 242 de protocolo PostgreSQL,
zero falhas; Valgrind sem vazamentos nem erros. Comparacao de janelas
com PostgreSQL/MariaDB: 32 casos identicos em valores, nomes e tipos;
dois casos adicionais com UNION sao recusados e permanecem pendentes.
Os 152 casos de regressao preservam 150 MATCH e as duas diferencas
anteriores de metadados, sem diferencas novas. Logs:
`/tmp/window-final-sqlcheck.log`, `/tmp/window-pgcheck.log`,
`/tmp/window-final-valgrind.log`, `/tmp/window-compare.log` e
`/tmp/window-regressions-local.log`.

Limites: projecoes explicitas (sem estrela ou DISTINCT), funcoes de janela
diretamente na projecao, sem janelas nomeadas, deslocamentos de quadro,
EXCLUDE ou COUNT(DISTINCT). Expressoes que combinam a chamada de janela
com outras operacoes, janelas em UNION e composicoes com tabelas derivadas
ou CTEs ainda nao estao cobertas. ORDER BY externo requer coluna projetada,
alias ou posicao. Comparacao textual segue a ordenacao binaria existente.
Decimais que ultrapassam a capacidade do acumulador ou cuja representacao
nao pode ser processada sao recusados explicitamente.

Proximas etapas: ampliar composicoes e quadros de janela, CTEs recursivas,
LATERAL e operadores JSON/arrays. A investigacao dos indices segue por ultimo.

Pacote `0.3.80+compat7` instalado no subspace, com schipmyserverd e
zabbix-server ativos. No pacote instalado, os 32 casos de janela coincidem
com as referencias; os dois casos de UNION continuam registrados como
pendencias conhecidas (`/tmp/window-installed-compare.log`). O item Zabbix
`71091` continua retornando `FS [/]: Get data`.
Os 152 casos de regressao tambem foram repetidos no pacote instalado:
150 MATCH, as duas divergencias anteriores de metadados e nenhuma falha
nova (`/tmp/window-installed-regressions.log`). Os quatro testes do
classificador da auditoria passaram.

## Recursos novos — terceiro lote: janelas em UNION

Implementados UNION ALL, UNION e UNION DISTINCT com funcoes de janela
nos ramos SELECT. Cadeias respeitam associatividade da esquerda para a
direita, inclusive quando misturam ALL e DISTINCT. Cada ramo calcula suas
janelas antes da combinacao; ORDER BY externo e LIMIT/OFFSET operam sobre
o conjunto completo. Os nomes das colunas vem do primeiro ramo.

Os ramos sao materializados antes da emissao: aridade e tipos sao conferidos
mesmo quando um ramo esta vazio. Sao aceitos tipos iguais e promocoes entre
INT, BIGINT, decimal e double; outras combinacoes exigem CAST explicito.
A deduplicacao considera todas as colunas e o conteudo completo, incluindo
NULL, textos de 40.001 bytes e BLOB com byte zero. Valores promovidos a
double sao convertidos antes da comparacao. O limite continua sendo 64 MiB
de dados por resultado materializado; cadeias aceitam ate 64 operadores.

Dois problemas encontrados nos testes tambem foram corrigidos: metadados
de CAST AS FLOAT/FLOAT8 e a conversao de double para texto, que usava apenas
dez digitos e podia perder precisao. A representacao agora aumenta a
precisao quando necessario para reconstruir o mesmo double.

Validacao local: 364 verificacoes SQL, 242 de protocolo PostgreSQL e quatro
testes do classificador, sem falhas. Valgrind sem vazamentos nem erros.
Comparacao sequencial de janelas com PostgreSQL e MariaDB: 56 MATCH,
incluindo os dois casos de UNION anteriormente pendentes. Os 152 casos
de regressao mantiveram 150 MATCH e as duas diferencas anteriores de
metadados. Logs: `/tmp/window-union-sqlcheck.log`,
`/tmp/window-union-pgcheck.log`, `/tmp/window-union-valgrind.log`,
`/tmp/window-union-compare.log` e `/tmp/window-union-regressions.log`.

Ocorrencia separada: executar as duas rotinas de auditoria simultaneamente
no mesmo banco descartavel produziu erros de tabela ausente depois da
preparacao. A repeticao sequencial passou; a causa da interferencia entre
conexoes/DDL ainda precisa ser investigada. O log original foi preservado
em `/tmp/window-union-shared-ddl.log`; essa rodada nao conta como validacao
aprovada. Somas em double sem ordem definida tambem podem diferir no ultimo
bit entre referencias; os testes comparativos de double usam ORDER BY.
Uma verificacao simples com duas conexoes no pacote anterior, compat7,
nao reproduziu a ocorrencia (`/tmp/window-union-ddl-compat7.log`); ainda nao
ha conclusao sobre a causa ou a versao de origem.

Ainda pendentes: UNION de janelas misturado com INTERSECT/EXCEPT, ramos
parentetizados com clausulas proprias, coercoes entre outras familias de
tipos e as composicoes/quadros de janela restantes descritos no lote anterior.
CTEs recursivas, LATERAL e JSON/arrays continuam nas proximas etapas.
A investigacao da corrupcao dos indices permanece por ultimo.

Pacote `0.3.80+compat8` instalado no subspace, com schipmyserverd e
zabbix-server ativos. A validacao sequencial no pacote instalado confirmou
56 MATCH nos casos de janela e 150 MATCH nos 152 casos de regressao,
preservando apenas as duas divergencias anteriores de metadados. Logs:
`/tmp/window-union-installed-compare.log` e
`/tmp/window-union-installed-regressions.log`.
O item Zabbix `71091` continua retornando `FS [/]: Get data`.

## Correcao de concorrencia — recarga do catalogo compartilhado

A ocorrencia entre auditorias paralelas foi reproduzida e corrigida.
Quando duas conexoes do mesmo worker compartilhavam um slot de banco,
a deteccao de mudanca de esquema soltava apenas uma referencia. Como
a outra conexao mantinha o slot aberto, a busca seguinte pelo nome
reutilizava o mesmo handle desatualizado. Tabelas e colunas novas podiam
continuar invisiveis, inclusive para novas conexoes.

`Srv_dbslot_refresh` agora reabre o handle no proprio slot compartilhado,
entre comandos e fora de transacao, preservando referencias e o lock de
existencia do banco. Todas as conexoes passam a usar o catalogo atualizado.
Se a reabertura falhar, o slot fica reservado e permite nova tentativa,
sem ser reutilizado enquanto ainda houver conexoes referenciando-o.

O teste `schemaworkerscheck` agora mantem duas conexoes no worker leitor,
enquanto outro processo cria e altera tabelas. A reproducao inicial teve
oito falhas; depois da correcao, a suite ampliada passou 25 verificacoes,
incluindo conexao nova, remocao de tabela e bloqueio de DDL por transacao.
Tambem passaram 242 verificacoes PostgreSQL. Logs:
`/tmp/schema-shared-before.log`, `/tmp/schema-shared-final.log` e
`/tmp/ddl-pgcheck.log`.

As mesmas duas auditorias foram repetidas EM PARALELO no mesmo banco
descartavel: 56 MATCH nas janelas; 150 MATCH e as duas divergencias antigas
de metadados nos 152 casos de regressao. Antes da correcao, essa execucao
reproduziu 45 divergencias na auditoria de janelas. Logs:
`/tmp/ddl-window-parallel.log`, `/tmp/ddl-window-fixed.log` e
`/tmp/ddl-features-fixed.log`. A ocorrencia de concorrencia registrada no
lote anterior deixa de ser uma pendencia sem causa conhecida.

Esta correcao nao reconstruiu indices nem investigou sua corrupcao.

Os 25 testes de concorrencia tambem passaram com os dois servidores sob
Valgrind, usando um banco descartavel novo. Nenhum erro e zero bytes
definitivamente, indiretamente ou possivelmente perdidos. Logs:
`/tmp/schema-clean-vg-tests.log` e `/tmp/schema-clean-vg-*.log`.

Pacote `0.3.80+compat9` instalado no subspace, com ambos os servicos ativos.
As duas auditorias em paralelo no pacote instalado confirmaram 56 MATCH
nas janelas e 150 MATCH nos 152 casos de regressao, com apenas as duas
divergencias anteriores de metadados. Logs: `/tmp/ddl-window-installed.log`
e `/tmp/ddl-features-installed.log`. O nome do item Zabbix `71091` segue
`FS [/]: Get data`.

## Recursos novos — navegacao com LAG e LEAD

Implementados LAG(expressao[,deslocamento]) e LEAD(expressao[,deslocamento]),
com OVER inline e as mesmas regras de PARTITION BY/ORDER BY das outras
janelas. O deslocamento omitido e 1; zero usa a linha atual e valores
negativos invertem a direcao. O acesso fica restrito a particao, preserva
NULL na linha encontrada e retorna NULL quando nao ha linha correspondente.
Os quadros de janela nao limitam a navegacao. LIMIT/OFFSET externos continuam
posteriores ao calculo.

No PostgreSQL, o terceiro argumento fornece um valor padrao para acessos
fora da particao. Valores padrao e argumentos sao projetados por linha;
tipos devem coincidir, exceto CHAR/VARCHAR/TEXT, que admitem combinacao
textual. Outras promocoes exigem CAST explicito. O dialeto MySQL segue a
referencia MariaDB e recusa o terceiro argumento. Deslocamento NULL produz
NULL no PostgreSQL e equivale a zero no MariaDB, conforme comparacao real.

Os recortes de expressoes agora preservam aspas de literais, identificadores
citados e prefixos de literais. A copia de resultados usa comprimento
explicito, preservando BLOB com byte zero e texto de 40.001 bytes.
LAG/LEAD mantem o tipo do argumento, inclusive em resultados vazios.

Validacao local: 394 verificacoes SQL, 242 PostgreSQL, quatro testes do
classificador e Valgrind sem erros nem vazamentos. Comparacao de janelas:
78 casos, 77 MATCH e uma divergencia de metadados de texto longo MySQL
(VAR_STRING contra BLOB), com valores identicos. Essa limitacao ja existia
nas expressoes e resultados materializados, e agora tambem foi exercitada
em LAG de TEXT. Os 152 casos de regressao mantiveram as duas divergencias
anteriores de metadados, sem novas falhas. Logs:
`/tmp/navigation-sqlcheck.log`, `/tmp/navigation-pgcheck.log`,
`/tmp/navigation-valgrind.log`, `/tmp/navigation-compare.log` e
`/tmp/navigation-regressions.log`.

Limites deste lote: deslocamentos inteiros literais entre -INT_MAX e
INT_MAX, ou NULL; deslocamentos calculados e IGNORE NULLS nao implementados.
Valores padrao sao materializados com a linha, sem avaliacao condicional
tardia. Permanecem as restricoes anteriores de projecao, quadros, CTEs e
operadores de conjunto. A investigacao dos indices continua por ultimo.

Pacote `0.3.80+compat10` instalado no subspace, com schipmyserverd e
zabbix-server ativos. A repeticao paralela das auditorias no pacote
instalado confirmou 77 MATCH em 78 casos de janela (a diferenca de tipo
de texto longo acima) e 150 MATCH nos 152 casos de regressao, sem falhas
novas de valores. Logs: `/tmp/navigation-installed-compare.log` e
`/tmp/navigation-installed-regressions.log`. O item Zabbix `71091` continua
retornando `FS [/]: Get data`.

## Indices: invalidacao de caminhos antigos (2026-09-05)

Corrigida na libschiptree a reutilizacao de caminhos de busca depois que
outro handle altera a arvore e recicla seus nos. A trava serializava a
escrita, mas nao validava o caminho guardado por uma operacao anterior.
O teste novo `libschiptree/tests/stale_path.c` reproduz na biblioteca do
compat10 uma insercao que retorna sucesso, mas nao aparece em uma consulta
com um terceiro handle. Tambem cobre restauracao de cursor antigo e
20.000 operacoes alternadas entre dois handles.

Cada caminho agora guarda a geracao que o valida. Escritores conferem essa
geracao depois de adquirir a trava; leitores preservam a verificacao e
repeticao existentes. Restaurar um cursor invalida a validacao do caminho
de busca, mantendo sua posicao de varredura. O cache continua ativo quando
valido. O campo acrescentado a Tschiptree exigiu recompilacao limpa da
arvore, libschip e servidor, realizada neste lote. O formato em disco nao
mudou.

O backup historico `/var/backups/schipmyserver/runtime-indexes-20260905`
foi preservado e analisado por uma copia local. Os indices item_rtname e
item_rtdata possuem profundidades 31 e 30, acima do limite 26 para sua
geometria. Isso confirma dano estrutural no backup. Sem o historico exato
das operacoes, nao e possivel atribuir todo o dano antigo exclusivamente
a esta falha; o teste reproduz diretamente a perda de visibilidade por
caminho desatualizado. CHECK TABLE nos dois indices atuais retornou OK
antes da atualizacao, sem necessidade de nova reconstrucao.

Validacao: testes da arvore e duplicatas; regressao falhando na biblioteca
antiga e passando na corrigida; concorrencia com 100.000 chaves, quatro
escritores e quatro leitores em tres rodadas de insercao/remocao; modelo
de referencia com 50.000 operacoes e dez reaberturas; Valgrind sem erros
ou vazamentos. Servidor: 394 verificacoes SQL, 242 PostgreSQL e 25 de
compartilhamento entre processos, todas sem falhas. Logs em
`/tmp/index-final-tree-tests.log`, `/tmp/tree-stale-before.log`,
`/tmp/index-stamped-stress.log`, `/tmp/index-stamped-model.log`,
`/tmp/index-stale-valgrind.log`, `/tmp/index-sqlcheck.log`,
`/tmp/index-pgcheck.log` e `/tmp/index-schema.log`.

Microbenchmark nativo de CPU (50.000 insercoes e um milhao de consultas):
antes 0,004902 s / 0,065382 s; depois 0,004616 s / 0,064535 s.
E uma verificacao pontual do custo do cache, nao uma medicao de desempenho
do servidor em producao.

Pacote `0.3.80+compat11` instalado no subspace com os dois servicos ativos.
CHECK TABLE de item_rtname e item_rtdata retornou OK depois da instalacao;
o item 71091 manteve `FS [/]: Get data`. Nenhum indice foi reconstruido
neste lote. A auditoria de janelas instalada repetiu 78 casos, com somente
a divergencia conhecida de metadados de texto longo e nenhuma diferenca
inesperada. Logs: `/tmp/index-installed-check.log` e
`/tmp/index-installed-windows.log`.

Os 152 casos de regressao no pacote instalado tambem passaram sem falhas
novas, mantendo apenas as duas divergencias anteriores de metadados:
`/tmp/index-installed-regressions.log`.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

