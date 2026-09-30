> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Correção de collation e índices do GLPI

26/09/2026 — pacote `0.5.8~glpiaudit32`, instalado no laboratório
`10.100.2.53`. Produção não foi alterada.

## Resultado

A matriz SQL de collation passou de **88 divergências em 160 consultas para
zero**. A ordenação textual do corpus real do GLPI também passou a coincidir
com MariaDB. As cinco comparações de responsáveis continuam iguais, incluindo
a agregação dos **9.269 chamados**. O conteúdo integral de `id,name` dos
chamados e `id,name,realname,firstname` dos usuários tem o mesmo SHA256 nas
duas engines, antes e depois de reiniciar o serviço atualizado.

Isso corrige uma divergência de comparação/ordenação textual, não uma nova
troca de técnico por lookup. A correção anterior de aliases dos JOINs continua
validada. O caso de `tonne.linhares` permanece coberto pelo teste de atores.

## Implementação

- O modo de collation textual passa a ser persistido nos bits superiores de
  `s_field.dec`, sem mudar o tamanho das estruturas públicas. Modo zero mantém
  a interpretação dos catálogos antigos. Os bits inferiores continuam sendo
  o subtipo textual; escalas numéricas não mudam.
- `utf8mb4_unicode_ci` usa pesos UCA 4.0 na comparação, igualdade, agrupamento,
  DISTINCT, MIN/MAX, ordenação, JOIN e codificação das chaves. Binário usa
  PAD SPACE com espaços virtuais, inclusive nas comparações com tabulação.
  LIKE preserva suas regras próprias: `_` consome um caractere UTF-8 e
  expansões de igualdade não viram dois caracteres do padrão.
- CREATE herda COLLATE da tabela. ALTER reconstrói as chaves e verifica
  duplicatas antes de publicar o novo esquema. Conflito UNIQUE retorna 1062
  e conserva os dados e o esquema anterior.
- Índices não únicos usam prefixos dos pesos do valor completo. UNIQUE com
  prefixo continua contando caracteres. Uma chave UNIQUE parcial não é usada
  como atalho de igualdade completa quando poderia perder correspondências
  por expansões ou caracteres ignoráveis.
- JOIN codifica o texto lógico, verifica a comparação completa e evita usar
  um índice incompatível com a collation da comparação. ORDER BY não considera
  um prefixo insuficiente como ordenação integral do valor.
- GROUP BY e DISTINCT deixam de depender de identidades textuais truncadas;
  as chaves canônicas completas são comparadas, inclusive em colisões de hash.
  O resultado derivado de COUNT recebe tipo numérico no protocolo.
- A estimativa de custo compara amostras e literais na mesma codificação do
  índice. A leitura normal usa uma visão emprestada dos bytes do campo,
  evitando alocar heap a cada chave.
- A instrumentação de `dbschip.c` revelou dois comportamentos indefinidos
  adicionais: aritmética sobre ponteiro nulo no dimensionamento do esquema
  e VLA de tamanho zero na inicialização de tabela Raw. Ambos foram corrigidos.

## Validação

| Verificação | Resultado |
|---|---:|
| Comparação de pesos/pares com MariaDB | 150.284 asserções, zero falhas |
| Matriz SQL original, pacote instalado | 160 casos, zero divergências |
| Ciclo DDL/DML, pacote instalado | 142 casos, zero divergências |
| Reabertura após reinício, pacote instalado | 21 casos, zero divergências |
| Planos, seed 73 e metadados estritos | 167 casos, zero divergências |
| Escolha de índices | 8 casos, zero falhas |
| groupstress | 282 verificações, zero falhas |
| SQL | 851 verificações, zero falhas |
| PostgreSQL | 333 verificações, zero falhas; 1 divergência já declarada |
| Transações | 43 verificações, zero falhas |
| ASan/UBSan/LSan, seis módulos instrumentados | 282 verificações; nenhum diagnóstico |

