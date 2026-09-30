> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# Agregados decimais largos — 27/09/2026

## Problema e implementação

Na audit41, SUM de valores BIGINT UNSIGNED válidos podia devolver números
negativos: `18446744073709551615 + 18446744073709551614 + 1` retornava `-2`
em vez de `36893488147419103230`. A primeira matriz encontrou 31 diferenças
em 124 casos; a extensão para expressões e relações temporárias encontrou
39 em 140. Médias e HAVING também eram afetados.

O acumulador mantém o caminho de 64 bits com adição verificada e promove
para 128 bits somente quando o valor, a escala ou o total exigem. O valor
decimal largo preserva escala e sinal através da avaliação SQL, comparação,
formatação e operações decimais testadas. AVG divide antes de ampliar a
escala, evitando overflow intermediário desnecessário. No modo MySQL usa
quatro casas adicionais e arredondamento; o protocolo PostgreSQL mantém
seu comportamento anterior de divisão.

O novo discriminante `SQLV_DEC128` reutiliza os campos existentes de
`Tsql_val`: i/u contêm os bits e dec a escala. Nenhuma struct pública mudou
de tamanho; valores anteriores do enum foram preservados. O acumulador
adicional é privado do executor. Não houve migração do formato persistente.

Relações temporárias já usavam decimais de 128 bits, mas o avaliador, o
comparador rápido de ORDER BY e o comparador nativo de WHERE usavam somente
64. A chave rápida de GROUP BY também não comportava o valor inteiro.
Esses caminhos foram corrigidos, mantendo os atalhos para colunas de até
64 bits. ABS passa a
preservar o tipo decimal de seu argumento; comparações derivadas e a
ordenação de chaves numéricas de grupos evitam double quando os textos
representam valores exatos.
Comparações de resultado largo com literal numérico entre aspas também
preservam precisão: `SUM(v)='36893488147419103229'` não pode aceitar um
total igual a `36893488147419103230`. O MariaDB confirmou a distinção.

As fixtures também revelaram acessos desalinhados na gravação e formatação
de valores de 128 bits e na gravação/leitura de inteiros nativos. Foram
trocados por cópias de bytes compatíveis com registros compactos.

## Testes e limites

Teste diferencial `test/aggregate_wide_review.py`, alvo
`make aggregatewidecheck`: soma, média, nulos, conjuntos vazios, overflow
com sinal e sem sinal, decimal, expressão, GROUP BY, HAVING, ORDER BY,
UNION, CTE e aritmética sobre agregados. Comparação com MariaDB via pacotes
instalados no container descartável `schip-aggregate42`, em subspace.

O limite continua sendo a capacidade do decimal intermediário de 128 bits;
isto não implementa DECIMAL(65) nem toda a aritmética arbitrária do MariaDB.
Os caminhos de acumulação verificam overflow em vez de aceitar wraparound.
SUM(DISTINCT ...) e AVG(DISTINCT ...) continuam explicitamente rejeitados
pelo parser; esta rodada não implementa essas variantes.

Pacote final `0.5.8~glpiaudit42`: **176 casos diferenciais, zero divergências**.
Verificações locais: statements 44/0, SQL 851/0, PostgreSQL 333/0 e uma
divergência já declarada, agregação 523/0. ASan/UBSan/LSan: 523/0 e contratos
da árvore sem falhas ou diagnósticos, com sete módulos instrumentados.
O último acréscimo de teste reutilizou os objetos instrumentados e relinkou
o harness para conferir a acumulação larga em grupos alocados dinamicamente.

Medição de CPU em `/proc/PID/stat`, incluindo worker, com 16.384 linhas,
10 aquecimentos e três lotes de 1.000 consultas por caso. A primeira
implementação, que usava 128 bits incondicionalmente, custou aproximadamente
1,00 s contra 0,81 s para SUM. Essa versão foi substituída pelo caminho de
64 bits com promoção. Resultados e harness ficam na pasta de evidências;
nenhuma destas medidas demonstra superioridade geral sobre MariaDB.

Na última medição do pacote final, medianas por lote: SUM 0,81→0,83 s,
AVG 0,83→0,83 s e GROUP BY/SUM 2,16→2,19 s. As diferenças de até cerca de
2,5% não sustentam alegação de ganho geral; a regressão de aproximadamente
23% da primeira implementação de SUM deixou de aparecer. Amostras anteriores
da versão otimizada oscilaram para ambos os lados. AVG agora também devolve
o arredondamento MySQL correto, portanto seu texto difere do baseline.

SHA-256 do pacote: `05dcc6fdfd34a86aa3ced53fc5752ed076b0805ddf68bb84603cd9d6fecb1cff`.

A matriz ampla do pacote final manteve 291 casos iguais, 61 com o mesmo
código de erro e seis lacunas conhecidas: name_unicode_33, name_unicode_64,
decimal65, generated_column, view e view_create. Evidência em `spec.json`.

## Instalação e validação no GLPI

Audit42 instalada e serviço ativo em 10.100.2.53. Backup frio verificado
por comparação de arquivos em
`/var/backups/schipmyserver/glpi-before-aggregate42-20260927`;
pacote audit41 preservado para rollback. Produção não foi alterada.

Atribuições: cinco de cinco cenários iguais ao MariaDB, incluindo o agregado
com 9.269 linhas. Corpus: nove de onze comparações completas iguais;
`index_order_a` e `index_order_b` diferem apenas no EXPLAIN, com hashes dos
resultados iguais e índice `status` escolhido nos dois servidores.
Os cinco cenários do benchmark mantiveram igualdade de resultados.
Hashes de conteúdo de chamados e usuários coincidiram com MariaDB.
CHECK TABLE retornou OK para glpi_tickets, glpi_tickettasks,
glpi_tickets_users e glpi_users.

Resumo sem registros pessoais em `glpi-summary.json`; logs de instalação,
validação e CHECK estão na mesma pasta de evidências. Os três JSONs brutos
temporários desta verificação foram removidos após a coleta do resumo.
