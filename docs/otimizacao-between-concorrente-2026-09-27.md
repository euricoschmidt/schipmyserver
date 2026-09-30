> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Faixas BETWEEN concorrentes no mesmo índice — audit50

## Mudança

O estimador amostral ignorava candidatas numéricas quando todas usavam o
mesmo índice. Isso mantinha a prioridade estática de BETWEEN ou a primeira
faixa textual, mesmo quando outro BETWEEN ou limite simples era muito mais
seletivo. A redução de limites simples da audit49 não cobre esses casos.

Em `dbsql_scan_cost.inc`, a comparação amostral agora também ocorre quando
há mais de uma candidata e pelo menos uma delas é BETWEEN, mesmo com um só
índice. A amostra continua limitada a 64 posições. Nenhum predicado, limite
ou filtro é alterado. Sem mudança de ABI, chaves ou formato persistente.

Não é uma interseção geral de intervalos: escolhe uma das faixas candidatas
e mantém os demais predicados como filtros. Tabelas pequenas, amostras
insuficientes e candidatos opacos conservam as salvaguardas anteriores.
A amostra não garante a melhor escolha para toda distribuição de dados.

## Verificação

Novo `test/between_choice_review.py`, alvo `make betweenchoicecheck`: 224
casos com INT negativo, BIGINT UNSIGNED alto, DECIMAL(18,2)/DECIMAL(30,2),
limites fracionários, duas ordens dos predicados, ordenação, LIMIT/OFFSET,
NULL, OR/NOT e DML. Além dos resultados, exige kv e estimativa de até 32
linhas nas consultas seletivas da fixture de 1.027 linhas.

Pacotes instalados no container descartável schip-range50 em subspace:
audit49, zero divergências de resultados e 160 planos com faixa larga;
audit50, zero divergências e zero planos com faixa larga. Referência MariaDB
conferida com e sem kv, sem divergências internas nesta matriz.

Suítes locais: groupstress 584/0, SQL 851/0, statements 44/0, PostgreSQL
333/0 e uma divergência anteriormente declarada. ASan/UBSan/LSan: 584/0,
contratos da árvore sem falhas e nenhum diagnóstico; dbsql reinstrumentado,
demais seis módulos instrumentados reutilizados.

Regressões: limites redundantes 632/0, planos fracionários 176/0, ambos sem
planos inadequados; faixas fracionárias 1.200/0; vetores IN 208/0 e zero
planos inadequados; limites de índices 146/0; aliases/planos 167/0 inclusive
metadados. Permanecem as quatro diferenças internas do MariaDB documentadas
na audit48, usadas com referência por varredura na matriz fracionária.

## CPU

16.384 linhas, dez aquecimentos, três lotes de mil consultas. CPU somada
do servidor e worker em `/proc/PID/stat`, resolução 0,01 s. Resultados
conferidos em cada execução. Medianas audit49 → audit50:

| Predicados | CPU por mil execuções |
|---|---:|
| BETWEEN 0 AND 20000, seguido de BETWEEN 8192 AND 8194 | 2,17 → 0,04 s |
| Mesmos BETWEEN, ordem inversa | 0,02 → 0,03 s |
| BETWEEN 0 AND 20000 AND v>16380 | 2,05 → 0,03 s |
| BETWEEN 0 AND 20000 AND v<4 | 2,04 → 0,04 s |
| Apenas BETWEEN 8192 AND 8194 | 0,03 → 0,03 s |
| id=8192 | 0,02 → 0,02 s |

Os casos lentos deixam de ler a faixa larga. O controle com dois BETWEEN
já seletivos ficou 0,01 s acima, incluindo a nova comparação amostral.
Esse recorte não demonstra superioridade geral sobre MariaDB ou sobre toda
a carga do GLPI.

Pacote `build/schipmyserver_0.5.8~glpiaudit50_amd64.deb`.
SHA-256: `27a2778a1fd59143106ac9518ed8ea6354387e7d2656d56299207f540087b627`.
Evidências em `otimizacao-between-concorrente-2026-09-27/`.

## Laboratório

Audit50 instalada e serviço ativo em 10.100.2.53. Backup frio em
`/var/backups/schipmyserver/glpi-before-range50-20260927`, comparado arquivo
a arquivo; audit49 preservada para rollback. Produção não alterada.

GLPI: cinco de cinco cenários de atribuição iguais, incluindo 9.269 linhas
no agregado. Corpus nove de onze comparações completas iguais; as duas
diferenças conhecidas de EXPLAIN em index_order_a/index_order_b mantêm
hashes dos resultados iguais. Benchmark cinco de cinco com resultados
iguais; hashes de conteúdo de chamados e usuários coincidem com MariaDB.
CHECK TABLE retornou OK para glpi_tickets, glpi_tickettasks,
glpi_tickets_users e glpi_users. Resumo sanitizado coletado; três JSONs
brutos temporários e container descartável removidos após coletar evidências.
