> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# IN: vetores, limites numéricos e escolha de índices — audit45

## Problemas reproduzidos

Listas grandes de IN, representadas por vetores ordenados, ainda faziam o
estimador abandonar a comparação dos índices. A ordem dos predicados podia
determinar uma varredura ampla, mesmo existindo uma igualdade seletiva.

Os testes de limites expuseram também problemas de resultados: a redução
dos literais ao tipo da coluna fazia -1 coincidir com o máximo unsigned e
257 coincidir com 1 em TINYINT. O avaliador booleano simples e um caminho
de filtro antecipado não usavam o vetor já compilado. A conversão de listas
para signed64 saturava literais maiores e não representava corretamente
o extremo negativo. NULL no início da lista também precisava preservar
a separação dos valores restantes.

## Correções

- O estimador consulta vetores de inteiros por busca binária, com sinal e
  largura corretos. Continua amostrando no máximo 64 posições físicas.
- Listas puramente inteiras preservam seus literais antes da conversão ao
  tipo da coluna. O vetor serve tanto às sondas quanto ao filtro.
- Os avaliadores booleano e de condição necessária usam a expressão compilada,
  preservando NOT IN e o resultado UNKNOWN causado por NULL.
- A montagem do vetor verifica os limites de signed64. Literais maiores
  seguem para o comparador exato geral; não são usados como vetores de sondas.
- EXPLAIN passa a estimar linhas para IN compatível, em vez de usar sempre
  o limite superior de todas as posições físicas.

Arquivos principais: `dbsql.c` e `dbsql_scan_cost.inc`, em libschip.
Sem mudança de estrutura pública, formato persistente ou chaves gravadas.
O estimador não cobre index merge, sondas correlatas ou todas as coerções
SQL. O número exibido por EXPLAIN continua sendo estimativa, não contagem exata.

## Verificação

Nova matriz `test/plan_in_vector_review.py`, alvo `make planinvectorcheck`:
208 casos com inteiros de 8, 16, 32 e 64 bits, com/sem sinal, listas de
1.025 e 2.001 itens, ambas as ordens dos predicados, duplicatas, NULL,
NOT IN, OR e extremos numéricos. Baseline audit44 instalada: 24 divergências
de resultado e 32 escolhas inadequadas de índice.

Suítes locais: agregação 564/0, SQL 851/0, statements 44/0, PostgreSQL
333/0 e uma divergência anteriormente declarada.

Evidências em `correcao-planos-in-vetores-2026-09-27/`. baseline44.json
contém a matriz inicial com 128 casos e a medição inicial de CPU;
plan45-baseline-complete.json contém os 208 casos finais na audit44.
Os arquivos intermediários registram falhas detectadas e corrigidas durante
a validação; não representam o veredito do pacote final.

Pacote final instalado no container descartável `schip-plan45`, em subspace:
208 casos, zero divergências e zero planos inadequados. Regressão audit44:
141 casos, zero divergências e zero planos inadequados. Planos/aliases:
167 consultas, resultados e metadados iguais ao MariaDB. ASan/UBSan/LSan:
564/0 e contratos da árvore sem falhas, nenhum diagnóstico; dbsql recompilado
com instrumentação, demais seis módulos instrumentados reutilizados.

## CPU

Fixture com 16.384 linhas; IN de 2.001 itens. CPU do servidor e worker em
`/proc/PID/stat`, dez aquecimentos, três lotes de mil consultas por caso,
resultado conferido em cada execução. Medianas por lote:

| Predicado resumido | Audit44 | Audit45 |
|---|---:|---:|
| dense IN(0,30000,...,31999) AND rare=1 | 9,56 s | 0,33 s |
| rare=1 AND dense IN(0,30000,...,31999) | 0,32 s | 0,33 s |

Os quatro controles de listas curtas da audit44 marcaram 0,03/0,04/0,04/0,03 s,
contra 0,03/0,04/0,04/0,04 s na rodada anterior. Resolução de CPU de 0,01 s;
as diferenças pequenas não sustentam conclusão de ganho nos controles.
As medidas comparam versões do Schip em fixture, não desempenho geral
contra MariaDB nem toda a carga de GLPI.

Pacote `build/schipmyserver_0.5.8~glpiaudit45_amd64.deb`.
SHA-256: `fe53882a9921810854866d5da276f8b207b8f5af7d4ca5b5592ba66ca7ee0f98`.

## Laboratório

Audit45 instalada e serviço ativo em 10.100.2.53. Backup frio comparado
arquivo a arquivo em `/var/backups/schipmyserver/glpi-before-vector45-20260927`;
audit44 preservada para rollback. Produção não foi alterada.

GLPI validado: cinco de cinco cenários de atribuição iguais ao MariaDB,
incluindo 9.269 linhas no agregado. Corpus nove de onze comparações completas
iguais; index_order_a/index_order_b continuam distintos apenas no EXPLAIN,
com hashes de resultados iguais. Benchmark cinco de cinco com resultados
iguais. Hashes de conteúdo de chamados e usuários coincidiram.
CHECK TABLE retornou OK para glpi_tickets, glpi_tickettasks,
glpi_tickets_users e glpi_users. Resumo sem registros pessoais coletado;
os três JSONs brutos temporários foram removidos. Container descartável
removido após coleta e conferência das evidências.
