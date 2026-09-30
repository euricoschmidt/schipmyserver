> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Zabbix: três alertas abertos no subspace (2026-09-15, 0.4.59 e 0.4.60)

Zabbix 7.4 sobre o protocolo PostgreSQL (`zabbix_pg`, porta 5416). Três
problemas abertos; a dúvida era se o motor SQL os mantinha errados.

| Evento | Gatilho | Veredito |
|---|---|---|
| 271 `omega`: agente indisponível | `max(zabbix[host,agent,available],3m)=0` | Legítimo: porta 10050 fechada, host desligado. |
| 342 `home-claro`: latência ICMP alta | `avg(icmppingsec,5m)>0.15` | Legítimo pelos dados: ping real de 159 ms; 0 de 5.101 leituras abaixo de 0,15 desde 11/09. Os **gráficos** mostravam zero por causa do defeito 1. |
| 304 `subspace`: task manager > 75% | recuperação 324 em 10/09 22:13 | **Problema órfão**: gatilho em OK, `event_recovery` 304→324 gravado, mas `problem.r_eventid` ficou nulo (defeito 2). |

## Defeito 1 — agregado sobre DOUBLE PRECISION devolvia zero (corrigido, 0.4.59)

`AVG/MIN/MAX/SUM(value)` em `history.value` davam `0`; `AVG` de 0,16, 0,16,
0,158 e 5 dava 1,25 (= 5/4). O acumulador de agregados é inteiro escalado por
`10^dec`, e `DOUBLE PRECISION` tem `dec=0`: `sql_tval` truncava cada valor. Por
expressão (`value*1`) o valor virava milésimos (`0.160`).

Sem erro: os gráficos do frontend (`AVG/MIN/MAX(value) ... GROUP BY`) desenhavam
latência zero, e o alerta de ICMP parecia injustificado.

Correção em `lib/libschip/src/dbsql.c`: coluna `Type_double`, ou valor `SQLV_DBL`
em expressão, põe o acumulador em modo double (o slot `Tlong` guarda os bits do
double, para não inflar `Tsql_agg`, que é replicado por grupo). Os dois
emissores que repetiam a conta passaram a usar `sql_group_aggr_val`. Resultados
conferidos idênticos no PostgreSQL 17 e no MariaDB 11.8. Regressão:
`t_double_aggr` em `make sqlcheck`.

## Defeito 2 — só a primeira instrução de cada mensagem rodava (corrigido, 0.4.60)

Uma mensagem de consulta simples (`Q`) com várias instruções executava **só a
primeira**, sem erro. `select 1; select 2; select 3` devolvia `1`;
`begin; update ..; update ..; commit;` executava só o `BEGIN`. O PostgreSQL 17
devolve os três.

O Zabbix acumula escritas num buffer e manda o lote num único `PQexec`
(`zbx_db_execute_overflowed_sql` / `zbx_dbconn_flush_overflowed_sql`):
`update problem set r_eventid=.. where eventid=A;\nupdate problem set .. where eventid=B;\n`,
e também `update triggers set value=..`. Só o primeiro valia. As marcas
deixadas na base:

- problema 304 aberto com gatilho em OK e `event_recovery` 304→324 gravado;
- gatilho 32901 fechou (evento 325), mas `triggers.value` ficou em 1 e gerou um
  OK sem problema (343) no restart seguinte; o mesmo com 32744 (381, hoje);
- eventos OK sem `event_recovery` (254, 270, 297): o gatilho recuperou, mas não
  havia linha aberta em `problem` para fechar.

Os testes anteriores "não reproduziam" porque o `psql` lendo da entrada padrão
divide as instruções **no cliente**; a libpq do Zabbix não divide.

Correção em `src/pgwire.c`: o corpo do `case Pg_msg_query` virou
`Pg_query_uma`, e `Pg_consulta_simples` divide o texto (`Pg_lote_fim`),
respeitando `'..'`, `E'..'`, `".."`, comentários, `$tag$..$tag$` e corpo em linha
`BEGIN .. END` de `CREATE TRIGGER/FUNCTION/PROCEDURE`. Cada instrução responde
por si, sai um único `ReadyForQuery` e o lote para no primeiro erro. Se a conexão
estaciona no meio (transação de outra conexão), `Srvconn.lote_feitas` faz a
retomada pular o que já rodou; o laço do worker zera o contador ao ler pacote
novo e quando o prazo de espera vence. Lote de uma instrução segue o caminho
antigo, sem cópia.

