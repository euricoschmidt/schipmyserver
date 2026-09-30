<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Tarefa: subconsulta correlata custa 25× mais que a mesma consulta avulsa

## Contexto do projeto

`schipmyserver` é um servidor SQL em C que fala os protocolos MySQL e PostgreSQL
sobre uma engine própria, a SchipDB. Repositórios irmãos, todos em C, sem
submódulos:

- `lib/libschip/src/dbsql.c` — o motor SQL (parser, planner, executor). 18.318
  linhas. **É onde o problema está.**
- `lib/libschiptree/src/schiptree.c` — a árvore B de índice.
- `include/dbsql.h`, `include/dbflat.h` — headers públicos (repositório `include/`).
- `schipmyserver/` — o servidor de rede.

**Armadilhas de build que já custaram horas nesta investigação:**

- `libschipsql` é **estática**: mudança em `dbsql.c` só entra no binário do
  servidor se ele for relinkado. `make -C schipmyserver` **não** relinka
  sozinho — use `touch schipmyserver/src/schipmyserverd.c && make -C schipmyserver`.
- `lib/libschiptree/lib/*.a` é cópia **parada**. O Makefile publica em
  `/usr/lib/schip` (`LIB_A := $(LIB_DIR)/lib$(NAME).a`). Compilar teste avulso
  contra a cópia do diretório-fonte mede código velho.

Suítes de regressão (todas em 100% hoje; qualquer mudança tem de mantê-las):

```
make check 23 · sqlcheck 51 · dmlcheck 75 · joinncheck 27 · joinordcheck 7
make prepcheck 65 · pgcheck 217 · createdbcheck 225 · transcheck 43 · stmtcheck 10
make dialetocheck  502/502   # diferencial contra MariaDB real
```

`dialetocheck` e `joinncheck` comparam com um MariaDB real e **já pegaram uma
perda silenciosa de linhas** que eu ia subir para produção. Não confie em
raciocínio semântico sem rodar os dois.

## O problema, em uma frase

Uma subconsulta **correlata** (`EXISTS` / `NOT EXISTS` / `IN (SELECT ...)` que
referencia coluna do laço externo) é reexecutada por linha externa, e cada
execução custa **25× mais** que a mesma consulta enviada por um cliente.

## A consulta real

Relatório de disponibilidade do Zabbix, sobre uma base de produção com 7.070
gatilhos, 11.030 funções, 18.948 itens, 413 hosts:

```sql
SELECT t.triggerid,t.description,t.expression,t.value FROM triggers t
 WHERE NOT EXISTS (SELECT NULL FROM functions f, items i, hosts h
                    WHERE t.triggerid=f.triggerid AND f.itemid=i.itemid
                      AND i.hostid=h.hostid AND (i.status<>0 OR h.status<>0))
   AND t.status=0 AND t.flags IN (0,4) LIMIT 1001
```

Resultado: 93 linhas.

## As medições (todas feitas, não estimadas)

Comparação sobre bases praticamente idênticas — o mesmo Zabbix migrado, 7.022
contra 7.070 gatilhos, 18.742 contra 18.948 itens:

```
PostgreSQL 17 real            41 ms
SchipDB (estado atual)     11.966 ms      292×
```

Histórico do que já foi corrigido (cada número medido na mesma base):

```
não terminava (37 min de CPU antes de matarem o worker)
 74.038 ms   depois de corrigir `OR` entre parênteses virando produto cartesiano
 15.480 ms   depois de `EXISTS` com `LIMIT 1` implícito + índice na tabela que dirige
 11.966 ms   depois de só clonar a tabela que a subconsulta toca
```

**A medição que define a tarefa:**

```
7.050 execuções da consulta INTERNA, avulsas, numa sessão de cliente:   487 ms  (0,069 ms cada)
as mesmas 7.050 dentro do NOT EXISTS correlato:                      11.966 ms  (1,70 ms cada)
```

Mesmo SQL, mesmo dado, mesmo servidor. **25× de diferença**, e é isso que
precisa ser explicado e removido.

## Onde o tempo NÃO está (já descartado por medição)

Instrumentei as três fases do `case SQLN_SUB` (`dbsql.c:5653`) com
`clock_gettime`, 200 linhas externas:

```
salvar cursores (memcpy da imagem + Tschiptree_cursor_save)   0,03%
EXECUTAR a subconsulta (Tsql_exec_cb)                        99,95%
restaurar cursores                                            0,02%
```

Os `calloc` do `Tschiptree_cursor_save`, que pareciam suspeitos, são ruído.

Também descartado: **o cache de plano não era o custo dominante.** A hipótese
era boa — `sql_plan_cache_find` (`dbsql.c:15185`) começa com
`if(Sql_sombras) return NULL;`, e a sombra estava armada em toda subconsulta,
desligando o cache. Corrigi (só clona tabela que a subconsulta toca) e o ganho
foi de 15.480 → 11.966 ms, **1,3× e não os 25× esperados**.

## O que se sabe do mecanismo

`case SQLN_SUB` em `dbsql.c:5653` faz, por linha do laço externo:

1. salva imagem da linha e posição do cursor da tabela do `FROM` **e de cada
   tabela do JOIN** (`Tschiptree_cursor_save`);
2. cria "sombras" — cópias privadas do handle de tabela (`sql_file_clone`) —
   para as tabelas que a subconsulta também toca. Isso existe porque a
   subconsulta que varre a MESMA tabela do laço externo atropela o cursor e a
   imagem da linha (defeito corrigido em 0.3.62, com teste);
