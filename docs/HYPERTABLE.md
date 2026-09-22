<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Hypertable (particionamento por tempo) — plano e ponto de partida

Estado: **não implementado**. Este documento é o levantamento do terreno feito
em 2026-08-29, para que a implementação comece de fatos medidos e não de
suposições. A última seção é um prompt pronto para outra sessão continuar.

---

## 1. O que é, e o que realmente compra aqui

Um *hypertable* é uma tabela lógica cujas linhas moram em N tabelas físicas
(*chunks*), particionadas por faixa de uma coluna de tempo. No TimescaleDB o
usuário escreve `INSERT INTO history …` e a extensão roteia para o chunk do
dia.

O ganho **não** é velocidade de leitura. É:

| ganho | por quê |
|---|---|
| **Descarte de dado velho em O(1)** | apagar 1 dia = `unlink` de um arquivo, em vez de `DELETE` linha a linha com manutenção de índice em cada uma |
| **Índice que cabe** | o índice de um chunk indexa 1 dia, não 1 ano; a árvore fica rasa e o working set cabe em memória |
| **Varredura podada** | `WHERE clock > X` toca só os chunks da faixa |

Para o Zabbix o primeiro item é o que importa: o *housekeeper* passa a vida
apagando histórico vencido.

### Números medidos no `subspace` (2026-08-29)

Base antiga (`/var/lib/schipmyserver/zabbix/data`, 11,1 M linhas, 678 MB):

```
history                            164,6 MB
history_uint                       113,4 MB
history_itemid_clock_ns.idx         60,1 MB
trends                              56,2 MB
history_uint_itemid_clock_ns.idx    45,8 MB
trends_uint                         39,5 MB
```

Ou seja: **133 MB dos 678 MB são índice das quatro tabelas de série
temporal.** É exatamente esse índice que o particionamento por dia corta.

---

## 2. O que o Zabbix pede, literalmente

`/usr/share/zabbix/sql-scripts/postgresql/timescaledb/schema.sql` faz, dentro
de um bloco `DO $$ … $$` em PL/pgSQL:

```sql
SELECT extversion INTO … FROM pg_extension WHERE extname = 'timescaledb';
-- aborta com RAISE EXCEPTION se não achar

PERFORM create_hypertable('history',      'clock', chunk_time_interval => 86400,  migrate_data => true, if_not_exists => true);
PERFORM create_hypertable('history_uint', 'clock', chunk_time_interval => 86400,  …);
PERFORM create_hypertable('history_log',  'clock', …);
PERFORM create_hypertable('history_text', 'clock', …);
PERFORM create_hypertable('history_str',  'clock', …);
PERFORM create_hypertable('history_bin',  'clock', …);
PERFORM create_hypertable('auditlog',   'auditid', chunk_time_interval => 604800,
        time_partitioning_func => 'cuid_timestamp', …);
PERFORM create_hypertable('trends',       'clock', chunk_time_interval => 2592000, …);
PERFORM create_hypertable('trends_uint',  'clock', chunk_time_interval => 2592000, …);

UPDATE settings SET value_str='timescaledb' WHERE name='db_extension';
UPDATE settings SET value_int=1 WHERE name IN ('hk_history_global','hk_trends_global','compression_status');
UPDATE settings SET value_str='7d' WHERE name='compress_older';
```

Duas observações que mudam o escopo:

1. **O script inteiro é PL/pgSQL**, e PL/pgSQL está declaradamente fora
   (ver `DIALETO_POSTGRES.md`, "O que fica de fora"). Ou se aceita o bloco
   `DO`, ou se entrega um script equivalente reduzido a `SELECT
   create_hypertable(…)` e `UPDATE settings …`. **A segunda opção é a
   honesta e a barata** — e o Zabbix não reexecuta esse script.
2. **`auditlog` particiona por `auditid`, que é um `varchar(25)` CUID**, com
   uma função de extração (`cuid_timestamp`) escrita em PL/pgSQL. Esse caso é
   qualitativamente diferente dos outros oito. **Deixe-o de fora da primeira
   entrega** e particione só as oito tabelas com `clock` inteiro.