(Na 0.4.60 o lote fora de transação não era desfeito em caso de erro. A 0.4.61
eliminou essa divergência — ver a seção seguinte.)

Verificação: 7 casos novos em `make pgcheck` (6 falham no 0.4.58 genuíno);
estacionamento no meio do lote sem repetir instrução (12 rodadas); esquema
oficial completo do Zabbix em duas mensagens únicas (1.200 instruções, 0 erros,
207 tabelas, 64 funções, 65 gatilhos, 187 imagens, 18.742 itens);
`zbxtriggercheck` com o esquema oficial, `jdbccheck`, `pgpolicycheck`,
`pgtlscheck`, `triggercheck`, `transwirecheck` sem falhas; `prepcheck` e
`pgdumpcheck` só com as falhas já conhecidas.

Reparo da única linha ainda inconsistente (o Zabbix lê os problemas abertos do
banco a cada recuperação, sem cache):

```sql
UPDATE problem SET r_eventid=324, r_clock=1789089207, r_ns=880965506, userid=0
 WHERE eventid=304 AND r_eventid IS NULL;
-- desfazer: SET r_eventid=NULL, r_clock=0, r_ns=0, userid=NULL
```

## 0.4.61 — lote igual ao PostgreSQL e ao MariaDB, DDL em transação, limites

Critério de "igual": sondas diferenciais rodadas contra o **PostgreSQL 17.11** e
o **MariaDB 11.8.6** reais do subspace; as saídas deles estão gravadas em
`test/lote_pg.ref` e `test/lote_my.ref`, e `make lotecheck` compara o servidor
com elas.

**PostgreSQL** (`src/pgwire.c`, `Pg_consulta_simples`), regras do
`exec_simple_query`:
- fora de bloco explícito o lote roda num **bloco implícito**: uma falha desfaz o
  que o lote gravou e o resto não roda; o bloco só abre a transação do motor na
  primeira instrução que escreve (leitura não tem o que desfazer, e abrir antes
  faria SELECTs esperarem a transação de outra conexão);
- `BEGIN` no bloco implícito o torna explícito; `COMMIT`/`ROLLBACK` o encerram
  com aviso `WARNING 25P01`; `COMMIT` fora de transação também avisa, e `BEGIN`
  com transação aberta avisa `25001` (`Pg_meta_sessao`);
- **única divergência**, gravada em `test/lote_pg.diverge`: o PostgreSQL analisa
  a mensagem inteira antes de executar, então um erro de *sintaxe* em qualquer
  instrução impede todas; aqui a análise é por instrução (o motor reescreve
  CTE/UNION/janela antes do analisador, e analisar isolado recusaria SQL
  válido). A transação implícita deixa a base igual; só as respostas das
  instruções anteriores aparecem.

**MariaDB** (`src/schipmyserverd.c`, `My_consulta_lote`), regras do
`dispatch_command`/`alloc_query`:
- `CLIENT_MULTI_STATEMENTS` passou a ser anunciada; `COM_SET_OPTION` liga/desliga
  e responde EOF (antes OK, e o mysqlnd avisava "EOF packet expected");
- espaço no início e `;`/espaço no fim são descartados antes de analisar: vazio é
  1065; sem a capacidade, `;` seguido de texto é 1064 e nada roda;
- cada instrução com `SERVER_MORE_RESULTS_EXISTS` menos a última; comentário
  sozinho no fim é um OK; instrução vazia antes de outro `;` é 1064; erro para o
  lote, sem transação implícita (o que rodou fica; erro dentro de BEGIN deixa a
  transação aberta — `@@in_transaction` agora existe);
- `CALL` informa as linhas afetadas pelo corpo (era 0) e `BEGIN NOT ATOMIC ...
  END` executa pelo interpretador de rotinas (era tratado como BEGIN e o corpo
  descartado).

