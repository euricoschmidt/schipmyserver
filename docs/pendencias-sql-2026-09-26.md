> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# Pendências SQL: tipos, erros e controle de desempenho

Laboratório `10.100.2.53` atualizado para `0.5.8~glpiaudit20` em 26/09/2026.
Serviço ativo, porta 3316 disponível. Produção não foi alterada; pacote do
host Subspace permanece em `0.5.7`. O contêiner de validação foi descartado.

## Correções entregues

- Subconsultas escalares correlacionadas passam a anunciar o tipo declarado
  da projeção. Antes, números eram anunciados como texto. O resolvedor obtém
  tipo, tamanho e precisão sem executar a consulta para inferir o resultado;
  funciona também com NULL, subconsulta vazia e resultado externo vazio.
- Negação de colunas inteiras no dialeto MySQL anuncia BIGINT, preservando
  a largura necessária para o resultado. Não altera a regra do PostgreSQL.
- Divisão por zero em INSERT de várias tuplas conserva a categoria de erro
  mesmo quando a mensagem inclui a posição da tupla: código 1365 em vez de
  1064. O corpus verifica que ambas as engines desfazem o INSERT inteiro.
- EXECUTE PostgreSQL com argumentos excedentes informa a aridade esperada
  e recebida. A avaliação de expressões preserva a contagem sem escrever
  além dos buffers alocados para os parâmetros declarados.

Implementação em `../lib/libschip/src/dbsql.c` e
`src/schipmyserverd.c`. Reutiliza campos existentes do plano; não altera
ABI, representação dos registros ou índices persistidos. A inferência de
subconsulta tem guarda de 32 níveis; operações de conjunto continuam no
caminho anterior de reconciliação de tipos.

## Verificação

- Matriz ampliada: **167 consultas × 3 sementes = 501 comparações iguais**
  em dados, ordem e tipos do protocolo. Inclui datas, decimais, texto,
  números, NULL e conjuntos vazios. As quatro divergências de metadados
  desta matriz foram eliminadas.
- `make planreviewcheck` passa a exigir `--strict-metadata` por padrão.
  Oito decisões de plano controladas: zero falhas.
- Prepared statements: **73 verificações, zero falhas**, incluindo a nova
  regressão de excesso de expressões nos argumentos.
- Suítes finais: agrupamento/ordenação 232/0, SQL 851/0, dialeto 506/506,
  PostgreSQL 333/0 com uma divergência previamente declarada, triggers 29/0
  e transações 43/0. `pgdialetocheck` foi pulado por indisponibilidade do
  PostgreSQL de referência; não foi contado como aprovação.
- ASan/UBSan/LeakSanitizer: **232 verificações, zero falhas e diagnósticos**;
  dbsql/dbflat/dbvar instrumentados, UBSan configurado para parar no erro.
- GLPI: cinco consultas de atribuição iguais, incluindo a listagem agregada
  de **9.269 chamados**; oito SELECTs adicionais iguais. Persistem a diferença
  conhecida de ordenação textual e duas diferenças de representação do EXPLAIN.
- CHECK TABLE em tickets, tickettasks, tickets_users e users: **OK**.
  Heap de nomes dos chamados permanece com **19.478.244 bytes**.

O corpus amplo de 358 casos terminou com 282 MATCH, 60 SAME_ERROR_CODE,
4 METADATA, 6 SETUP_GAP, 3 REJECTS_VALID, 1 DATA,
1 ACCEPTS_REFERENCE_REJECTED e 1 WARNINGS. O erro de divisão mudou de
ERROR_CODE para SAME_ERROR_CODE. **Os outros 16 casos continuam pendentes**;
as quatro diferenças de metadados desse corpus são distintas das corrigidas
na matriz direcionada.

## Desempenho isolado com dados GLPI

Exportação somente de leitura de `glpi_tickets`, importada em base descartável
no mesmo contêiner: 9.269 linhas, IDs 2–9312, soma dos IDs 43.171.705.
Alternância de pacotes reais instalados: audit19 → audit13 → audit20.
Mesmo servidor, base e consultas; sem outros testes concorrentes durante
as medições abaixo. Dez aquecimentos e cinco lotes de 100 execuções por
consulta. CPU medida em `/proc/*/stat`, resolução de 100 Hz; hashes de
resultados coincidem entre versões.

| Consulta | audit13 CPU / parede | audit20 CPU / parede |
|---|---:|---:|
| OR com índice | 1,40 / 1,51 ms | 1,40 / 1,51 ms |
| OR com varredura (`id+0`) | 2,90 / 2,93 ms | 2,90 / 2,92 ms |
| ORDER BY data, LIMIT 100 | 1,00 / 1,63 ms | 1,00 / 1,66 ms |

São medianas dos cinco lotes. A lentidão próxima de 12 ms observada no
laboratório compartilhado **não se reproduziu neste controle**. Isso não
prova a causa da variação original nem superioridade geral sobre MariaDB:
o controle usa uma tabela exportada/reimportada, não a imagem física inteira
do laboratório, e cobre apenas as três consultas descritas.

## Pendências relevantes que permanecem

**Collation Unicode e UNIQUE continuam incorretos em caminhos conhecidos.**
`utf8mb4_unicode_ci` ainda funciona como metadado em partes da implementação;
comparações binárias permitem `ABC`/`abc` em UNIQUE e alteram ordenação.
Não foi aplicado um lowercase parcial: comparação, agrupamento, busca,
unicidade e migração dos índices existentes precisam concordar.

Também permanece o índice textual não único com prefixo físico de 16 bytes
em VARCHAR externo compacto. No GLPI, milhares de nomes compartilham esse
prefixo; as correções desta entrega não eliminam esse custo de busca.
Os demais limites do corpus — aliases longos, identificadores Unicode,
views/generated columns, quatro tipos e avisos — estão preservados nas
evidências, sem serem apresentados como compatibilidade concluída.

## Evidências

Resultados e scripts (referência interna): matriz por semente,
corpus completo comprimido, planos, sanitizadores, prepared statements,
resumos GLPI sem nomes de usuários e medições de CPU por lote. A exportação
temporária de chamados e o contêiner foram removidos depois da validação.

Pacote: `build/schipmyserver_0.5.8~glpiaudit20_amd64.deb`.
SHA256: `3d17f9f9f00c85070aaabd4961b30a51e37e1db0f7498b6cf827bc50bac8b930`.
