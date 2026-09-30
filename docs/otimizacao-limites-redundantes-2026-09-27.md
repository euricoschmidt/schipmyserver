> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Limites redundantes e escolha de índice — audit49

## Problema e mudança

O planejador combinava uma condição inferior com o primeiro limite superior
encontrado. Também podia conservar o primeiro de vários limites inferiores.
Assim, `v>0 AND v<20000 AND v<4` lia uma faixa muito maior que a consulta
equivalente `v>0 AND v<4 AND v<20000`. Com outro índice disponível, essa
faixa excessiva também podia distorcer a escolha por custo.

Em `libschip/src/dbsql.c`, `sql_scan_upper` seleciona o menor limite superior
seguro para a coluna. A mesma função é usada na estimativa e na execução.
`sql_scan_bound_dominated` remove das candidaturas limites nativos cuja
faixa contém a de outro limite obrigatório do mesmo lado. Todos os
predicados permanecem no filtro SQL; só o acesso é escolhido de outra forma.

A comparação é entre sondas físicas, respeitando os tipos/sinais e os
vizinhos conservadores da audit48. Apenas condições garantidas pelo AND da
raiz participam; condições dentro de OR/NOT não estreitam a faixa externa.
Datas sem representação nativa conservam o tratamento anterior. Não há
mudança de ABI ou formato persistente, index merge novo, nem otimizador
geral para interseções de BETWEEN/IN.

## Verificação

Novo `test/redundant_bounds_review.py`, alvo `make redundantboundscheck`:
632 casos. Inclui todas as 24 permutações de quatro limites, com/sem índice
concorrente em flag; INT negativo, BIGINT UNSIGNED alto, DECIMAL(18,2) e
DECIMAL(30,2), ordenação/LIMIT, duplicatas, NULL, OR/NOT, faixas contraditórias
e UPDATE/DELETE. Referência MariaDB por varredura sem kv; também são
registrados os resultados com índice, sem divergências nesta matriz.

Audit48 instalada: resultados corretos, 144 planos sem kv apesar da faixa
estreita. Audit49 instalada no container descartável schip-range49 em
subspace: zero divergências e zero planos sem o índice esperado.

Suítes locais: groupstress 584/0, SQL 851/0, statements 44/0, PostgreSQL
333/0 e uma divergência já declarada. ASan/UBSan/LSan: 584/0, contratos da
árvore sem falhas, nenhum diagnóstico; dbsql reinstrumentado, demais seis
módulos instrumentados reutilizados.

Regressões: faixas fracionárias 1.200/0; planos fracionários 176/0 e zero
planos inadequados (quatro diferenças internas do MariaDB já documentadas
na audit48); vetores IN 208/0 e zero planos inadequados; limites de índices
146/0; planos/aliases 167/0, inclusive metadados.

## CPU

16.384 linhas, dez aquecimentos, três lotes de mil consultas. CPU somada
do servidor e worker em `/proc/PID/stat`, resolução 0,01 s. Resultados
verificados a cada execução. Medianas audit48 → audit49:

| Predicados | CPU por mil execuções |
|---|---:|
| v>0 AND v<20000 AND v<4 | 2,47 → 0,03 s |
| v>0 AND v<4 AND v<20000 | 0,02 → 0,03 s |
| v>0 AND v>16380 AND v<20000 | 2,71 → 0,03 s |
| v>16380 AND v>0 AND v<20000 | 0,03 → 0,04 s |
| flag=1 AND v>0 AND v<20000 AND v<4 | 0,04 → 0,04 s |
| id=8192 | 0,02 → 0,02 s |

Os dois casos lentos deixaram de depender da ordem textual para restringir
a leitura. Variações de 0,01 s nos controles curtos não excluem um pequeno
custo adicional. Ganho medido contra audit48, não contra MariaDB nem sobre
a carga completa do GLPI.

Pacote `build/schipmyserver_0.5.8~glpiaudit49_amd64.deb`.
SHA-256: `521283e72c676a863160b84a595a68fe0a090371dd55e2cc14472476ccea6340`.
Evidências em `otimizacao-limites-redundantes-2026-09-27/`.

## Laboratório

Audit49 instalada e serviço ativo em 10.100.2.53. Backup frio em
`/var/backups/schipmyserver/glpi-before-range49-20260927`, comparado arquivo
a arquivo; audit48 preservada para rollback. Produção não alterada.

GLPI: cinco de cinco cenários de atribuição iguais, incluindo 9.269 linhas
no agregado. Corpus nove de onze comparações completas iguais; as duas
diferenças conhecidas de EXPLAIN em index_order_a/index_order_b mantêm hashes
dos resultados iguais. Benchmark cinco de cinco com resultados iguais;
hashes de conteúdo de chamados e usuários coincidem com MariaDB.
CHECK TABLE retornou OK para glpi_tickets, glpi_tickettasks,
glpi_tickets_users e glpi_users. Resumo sanitizado coletado; três JSONs
brutos temporários e container descartável removidos após coletar evidências.