O divisor de instruções é comum (`Srv_lote_fim` em `src/srvwire.c`), com as
regras léxicas de cada dialeto: aspas e escapes, `$tag$`, comentários de linha e
de bloco (aninhados no PG; `/*!...*/` é código no MySQL), e corpo `BEGIN…END` de
`CREATE PROCEDURE/FUNCTION/TRIGGER/EVENT`.

### DDL dentro de transação destruía o banco (pré-existente, corrigido)

Pela porta PG, `BEGIN; ...; ALTER TABLE ...; ROLLBACK` — ou `DROP TABLE` — deixava
o banco inteiro sem abrir ("Unknown database"); `DROP` de tabela alterada na
transação derrubava o worker. A reconstrução do ALTER grava o catálogo com o
`Tdb_begin` aninhado, que não faz nada, e o ROLLBACK restaurava registros de
layout antigo sobre a tabela já reconstruída. Com o bloco implícito, um lote que
falha depois de um ALTER faria esse ROLLBACK sozinho.

Correção: `Tdb_trans_checkpoint` (libschip) confirma o que a transação gravou e a
mantém aberta com a posse do banco; na porta PG, `ALTER`/`DROP`/`RENAME` com
transação aberta rodam entre dois checkpoints (com savepoint interno se o DDL
falhar). Divergência declarada: o DML anterior a esses DDLs deixa de ser
desfeito — no PostgreSQL seria. `CREATE TABLE`, `CREATE INDEX` e `TRUNCATE`
continuam transacionais. A porta MySQL já fazia commit implícito antes de DDL,
como o MariaDB.

### Limites nivelados por cima

| | antes | agora (PG = MariaDB) |
|---|---|---|
| mensagem PG | 16 MiB, fechava a conexão | 1 GiB (`PQ_LARGE_MESSAGE_LIMIT`) |
| comando MySQL | 1 pacote (16 MiB) | vários pacotes até 1 GiB; acima, 1153 como o MariaDB; `@@max_allowed_packet` = 1073741824 |
| linha de resultado MySQL | 16 MiB, conexão caía | dividida em pacotes de continuação |
| `text` / `varchar` sem tamanho no PG | 64 KiB / 1 byte | 1 GiB (no MySQL, `TEXT` segue 64 KiB) |
| orçamento de memória por instrução | 64 MiB (valor de 100 MiB recusado) | 2 GiB (`SCHIP_MEMORY_LIMIT` continua valendo) |
| linha de COPY | ≥ 32 KiB era pulada | até o limite de mensagem |
| erro de orçamento | MySQL 1064 (sintaxe) | MySQL 1037/HY001, PG 53200 |

Medido: valor de 1000 MiB grava e volta íntegro nas duas portas (~25 s),
precisando de ~1,25× o tamanho em orçamento; COPY com linha de 50 MiB; esquema
do Zabbix em duas mensagens únicas (1.200 instruções, 207 tabelas, 64 funções,
65 gatilhos, 18.742 itens, 187 imagens).

### Concorrência

Com o bloco implícito apareceu 1 recusa em 400 lotes ("não foi possível iniciar
transação"): o CAS de posse perdia para um dono que já tinha soltado o banco.
`Srv_trans_begin` agora tenta de novo nessa janela; 16×25 (três vezes) e 32×50
lotes-mensagem no formato do Zabbix sem nenhuma perda.

Suítes: `lotecheck`, `pgcheck` (333), `sqlcheck` (817), `jdbccheck`,
`pgpolicycheck`, `pgtlscheck`, `triggercheck`, `transwirecheck`, `forupdcheck`,
`transblockcheck`, `transforeigncheck`, `statusworkerscheck`, `timezonecheck`,
`rebuildcheck`, `dumpcheck`, `zbxtriggercheck` sem falhas; `prepcheck`,
`pgdumpcheck`, `observiumquerycheck`, `dialetocheck` e `check` só com as falhas
já registradas antes.

## Achados laterais, não corrigidos

`information_schema.columns` na porta PG ignora `IN (...)` e `LIKE` no `WHERE` e
devolve o catálogo inteiro. É limitação declarada da camada escrita à mão
(`src/mymeta.c`, só entende `=`); o Zabbix não usa essas formas.

`ALTER TABLE a RENAME TO b` não é aceito pelo motor na porta PG ("TO esperado em
RENAME COLUMN").

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

