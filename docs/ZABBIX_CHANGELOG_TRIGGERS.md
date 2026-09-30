<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Os gatilhos do `changelog`: por que a descoberta não coletava

## O sintoma

Itens criados por descoberta de baixo nível (LLD) apareciam na interface,
habilitados, sem erro, com linha em `item_rtdata` — e **nunca coletavam**.
Nem os dependentes, nem os de agente, que poderiam ser coletados sozinhos.
No mesmo host, 510 itens não descobertos coletavam normalmente.

Medido: 184 itens `flags=4`, todos `status=0`, `state=0`, `error` vazio, **zero
linhas de histórico em 30 minutos**.

## A causa

O Zabbix 7.4 **não relê a configuração inteira**. Depois da carga inicial ele
sincroniza de forma incremental lendo a tabela `changelog`:

```sql
select changelogid,object,objectid,operation,clock from changelog
```

E quem alimenta o `changelog` são **gatilhos** que o esquema PostgreSQL do
Zabbix declara como funções PL/pgSQL — 63 funções e 85 gatilhos:

```sql
create or replace function changelog_hosts_insert() returns trigger as $$
begin
insert into changelog (object,objectid,operation,clock)
values (1,new.hostid,1,cast(extract(epoch from now()) as int));
return new;
end;
$$ language plpgsql;
create trigger hosts_insert after insert on hosts
for each row execute procedure changelog_hosts_insert();
```

Este motor **recusa essa grafia** — a função PL/pgSQL não é criada e o gatilho
que a referencia também não. Resultado: `changelog` fica **vazio**, o servidor
nunca fica sabendo dos itens que a descoberta criou, e não os agenda.

## Por que a correção é barata

O motor **já faz tudo o que é preciso**. O que falta é só a grafia. Medido na
base de produção:

| forma | resultado |
|---|---|
| `create function … language plpgsql` | recusado |
| `create trigger … execute function fn()` | recusado |
| `CREATE TRIGGER … FOR EACH ROW INSERT INTO changelog …` | **funciona** |

Então `scripts/zbx-changelog-triggers.py` lê o esquema do próprio Zabbix, casa
cada gatilho com a sua função, e emite o equivalente **em linha**:

```sql
CREATE TRIGGER hosts_insert AFTER INSERT ON hosts FOR EACH ROW
  insert into changelog (object,objectid,operation,clock)
  values (1,new.hostid,1,UNIX_TIMESTAMP());
```

### A troca que não é cosmética

`cast(extract(epoch from now()) as int)` é aceito no `CREATE TRIGGER` mas
**falha ao executar** — e gatilho guardado que não roda faz **toda escrita na
tabela falhar**. O gerador troca por `UNIX_TIMESTAMP()`, que o avaliador de
gatilho conhece e dá o mesmo valor. Isso foi descoberto em laboratório, antes
de tocar em produção, exatamente porque o modo de falhar é destrutivo.

## Uso

```sh
zcat /usr/share/zabbix/sql-scripts/postgresql/server.sql.gz \
  | scripts/zbx-changelog-triggers.py /dev/stdin > changelog_trg.sql
# aplicar linha a linha, conferindo cada retorno
```

Os dois gatilhos de `hosts.name_upper` são **pulados de propósito**: o corpo
deles é um `UPDATE`, não um `insert into changelog`, e já existem na base na
forma em linha.

## Resultado medido

Aplicados os 63 gatilhos e reiniciado o `zabbix-server` (a partida faz carga
completa, necessária porque os itens já existentes não geraram `changelog`):

| | antes | depois |
|---|---|---|
| itens descobertos coletando | **0** de 184 | **161** de 184 |
| linhas em `history_text` | 0 | 101 |
| `changelog` | 0 | alimentado |

Dos 23 restantes: 4 têm `history=0` (não guardam histórico por projeto, só
alimentam dependentes), 10 têm intervalo de 5 min e 10 de 1 h — fora da janela
de medida. Os "não suportados" no log são legítimos do agente (`gre0`,
`gretap0` não têm arquivo de velocidade).

## Fechado: o motor fala a grafia do PostgreSQL (0.3.78)

O remendo acima deixou de ser necessario. O motor passou a aceitar as tres
coisas que faltavam:

1. `create function ... language plpgsql` (e `create or replace`, e a aspa em
   cifrao com qualquer etiqueta -- o Zabbix usa `$func$` em duas funcoes);
2. `create trigger ... execute function fn()`, resolvendo pelo corpo guardado;
3. no interpretador de gatilho, sequencia de comandos dentro de
   `BEGIN ... END` ignorando `return new`/`return old`, e `UPDATE OF <colunas>`.

A troca de `cast(extract(epoch from now()) as int)` por `UNIX_TIMESTAMP()`
tambem deixou de ser necessaria, e pela raiz: expressao que o interpretador
de gatilho nao reconhece agora vai para o proprio motor como
`SELECT <expr>`, com `new.`/`old.` ja' substituidos. Foi isso que apagou os
casos especiais de `unix_timestamp` e `upper` que estavam escritos a mao la'
dentro -- eram a mesma divida que fazia a expressao do Zabbix ser aceita no
CREATE e quebrar ao executar.

**Regressao:** `make zbxtriggercheck DUMP=/caminho/server.sql` carrega o
esquema oficial **sem filtro** (207 tabelas, 129 rotinas e gatilhos, 0
falhas) e depois confere pelo fio que um `INSERT` em `hosts` preenche
`name_upper` e deixa a linha no `changelog`. `make pgcheck` cobre o mesmo
caminho por libpq.

O gerador `scripts/zbx-changelog-triggers.py` fica como esta' para quem tem
uma base ja' remendada; instalacao nova nao precisa dele.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

