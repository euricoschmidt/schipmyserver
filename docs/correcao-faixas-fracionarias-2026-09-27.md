> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Comparações e faixas sem arredondar literais — audit47

## Problema e correção

Comparações simples convertiam o literal para o formato de armazenamento da
coluna. Isso fazia `INT 1 = 1.5` ser verdadeiro e `INT 0 < 0.005` ser falso.
O mesmo problema afetava BETWEEN, limites do índice, UPDATE e DELETE. A
expressão `v+0` podia produzir resultado diferente de `v`.

Em `libschip/src/dbsql.c`, a comparação nativa agora exige que a conversão
preserve o valor do literal. O teste de representabilidade da audit46 foi
centralizado e compartilhado com as comparações escalares. Quando há perda,
o filtro compara valores tipados com o literal original. O planejador não
usa o limite arredondado para restringir candidatos, inclusive ao combinar
um limite inferior exato com outro superior inexato.

BETWEEN com extremo NULL usa a árvore de expressões para preservar a lógica
ternária: `v NOT BETWEEN 1 AND NULL` deve selecionar `v<1`, pois FALSE AND
UNKNOWN é FALSE. O caminho anterior perdia essas linhas.

Sem mudança de ABI, formato persistente ou chaves armazenadas. Limites
representáveis conservam o caminho nativo e os índices. Limites inexatos
podem exigir varredura; converter esses limites em faixas seguras com
arredondamento direcional fica como otimização posterior, com testes próprios.
Datas e timestamps conservam o tratamento anterior.

## Validação

Novo `test/fractional_range_review.py`, alvo `make fractionalrangecheck`:
1.200 casos contra MariaDB; INT, TINYINT UNSIGNED, BIGINT UNSIGNED, DECIMAL
e DOUBLE; com/sem índice, coluna/expressão, textos numéricos, expoentes,
NULL, operadores relacionais, BETWEEN, UPDATE e DELETE. Audit46 instalada:
244 divergências. Pacote audit47 instalado no container descartável
schip-range47 em subspace: zero divergências.

Regressões: IN fracionário 320/0; vetores IN 208/0 e zero planos inadequados;
limites de índices 146/0; planos/aliases 167/0, inclusive metadados.
Suítes locais: groupstress 578/0, SQL 851/0, statements 44/0, PostgreSQL
333/0 e uma divergência já declarada. ASan/UBSan/LSan: 578/0, contratos da
árvore sem falhas e nenhum diagnóstico. dbsql reinstrumentado; demais seis
módulos instrumentados reutilizados.

## CPU e pacote

Fixture com 16.384 linhas, dez aquecimentos e três lotes de mil consultas.
CPU do servidor e worker em `/proc/PID/stat`; resolução 0,01 s.
Medianas audit46 → audit47:

| Controle | CPU por mil consultas | Plano audit47 |
|---|---:|---|
| Chave primária id=8192 | 0,02 → 0,02 s | ref, id |
| Decimal v=0.01 | 0,04 → 0,05 s | ref, kv |
| Decimal 0.01≤v≤0.03 | 0,11 → 0,11 s | range, kv |
| Decimal IN(0.01,0.03) | 0,07 → 0,08 s | range, kv |

Resultados conferidos a cada execução. Os controles mantêm índices; os
tempos curtos não permitem concluir ganho de velocidade, ausência de
pequeno custo adicional ou superioridade geral sobre MariaDB.

Pacote `build/schipmyserver_0.5.8~glpiaudit47_amd64.deb`.
SHA-256: `587bda9a2657aae5fe22bc2b8c0e9258d363be56e5bf88795312f8672cd17489`.
Evidências em `correcao-faixas-fracionarias-2026-09-27/`.

## Laboratório

Audit47 instalada e serviço ativo em 10.100.2.53. Backup frio em
`/var/backups/schipmyserver/glpi-before-range47-20260927`, comparado arquivo
a arquivo; pacote audit46 preservado para rollback. Produção não alterada.

GLPI: cinco de cinco cenários de atribuição iguais ao MariaDB, incluindo
9.269 linhas no agregado. Corpus nove de onze comparações completas iguais:
index_order_a/index_order_b mantêm diferenças de apresentação/estimativas
no EXPLAIN, com hashes dos resultados iguais. Benchmark cinco de cinco com
resultados iguais. Hashes de conteúdo de chamados e usuários coincidem.
CHECK TABLE retornou OK para glpi_tickets, glpi_tickettasks,
glpi_tickets_users e glpi_users. Evidências sanitizadas coletadas; container
descartável e três JSONs brutos temporários removidos após a coleta.
