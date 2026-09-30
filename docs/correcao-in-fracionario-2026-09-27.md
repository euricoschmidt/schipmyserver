> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# IN fracionário: comparação sem arredondar o literal — audit46

## Problema

O cache nativo de IN convertia cada literal para o formato de armazenamento
da coluna. Isso fazia INT 1 coincidir com IN(1.5), e podia fazer um valor
decimal de escala 2 coincidir com outro de escala maior. O resultado variava
entre `v IN(...)` e `v+0 IN(...)`. NOT IN invertia o resultado errado;
UPDATE e DELETE também podiam atingir linhas indevidas.

## Correção

Em `libschip/src/dbsql.c`, a preparação das sondas numéricas verifica se a
conversão preservou o valor. Valores não representáveis exatamente não entram
no cache de sondas. O filtro genérico numérico compara valores tipados, sem
converter o literal para a escala da coluna. Listas mistas mantêm sondas
para os valores representáveis: DECIMAL(18,2) IN(0.005,1.25) continua usando
o índice para 1.25 e não aceita 0.005 arredondado.

O caminho de vetores inteiros da audit45 já preserva a precisão; a verificação
adicional não é repetida nele. Datas/timestamps conservam o tratamento
anterior. Não há mudança em estruturas públicas, formato persistente ou
chaves gravadas. Listas sem sondas nativas válidas conservam o filtro genérico;
esta rodada não implementa um plano de resultado vazio para todos esses casos.

## Verificação

`test/fractional_in_review.py`, alvo `make fractionalincheck`: 320 casos
contra MariaDB, com INT, BIGINT UNSIGNED, DECIMAL e DOUBLE, com/sem índice,
IN/NOT IN, NULL, textos numéricos, expoentes, expressões, UPDATE e DELETE.
Baseline audit45 instalada: 68 divergências. Pacote audit46 instalado no
container descartável schip-in46, em subspace: zero divergências.

Regressão de vetores: 208 casos, zero divergências e zero planos inadequados.
Planos/aliases: 167 consultas, resultados e metadados iguais ao MariaDB.
Suítes locais: agregação 573/0, SQL 851/0, statements 44/0, PostgreSQL
333/0 e uma divergência anteriormente declarada. ASan/UBSan/LSan: 573/0,
contratos da árvore sem falhas e nenhum diagnóstico; dbsql reinstrumentado,
demais seis módulos instrumentados reutilizados.

Pacote: `build/schipmyserver_0.5.8~glpiaudit46_amd64.deb`.
SHA-256: `0c64b37aecf3bf706d31bd97b1a02b695b6bf5d718c767552ba0d7fecc55d858`.
Evidências em `correcao-in-fracionario-2026-09-27/`; in46-before.json
registra a matriz inicial com 288 casos, baseline45.json contém os 320 finais.

## CPU e instalação

Fixture com 16.384 linhas e índice decimal, dez aquecimentos e três lotes
de mil consultas. CPU do servidor e worker em `/proc/PID/stat`; resultados
conferidos em cada execução. Medianas audit45→audit46: IN(0.01,0.03), com
328 resultados contados, 0,07→0,07 s; IN(1.25,2.50), sem resultados,
0,04→0,04 s. Ambos mantiveram o índice kv. Os dois controles de vetores
grandes marcaram 0,33/0,33 s, como na audit45. Resolução de CPU: 0,01 s.
Isso preserva o desempenho nesse recorte; não demonstra superioridade geral
sobre MariaDB nem mede toda a carga do GLPI.

Audit46 instalada e serviço ativo em 10.100.2.53. Backup frio em
`/var/backups/schipmyserver/glpi-before-fraction46-20260927`, comparado
arquivo a arquivo; audit45 preservada para rollback. Produção não foi alterada.

Validação GLPI: cinco de cinco cenários de atribuição iguais ao MariaDB,
incluindo 9.269 linhas no agregado. Corpus nove de onze comparações completas
iguais: os dois casos index_order_a/index_order_b continuam diferentes no
EXPLAIN, com hashes dos resultados iguais. Benchmark cinco de cinco com
resultados iguais. Hashes de conteúdo de chamados e usuários coincidiram.
CHECK TABLE retornou OK para glpi_tickets, glpi_tickettasks,
glpi_tickets_users e glpi_users. Resumo sem registros pessoais coletado;
os três JSONs brutos temporários e o container descartável foram removidos
após a coleta das evidências.
