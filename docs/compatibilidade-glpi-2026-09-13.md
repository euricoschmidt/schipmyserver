> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Compatibilidade GLPI — referência de coluna com três partes (2026-09-13)

## Sintoma

Dashboard Home do GLPI (`https://glpi.schip.com.br`) mostrava "Ocorreu
um erro inesperado" ao vivo. `files/_log/php-errors.log`:

```
[CRITICAL] Uncaught PHP Exception RuntimeException: "MySQL query error:
FROM esperado (1064) in SQL query "SELECT DISTINCT
`information_schema`.`columns`.`table_name` AS `TABLE_NAME`
FROM `information_schema`.`columns`
INNER JOIN `information_schema`.`tables`
  ON (`information_schema`.`tables`.`table_name` = `information_schema`.`columns`.`table_name`
      AND `information_schema`.`tables`.`table_schema` = `information_schema`.`columns`.`table_schema`)
WHERE `information_schema`.`tables`.`table_schema` = 'glpi'
  AND `information_schema`.`tables`.`table_name` LIKE 'glpi\_%'
  AND `information_schema`.`tables`.`table_type` = 'BASE TABLE'
  AND `information_schema`.`columns`.`data_type` = 'datetime'
ORDER BY `TABLE_NAME`"
  at DBmysql.php line 416
  ...
  ./src/Central.php:569   DBmysql->getTzIncompatibleTables()
  ./src/Central.php:679   Central::getMessages()
  ./src/Central.php:131   Central::showMessages()
  ./src/Central.php:98    Central->showGlobalDashboard()
```

`Central::getMessages()` roda sempre, ao carregar a Home — é por isso
que o dashboard inteiro quebrava, não uma tela específica.

## Causa raiz

A consulta referencia colunas com qualificação de **três partes**:
`` `information_schema`.`columns`.`table_name` `` — ou seja
`banco.tabela.coluna`. O parser de expressões (`sql_ex_primary()` em
`lib/libschip/src/dbsql.c`) só reconhecia DUAS partes
(`tabela.coluna`): ao consumir o primeiro `.` e achar outro `.` logo
depois, ou devolvia "campo esperado apos '.'" (dentro de uma expressão
já iniciada) ou "FROM esperado" (quando o `SELECT` inteiro nunca
chegava a fechar por causa do erro anterior).

**Não é específico de `information_schema` nem de JOIN.** Reproduzido
isoladamente:

```sql
-- falha identica, tabela comum, sem JOIN nenhum
SELECT glpi.glpi_alerts.id FROM glpi.glpi_alerts LIMIT 3;
-- ERRO 1064: FROM esperado
```

Qualquer app que qualifique uma coluna com `banco.tabela.coluna` —
prática comum em JOINs complexos pra evitar ambiguidade, e o que o
GLPI faz aqui — batia nisso. MySQL real aceita esse nível de
qualificação em qualquer referência de coluna.

## Correção

Três pontos de `dbsql.c` que reconheciam `tabela.coluna` (o parser
geral de expressões `sql_ex_primary()`, o atalho de comparação
coluna-a-coluna do WHERE, e o parser de argumento de agregação
`COUNT(DISTINCT t.c)`) passaram a aceitar um SEGUNDO `.` opcional: ao
achar `banco.tabela.coluna`, desloca — o que tinha sido lido como
`tabela` é descartado (segmento de banco), o que tinha sido lido como
`coluna` vira a `tabela` de verdade, e o identificador seguinte é a
coluna de verdade.

Este motor não faz referência cruzada real entre bancos (uma conexão
só enxerga o banco corrente); o segmento de banco é só descartado, sem
validar se bate com o banco atual — mesmo espírito de tolerância já
usado em outras formas de compatibilidade (aceitar e ignorar o que não
tem equivalente, em vez de recusar).

## Verificação

- A consulta EXATA capturada do log real (`Central::getMessages()`)
  volta linhas corretas depois da correção.
- GLPI Home responde HTTP 200; nenhum erro novo em
  `files/_log/php-errors.log` depois da correção.
- Suítes locais sem regressão: `sqlcheck` 788/788, `pgcheck` 319/319,
  `dmlcheck` 117/117, `dialetocheck` 502/506 (mesmas 4 divergências
  antigas, não relacionadas — trigger `OR REPLACE`), `joinncheck`
  27/27.

Implantado em produção como 0.4.50 (mesma base do commit `1f685dc`,
"Release 0.4.36 ... before WAL" — ver `memory.md` sobre a decisão de
abandonar a frente de WAL por ora).

## 2º achado, mesmo dia (CORRIGIDO, 0.4.52): DISTINCT sobre tabela derivada com UNION+JOIN

Depois de implantado o 0.4.50/0.4.51, o usuário confirmou que o erro
**persistia** — log real mostrou uma consulta DIFERENTE,
`Central::getNonUtf8mb4Tables()`:

```sql
SELECT DISTINCT `TABLE_NAME` FROM (
  (SELECT DISTINCT ... FROM `information_schema`.`tables` WHERE ...)
  UNION
  (SELECT DISTINCT ... FROM `information_schema`.`columns`
   INNER JOIN `information_schema`.`tables` ON (...) WHERE ...)
) AS `union_...`
ORDER BY `TABLE_NAME`
```

Erro inicial: "SELECT esperado dentro da tabela derivada" — o
reconhecedor de tabela derivada (`sql_exec_derived()`, `dbsql.c`) exige
que o primeiro token depois do `(` externo seja `SELECT` direto; aqui
cada lado do `UNION` vem entre PARÊNTESES PRÓPRIOS (`(SELECT...) UNION
(SELECT...)`, forma válida do MySQL), então o primeiro token real é
outro `(`. Corrigido aceitando também `(` nessa checagem — o motor
geral já executa esse formato de UNION como consulta de topo sem
problema, então só faltava o "sniff" inicial reconhecer a forma.

Isso revelou um SEGUNDO problema: com o sniff corrigido, a consulta
ainda falhava com "tabela esperada" — `sql_exec_derived()` não tinha
NENHUM tratamento pra `SELECT DISTINCT` na lista externa (só `SELECT
<cols>` plano, `COUNT(*)`, agregado ou `*`); ao ver `DISTINCT`
retornava `NULL` (silenciosamente "não reconheço isto"), caindo pro
parser geral, que não sabe interpretar `FROM ( (SELECT...) UNION
(SELECT...) )` como forma normal e falhava mais adiante.

Corrigido reconhecendo `DISTINCT` na lista externa e implementando
deduplicação real das linhas de saída (não apenas ignorando a
palavra-chave): um buffer que guarda a assinatura de cada linha já
emitida (concatenação dos valores de saída) e pula linhas repetidas.
Verificado que é dedup DE VERDADE, não passagem silenciosa: `SELECT
DISTINCT ... FROM ((SELECT x) UNION ALL (SELECT x)) AS t` devolve 1
linha; a mesma consulta SEM `DISTINCT` devolve 2. A consulta exata do
GLPI (capturada do log real, com as duas subconsultas + JOIN + filtros
de collation) roda sem erro depois da correção.

Suítes locais sem regressão: sqlcheck 788/788, pgcheck 319/319,
dmlcheck 117/117, dialetocheck 502/506 (mesmas 4 divergências antigas),
incluindo os casos existentes de "tabela derivada em JOIN" e "UNION"/
"UNION ALL"/"UNION com ORDER". Implantado em produção como **0.4.52**.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