Depois de configurado, o servidor Zabbix passa a **descartar por chunk** em
vez de `DELETE`, e o frontend mostra o estado da compressão. A compressão em
si (`compression_status`, `compress_older`) é outra funcionalidade inteira —
**não** tente entregá-la junto.

---

## 3. Onde isso engata no código

### 3.1 Catálogo do particionamento

Já existe precedente exato: as chaves estrangeiras moram num TSV em
`<banco>/sets/fkey`, lido e aplicado por
`Tdb_fkeypath` / `Tdb_fkeys_each` / `Tdb_fkeys_apply`
([dbschip.c:3323](https://github.com/euricoschmidt/libschip/blob/main/src/dbschip.c#L3323) em diante).

**Copie essa forma** para `<banco>/sets/hypertable`, uma linha por
hypertable: `tabela`, `coluna`, `intervalo`, `criado_em`. É texto, é
inspecionável, e o `-o dataset` já sabe emitir esse tipo de catálogo (veja o
que foi feito para as 275 FKs).

### 3.2 Nome de chunk

Convenção sugerida: `<tabela>__c<inicio>`, com `inicio` = o começo da janela
em época (`clock - clock % intervalo`). Assim o nome é derivável do valor,
sem consultar catálogo, e ordena sozinho. O separador duplo evita colidir com
tabela real que termine em `_c…`.

O chunk é uma tabela SchipDB **normal**, com o mesmo esquema e os mesmos
índices da tabela-mãe. Nada de formato novo.

### 3.3 Os quatro pontos de escrita/leitura

| caminho | função | arquivo |
|---|---|---|
| resolução do nome | `Tdb_filebyname` | [dbschip.c:1399](https://github.com/euricoschmidt/libschip/blob/main/src/dbschip.c#L1399) |
| INSERT | `sql_exec_insert` | [dbsql.c:12219](https://github.com/euricoschmidt/libschip/blob/main/src/dbsql.c#L12219) |
| SELECT | `sql_exec_select` | [dbsql.c:8382](https://github.com/euricoschmidt/libschip/blob/main/src/dbsql.c#L8382) |
| UPDATE/DELETE | `sql_collect_recids` | [dbsql.c:12455](https://github.com/euricoschmidt/libschip/blob/main/src/dbsql.c#L12455) |

**O INSERT é o caminho fácil**: calcule a janela a partir do valor da coluna
de tempo, abra (ou crie) o chunk, e escreva nele. É uma troca de `p->from`
antes de gravar.

**A leitura é o caminho difícil, e é aí que está o risco do projeto** — ver a
seção 4.

### 3.4 Catálogo PostgreSQL a servir

Em `pgmeta.c`, com o cuidado que a seção "Catálogo PG" de
`DIALETO_POSTGRES.md` documenta (**o nome da coluna faz parte do contrato**, e
casamento por substring rouba consulta aninhada — use `Pg_comeca` quando a
forma for exata):

- `pg_extension` passa a devolver `timescaledb` com uma `extversion` ≥ `2.0`
  — hoje devolve vazio de propósito, em
  [pgmeta.c:1530](https://github.com/euricoschmidt/schipmyserver/blob/main/src/pgmeta.c#L1530). **Isto é uma afirmação sobre o que
  o motor faz; só ligue quando o hypertable funcionar de verdade.**
- `create_hypertable(...)` como função de `SELECT`, devolvendo a tupla que o
  Timescale devolve (`hypertable_id`, `schema_name`, `table_name`, `created`).
- `timescaledb_information.hypertables` e `…​.chunks` — o frontend do Zabbix
  lê essas views para o painel de compressão.

---

## 4. Os três problemas difíceis (leia antes de começar)

### 4.1 `p->from` é UM `Tfile *`, em toda parte

O plano de consulta ([dbsql.c:5551](https://github.com/euricoschmidt/libschip/blob/main/src/dbsql.c#L5551),
`p->from=Tdb_filebyname(db,p->from_name)`) carrega **um** ponteiro de tabela,
e o executor inteiro — projeção, WHERE, JOIN, GROUP BY, ORDER BY — assume
isso. Transformar `p->from` num conjunto de chunks toca o planejador todo.

**Não faça isso na primeira entrega.** O caminho barato e correto:

> Mantenha `p->from` como está. Faça o *executor* iterar chunks por fora:
> escolha os chunks pela faixa do `WHERE` sobre a coluna de tempo, e rode o
> plano uma vez por chunk, somando resultados — a mesma forma que o
> `SCAN_INDEX_IN` já usa para rodar uma varredura por valor da lista
> (`scan_rounds` em [dbsql.c:8440](https://github.com/euricoschmidt/libschip/blob/main/src/dbsql.c#L8440)).

Isso funciona direto para `COUNT`/`SUM` e para varredura simples. **Quebra
para `ORDER BY … LIMIT` atravessando chunks e para agregação com `GROUP BY`
que precise fundir grupos entre chunks** — que é exatamente o que o Zabbix faz
para desenhar gráfico. Meça isso cedo, com consulta real do frontend, e
decida se a fusão vale a primeira entrega ou se é a segunda.

### 4.2 Unicidade não atravessa chunk

Um índice `UNIQUE` de chunk garante unicidade **dentro** do chunk. As oito
tabelas de história do Zabbix não têm PK — para elas isto não custa nada. Mas
a regra tem de ficar escrita e ser **recusada explicitamente**: hypertable com
`PRIMARY KEY`/`UNIQUE` que não inclua a coluna de particionamento deve dar
erro na criação, não passar em silêncio. Silêncio aqui vira corrupção lógica
descoberta meses depois — é o padrão que se repetiu a sessão inteira.

### 4.3 Transação atravessando chunks

`BEGIN`/`ROLLBACK` hoje restaura ponteiros por `Tfile` (`.lkn`, cauda varlen —
ver a memória "Transação aceita Pt/Lt"). Uma escrita que cai em dois chunks
precisa dos dois restaurados. Confira `Tdb_rollback` antes de assumir que
funciona, e escreva um teste que insira em dois chunks e desfaça.

### 4.4 Orçamento de tabelas

`Tdb_max_tables` = **16384** por banco
([dbschip.h:134](https://github.com/euricoschmidt/libschip/blob/main/include/dbschip.h#L134)). Oito tabelas × 365 chunks
diários = 2 920 chunks/ano. Cabe, mas não é folgado se alguém guardar dois
anos, e cada chunk aberto custa descritor. `Srv_dbtable_max` = 32
([schipmyserverd.c:107](https://github.com/euricoschmidt/schipmyserver/blob/main/src/schipmyserverd.c#L107)) é o teto de **bancos**
abertos por worker, não de tabelas — não confunda. Meça o custo de abrir 300
chunks numa consulta de faixa larga antes de prometer retenção longa.

---

## 5. Ordem sugerida de entrega

1. **Catálogo + `create_hypertable` + roteamento de INSERT.** Sem leitura
   particionada ainda: uma tabela recém-declarada hypertable começa vazia e
   todo INSERT vai para o chunk certo. Teste: inserir 3 dias, conferir que
   nasceram 3 arquivos.
2. **Leitura por iteração de chunks, com poda pela faixa do `WHERE`.** Teste
   com `COUNT(*)`, faixa, e a consulta real de gráfico do Zabbix.
3. **`DROP CHUNKS OLDER THAN` (ou `drop_chunks(…)`).** É a razão de tudo:
   meça o descarte de um dia contra o `DELETE FROM history WHERE clock < X`
   equivalente. **Se esse número não for esmagador, pare e reavalie** — o
   projeto inteiro se justifica por ele.
4. **Views de catálogo + `pg_extension`**, só então, e só se 1–3 estiverem
   verdes.
5. `migrate_data => true` (mover dado existente para chunks) e `auditlog` com
   função de particionamento: depois, se fizer falta.

**Não** entre em compressão. É outro projeto.

---

## 6. Regras de trabalho que esta base cobrou caro

Escritas do jeito que foram aprendidas, com o defeito que as gerou:

- **Resposta silenciosamente errada é o modo de falha desta base.** Três
  defeitos numa sessão só (`IN` em `UPDATE`/`DELETE` valendo só o primeiro
  valor; índice sujo servindo linha a menos e linha repetida; `pg_catalog`
  respondendo a pergunta errada) — nenhum devolvia erro. **Todo teste novo
  tem de afirmar VALOR, não ausência de erro** (é o princípio do
  `observiumquerycheck`).
- **Contagem contra listagem, no mesmo `WHERE`.** É o diagnóstico que achou o
  índice corrompido. Use-o como teste de sanidade do chunk: `COUNT(*)` na
  hypertable tem de bater com a soma dos chunks.
- **`dbschip-admin -o index` não reconstrói índice** (0,26 s sobre milhões de
  linhas — defeito aberto). Para reparar, apague o `.idx` com o servidor
  parado e reabra a tabela.
- **Suíte específica, não todas**: `make pgcheck` para catálogo, `make
  observiumquerycheck` para forma de consulta, `make transcheck` para
  transação. Saída longa: `2>&1 | tail -25`.
- **Comentário dentro de receita do `make` corta a continuação `\`.**
  Comentário vai ACIMA da receita.
- **Struct pública da libschip que muda é ABI**: `make clean && make` nos dois
  lados, senão a criação de banco falha com `Tdb_new FALHOU`.
- **Teste real é `.deb` instalado**, não binário copiado solto.

---

## 7. Prompt para continuar

> Quero implementar **hypertable** (particionamento por tempo, no conceito do
> TimescaleDB) na SchipDB com o schipmyserver, em
> `/home/eurico/projetos/c/schipmyserver` e `/home/eurico/projetos/c/lib/libschip`.
>
> Leia primeiro, nesta ordem: o `MEMORY.md` do projeto,
> `schipmyserver/docs/HYPERTABLE.md` (o levantamento completo — pontos de
> engate no código, os três problemas difíceis, ordem de entrega sugerida e os
> números medidos) e `schipmyserver/docs/DIALETO_POSTGRES.md`.
>
> **Estado atual:** schipmyserver 0.3.28, ramo `varlen`, alterações ainda **não
> commitadas** nas duas árvores (`schipmyserver` e `lib/libschip`). Há um
> Zabbix 7.4 real rodando em `root@subspace` contra o banco `zabbix_pg` pelo
> protocolo PostgreSQL (porta 5416, usuário `zbxpg`, senha em
> `/etc/zabbix/zabbix_server.conf`), com 12 hosts coletando. A base MySQL
> antiga (`zabbix`, porta 3316, 11,1 M linhas) continua intacta ao lado e serve
> de massa de teste realista — **não escreva nela**. Suítes todas verdes:
> `check 23`, `sqlcheck 51`, `pgcheck 203`, `jdbccheck 28`, `scramcheck`,
> `dialetocheck 484/484`, `observiumquerycheck 143`, `transcheck 43`,
> `dumpcheck`, `pgdumpcheck`.
>
> **Comece pela etapa 1 da seção 5** do HYPERTABLE.md: catálogo em
> `<banco>/sets/hypertable` (copiando a forma de `sets/fkey`),
> `SELECT create_hypertable('tabela','coluna', chunk_time_interval => N)`, e
> roteamento do INSERT para o chunk. Sem leitura particionada ainda. Entregue
> com teste que **afirma valor**: inserir em 3 janelas, conferir que nasceram 3
> chunks, que cada um tem a contagem certa, e que `PRIMARY KEY`/`UNIQUE` sem a
> coluna de particionamento é **recusado na criação** em vez de aceito em
> silêncio.
>
> Antes de escrever código, **meça o argumento do projeto**: quanto custa hoje
> `DELETE FROM history WHERE clock < X` para um dia de dados na base antiga, em
> tempo de CPU do servidor via `/proc/PID/stat`. Esse número é o que justifica
> tudo; se ele for pequeno, diga isso em vez de seguir.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

