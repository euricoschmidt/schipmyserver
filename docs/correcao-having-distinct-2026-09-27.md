> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# HAVING: identidade de agregados DISTINCT — audit43

O parser simplificado descartava DISTINCT em condições do HAVING. Assim,
COUNT(DISTINCT v) podia filtrar usando COUNT(v). No sentido inverso, a
resolução de COUNT(v) podia reutilizar uma coluna COUNT(DISTINCT v) do
SELECT. Ambos os erros produziam resultados incorretos sem diagnóstico.

Com valores 7,7,9,NULL,8,8,NULL, COUNT(v) é 5 e COUNT(DISTINCT v) é 3.
`SELECT COUNT(v) AS n FROM t HAVING COUNT(DISTINCT v)=3` era eliminado;
depois da correção retorna 5. O erro também afetava agregados ocultos,
expressões como v+0 e consultas agrupadas.

## Correção

Em `../lib/libschip/src/dbsql.c`, o parser simples recua para a árvore
de expressões quando encontra DISTINCT no agregado. A árvore já preserva
o modificador e mantém o acumulador correto. O resolvedor também exige
que um agregado simples sem DISTINCT não reutilize uma coluna distinta.
Não há mudança de estrutura pública, formato persistente ou índice.

SUM(DISTINCT ...) e AVG(DISTINCT ...) continuam não implementados.
O HAVING agora os rejeita explicitamente, como o SELECT, em vez de aceitar
silenciosamente uma operação diferente.

## Verificação

- Nova matriz `test/having_distinct_review.py`, alvo `make havingdistinctcheck`:
  664 casos contra MariaDB, incluindo INT, BIGINT UNSIGNED, DECIMAL, VARCHAR,
  nulos, duplicatas, grupos, agregados ocultos, expressões e condições compostas.
- Baseline audit42 instalada: 176 divergências. Pacote audit43 instalado:
  zero divergências nos mesmos 664 casos.
- Regressão de agregados largos da audit42: 176 casos, zero divergências.
- Suítes locais: agregação 534/0, SQL 851/0, statements 44/0 e PostgreSQL
  333/0, com uma divergência anteriormente declarada.
- ASan/UBSan/LSan: agregação 534/0 e contratos da árvore sem falhas;
  nenhum diagnóstico de sanitizador. Recompilado dbsql instrumentado,
  reutilizados os demais seis módulos instrumentados da audit42.

Teste real realizado com `.deb` instalado no container descartável
`schip-having43`, em subspace. Esta rodada verifica correção de resultados;
não mede superioridade de desempenho sobre MariaDB.

Pacote: `build/schipmyserver_0.5.8~glpiaudit43_amd64.deb`.
SHA-256: `c81d00c19ebacc35682a6c8a52b79f736a3c8df4be0ac133bb4d523a2539b2fb`.
Evidências na pasta `correcao-having-distinct-2026-09-27/`.

## Laboratório

Audit43 instalada e serviço ativo em 10.100.2.53. Backup frio comparado
arquivo a arquivo em `/var/backups/schipmyserver/glpi-before-having43-20260927`;
audit42 preservada para rollback. Produção não foi alterada.

GLPI: cinco de cinco cenários de atribuição iguais ao MariaDB, incluindo
o agregado com 9.269 linhas. Corpus nove de onze comparações completas
iguais: os dois casos index_order_a/index_order_b continuam divergindo no
EXPLAIN, com hashes de resultados iguais. Benchmark cinco de cinco com
resultados iguais. Hashes de conteúdo de chamados e usuários coincidentes.
CHECK TABLE retornou OK para glpi_tickets, glpi_tickettasks,
glpi_tickets_users e glpi_users. Resumo sem registros pessoais preservado
em glpi-summary.json; removidos os três JSONs brutos temporários da verificação.
Container descartável removido após coleta das evidências.