Os testes de ciclo cobrem textos longos, expansões, caracteres ignoráveis,
índices parciais, UNIQUE, LIKE, funções, GROUP/DISTINCT, JOIN, atualização,
remoção, rollback, ALTER bem-sucedido e migração recusada por duplicata.

Há **quatro casos em que o próprio MariaDB retorna resultados diferentes com
índice parcial e com varredura**. O teste registra ambos e usa explicitamente
`IGNORE INDEX` como referência semântica nesses casos. Não são quatro falhas
escondidas: os JSON incluem `reference_sql`, `reference_indexed_equal` e as
duas respostas. A fase de reabertura repete um desses casos.

A auditoria geral de 358 casos resulta em **283 MATCH + 61 SAME_ERROR_CODE**.
As antigas falhas DATA e ACCEPTS_REFERENCE_REJECTED ligadas à collation sumiram.
Restam 14 itens: quatro METADATA (`cast_fraction`, `json_scalar`, `char_spaces`,
`enum`); seis SETUP_GAP (nomes Unicode longos, DECIMAL65, coluna gerada e views);
três REJECTS_VALID (aliases longos); um WARNINGS (`repeat_rounding`). Esses
itens não estão resolvidos por este pacote.

## Laboratório e reversão

Foi feita cópia fria, conferida por `diff -qr`, antes da atualização:

`/var/backups/schipmyserver/glpi-before-collation32-20260926`

O pacote audit22 correspondente também foi preservado em
`/var/backups/schipmyserver/`. Para reverter, parar o serviço e restaurar
**o banco anterior junto com o pacote audit22**. Reinstalar somente o binário
antigo não é uma reversão válida depois da conversão das chaves.

Foram migrados explicitamente para `VARCHAR(255) COLLATE utf8mb4_unicode_ci
DEFAULT NULL` os campos:

- `glpi_tickets.name`;
- `glpi_users.name`;
- `glpi_users.realname`;
- `glpi_users.firstname`.

Outras colunas antigas não foram convertidas automaticamente. A grafia
existente em `.colmeta`, sozinha, não ativa o novo formato. Os índices de nome,
inclusive `name_lookup64`, foram preservados e reconstruídos pela migração.
`CHECK TABLE` retornou OK para tickets, tickettasks, tickets_users e users.
O serviço permaneceu ativo após reinício e nova validação de conteúdo/atores.

O corpus real passou de 8/11 para 9/11 respostas integralmente iguais. Os
dois itens restantes comparam EXPLAIN: ambos escolhem `status` nas duas engines,
mas diferem nas colunas do plano e na estimativa exibida de linhas
(MariaDB 271, Schip 9.269). Isso permanece como pendência de EXPLAIN.

## Desempenho e limites

As cinco consultas focadas continuam com resultados iguais e usando
`name_lookup64`. Nos lotes curtos do laboratório, a contagem por nome presente
mediu 0,20 ms CPU antes e 0,30 ms depois; a pesquisa ordenada, 0,20 e 0,33 ms.
O caso ausente chegou a zero ticks no lote posterior, evidenciando a resolução
insuficiente dessa medição. O laboratório compartilha os processos com outras
requisições e o contador soma seus tempos. Esses números não sustentam uma
conclusão de ganho, nem isolam o custo da mudança; é necessária uma comparação
controlada e mais longa para concluir sobre regressão de desempenho.

Os pesos aumentam a largura física dos índices textuais. Chaves acima do
limite do cursor da árvore são recusadas. Não há alegação de suporte a todas
as collations, de conversão de todo catálogo legado ou de superioridade geral
de desempenho sobre MariaDB.

## Evidências

Resultados sintéticos e resumos do GLPI sem nomes/valores de chamados estão
em correcao-collation-glpi-2026-09-26 (referência interna).
Os resultados de atores foram reduzidos a contagens e hashes.

SHA256 do pacote audit32:
`546d6345e29d1be1d16a69a81e329a32e69fe2192c50ee2d9f721cdf8752097d`.