3. chama `Tsql_exec_cb(Sql_db_atual, n->sub, ...)` — `dbsql.c:5777` — que é o
   ponto de entrada COMPLETO do motor (`Tsql_exec_cb_len`, `dbsql.c:17971`):
   reescritas de CTE/derivada, cache de plano, parse, montagem de plano,
   abertura de tabela, execução;
4. testa `sr->nrows > 0` e libera tudo.

`sizeof(Tsql_plan)` é **2.650.416 bytes** — o plano é uma struct enorme
alocada com `malloc` quando o cache não acerta. `SQL_PLAN_CACHE` é 8
(`dbsql.c:15037`), thread-local.

## A pergunta a responder

**Onde estão os 1,7 ms por avaliação?** A mesma chamada `Tsql_exec_cb` custa
0,069 ms quando vem de um cliente. Falta instrumentar **dentro** de
`Tsql_exec_cb_len`, separando:

- as reescritas do topo (`sql_cte_rewrite`, `sql_derived_join_rewrite`,
  `sql_hk_ctid_rewrite`, `sql_join_expr_rewrite`, `sql_exec_derived`) — cada
  uma varre o texto da consulta;
- `sql_plan_cache_find` (acerta ou não?);
- o parse e a montagem do plano quando erra;
- a abertura de tabela;
- a varredura em si.

Hipóteses não testadas, em ordem de suspeita:

1. **o cache de plano ainda erra** por outro motivo (chave, `Sql_outer_plan`
   armado, `Tsql_stmt_epoch++` a cada chamada);
2. **abertura de tabela por avaliação** — a subconsulta abre `functions`,
   `items` e `hosts` toda vez;
3. as reescritas do topo custam mais do que parecem, multiplicadas por 7.050.

## A solução de fundo, se a acima não bastar

O PostgreSQL faz 41 ms porque reconhece que `NOT EXISTS` correlato equivale a
um **anti-join** e resolve em UMA passagem com hash, em vez de reexecutar a
subconsulta por linha. A forma é reconhecível:

- a correlação é **uma** igualdade entre coluna externa e coluna interna
  (`t.triggerid = f.triggerid`);
- o resto da subconsulta é independente da linha externa.

Nesse caso dá para: executar a subconsulta UMA vez sem a condição correlata,
projetando a coluna interna, guardar os valores distintos num hash, e reduzir
cada linha externa a um teste de pertinência.

**Cuidado com NULL**: anti-join com `NULL` na coluna de correlação tem
semântica própria (`NOT IN` com NULL dá UNKNOWN, `NOT EXISTS` não). A engine
já teve um defeito exatamente aí — ver o comentário "NULL NUNCA CASA EM
JUNCAO" em `sql_join_interna`.

## Reprodução local, sem produção

```bash
# tabelas com a forma do Zabbix: gatilho -> funções -> itens -> hosts
CREATE TABLE ztrig (triggerid BIGINT UNSIGNED PRIMARY KEY, status INT, flags INT);
CREATE TABLE zfunc (functionid BIGINT UNSIGNED PRIMARY KEY, triggerid BIGINT UNSIGNED, itemid BIGINT UNSIGNED);
CREATE TABLE zitem (itemid BIGINT UNSIGNED PRIMARY KEY, hostid BIGINT UNSIGNED, status INT);
CREATE TABLE zhost (hostid BIGINT UNSIGNED PRIMARY KEY, status INT);
CREATE INDEX zfunc_1 ON zfunc (triggerid);
CREATE INDEX zfunc_2 ON zfunc (itemid);
CREATE INDEX zitem_1 ON zitem (hostid);
-- 90 gatilhos x 6 funções cada, itens espalhados em 30 hosts

SELECT COUNT(*) FROM ztrig t WHERE NOT EXISTS (
  SELECT NULL FROM zfunc f, zitem i, zhost h
   WHERE t.triggerid=f.triggerid AND f.itemid=i.itemid AND i.hostid=h.hostid
     AND (i.status<>0 OR h.status<>0)) AND t.status=0;
```

O script `dupq.sh` desta investigação monta isso. Com 90×6 a consulta responde
em ~90 ms; o custo por linha externa aparece aumentando os gatilhos.

## Restrições

- **Correção antes de desempenho.** Rodar `dialetocheck` e `joinncheck` a cada
  passo. Uma perda de linha silenciosa é pior que 12 segundos.
- O caso que a sombra protege — subconsulta correlata sobre a **mesma** tabela
  do laço externo — tem de continuar certo. Teste:
  `SELECT COUNT(*) FROM sc x WHERE x.pai > 0 AND EXISTS (SELECT 1 FROM sc p WHERE p.id = x.pai)`
  com 2.000 linhas encadeadas deve dar 1999, e o `NOT EXISTS` correspondente 0.
- `perf` pode estar bloqueado (`perf_event_paranoid=3`); instrumentar com
  `clock_gettime` funciona sempre.

## O que já foi tentado e NÃO era a causa

Registrado para não repetir a volta:

| hipótese | como foi descartada |
|---|---|
| índice de duplicatas corrompido | reproduz com índice verificado íntegro (6=6) |
| a correlação em si | `cruzada=1` acontece igual sem subconsulta nenhuma |
| ordem dos operandos (`a=b` vs `b=a`) | medido: 41.416 ms contra 41.409 ms |
| `calloc` do `Tschiptree_cursor_save` | 0,03% do tempo |
| cache de plano desligado pela sombra | corrigido, ganho de só 1,3× |

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

