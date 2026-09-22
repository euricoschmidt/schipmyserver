<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Implementação da compatibilidade MariaDB — em andamento

Autorização: implementar os seis lotes apresentados após a auditoria de 10/09/2026. Referência MariaDB 11.8/InnoDB, preservando o dialeto PostgreSQL. Esta página acompanha trabalho em andamento; não é declaração de conclusão ou homologação.

## Lote atual: integridade de gravação

- Conversão SQL numérica com limites verificados por dígitos decimais, sem depender de ponto flutuante nos extremos BIGINT/DECIMAL.
- STRICT rejeita overflow e conteúdo inválido; modo permissivo ajusta valores e produz avisos.
- VARCHAR conta caracteres UTF-8, preserva sequências completas e rejeita codificação inválida. O limite físico do prefixo inline não muda.
- Lista dinâmica de avisos, contabilizada no orçamento de memória, transferida ao resultado e à sessão; contador nos pacotes MySQL e SHOW WARNINGS.
- Propagação de falhas na atualização por ON DUPLICATE KEY; validação também no caminho legado de UPDATE por expressão.
- DELETE usa transação de instrução e savepoint quando já existe transação, como INSERT/UPDATE.
- FK sem nome e inline passam pelo caminho de registro/validação; lista de FKs do CREATE cresce sob demanda em vez de limitar a 16.
- Trigger avalia a expressão completa, inclusive NEW.n+1 e condições IF; DROP TABLE remove triggers associados.
- Mapeamento inicial dos códigos de faixa, comprimento, conversão, JSON/CHECK e restrição do pai conforme MariaDB; PostgreSQL conserva SQLSTATE próprio.

Validação do pacote compat.4 no subspace: 68 casos comparados com MariaDB (30 MATCH, 23 SAME_ERROR_CODE, 7 METADATA, 6 SETUP_GAP, 2 DATA); suíte dedicada de nomes/integridade: 43 verificações aprovadas. Os novos casos de FK com string vazia, apóstrofo, autorreferência válida/inválida e UPDATE atômico passaram. Datas inválidas agora correspondem ao modo estrito/permissivo da referência e INSERT com DEFAULT funciona. Suíte SQL local após essas alterações: 784 aprovadas. PostgreSQL local anterior: 264 aprovadas. A regressão de IF foi corrigida e a repetição da suíte de triggers passou nas 29 verificações.

O metadado de FKs usa exclusão mútua entre escritores e arquivo temporário exclusivo, com checagem de escrita, flush, fsync e rename. Isso não constitui uma transação durável de todo o DDL: catálogo, índices e arquivo de FKs ainda precisam de coordenação e recuperação conjunta. Autorreferência foi corrigida na validação da linha filha; ações sobre o pai e FKs compostas ainda precisam ser completadas.

Pacote compat.7: 102 casos focados (61 MATCH, 26 SAME_ERROR_CODE, 7 METADATA, 6 SETUP_GAP, 2 DATA). Todos os casos atuais de agregação e sessão corresponderam à referência, incluindo GROUP_CONCAT de 80.001 caracteres, separador de 200 caracteres, ordenação por expressão/múltiplas chaves/posição, LIMIT/OFFSET e corte UTF-8 com aviso. As diferenças restantes desse recorte estão em tipos, views, generated columns e stored function. Isso não cobre ainda todas as formas de GROUP_CONCAT, por exemplo múltiplos argumentos.

sql_select_limit passa a afetar o executor e pode ser restaurado com DEFAULT. NO_BACKSLASH_ESCAPES afeta lexer, gravação e expansão dos prepared statements; o bit de status correspondente informa o modo aos drivers. Corrigidos também códigos de variável desconhecida, sql_mode inválido e agrupamento inválido. Validação local: 786 verificações SQL, 264 PostgreSQL, 17 prepared statements binários. No subspace: 43 verificações de nomes/integridade e as 17 binárias aprovadas.

REPEAT deixa de ter o teto arbitrário de 16 MiB e usa o orçamento de memória; extremos inteiros são checados sem passar por double. As tuplas seguintes de INSERT também preservam o texto completo de expressões e aceitam DEFAULT.

Pacote compat.9: tabelas virtuais de information_schema fornecidas pelo servidor ao executor SQL para TABLES/COLUMNS. Filtros, projeção, JOIN, agrupamento e ordenação passam pelo mesmo avaliador das tabelas comuns. O provedor filtra privilégios, mas ainda enumera somente o banco selecionado; os demais catálogos e a enumeração entre bancos permanecem pendentes. PostgreSQL conserva seu adaptador anterior.

A comparação completa desse pacote contém 320 casos: 239 MATCH, 54 SAME_ERROR_CODE, 3 METADATA, 6 WARNINGS, 1 CLIENT_ERROR, 9 SETUP_GAP, 3 REJECTS_VALID, 2 ACCEPTS_REFERENCE_REJECTED e 3 DATA. A evidência completa está em [compat9-resultados.json](implementacao-mariadb-2026-09-10/compat9-resultados.json). O erro de cliente surgiu no novo caso de subconsulta com o extremo negativo de BIGINT; a correção está em andamento, portanto esse pacote não está homologado. Validação local: 786 verificações SQL e 269 PostgreSQL aprovadas; no subspace, 43 verificações de nomes/integridade e 17 de prepared statements aprovadas.

JSON novo preserva texto, espaços e chaves repetidas; JSONB mantém o caminho de canonicalização. JSON vazio agora é recusado. As declarações são distinguidas no byte de metadado de tipo existente, sem alterar o layout físico. PostgreSQL JSON recebe OID 114; MariaDB JSON recebe tipo de protocolo TEXT. SHOW CREATE inclui JSON_VALID para preservar validação em dump/restauração. Documentos já canonicalizados não podem recuperar o texto original. Campos antigos mantêm seu marcador legado; sua migração deve ser explícita, com backup e verificação, e ainda precisa de homologação.

Dois cuidados com a matriz: as consultas de CHECK agora filtram também constraint_schema para não contar objetos de outros bancos preexistentes na referência; isso não prova cobertura de catálogos entre bancos. O caso catalog_join tem valores e metadados iguais, mas a referência emite uma nota incidental sobre sys.format_bytes; essa diferença permanece visível como WARNINGS.

Referências: [GROUP_CONCAT](https://mariadb.com/docs/server/reference/sql-functions/aggregate-functions/group_concat), [variáveis de sistema](https://mariadb.com/docs/server/server-management/variables-and-modes/server-system-variables), [SQL_MODE](https://mariadb.com/docs/server/server-management/variables-and-modes/sql_mode), [foreign keys](https://mariadb.com/docs/server/ha-and-performance/optimization-and-tuning/optimization-and-indexes/foreign-keys), [constraints PostgreSQL](https://www.postgresql.org/docs/current/ddl-constraints.html).

Referências da rodada de tipos/texto: [JSON MariaDB](https://mariadb.com/docs/server/reference/data-types/string-data-types/json), [JSON PostgreSQL](https://www.postgresql.org/docs/current/datatype-json.html), [LPAD MariaDB](https://mariadb.com/docs/server/reference/sql-functions/string-functions/lpad), [SUBSTRING MariaDB](https://mariadb.com/docs/server/reference/sql-functions/string-functions/substring), [funções de texto PostgreSQL](https://www.postgresql.org/docs/current/functions-string.html).

O pacote compat.10 corrigiu o extremo negativo BIGINT, conversões inteiras de texto e avisos/notes, além de rejeitar nomes de coluna terminados em espaço. Resultado diferencial: 327 casos, 250 MATCH e 55 SAME_ERROR_CODE; não houve CLIENT_ERROR. O teste adicional de dump JSON falhou porque JSON_VALID ainda não era reconhecida no CHECK restaurado. A função e a repetição desse teste estão na rodada seguinte, junto à remoção dos buffers fixos de 256 bytes em funções de texto. Não promover compat.10 para produção.

## Rodadas compat.11 a compat.15

- JSON_VALID reconhecida em CHECK; dump/restauração de JSON validado, incluindo documento de 40 KB, texto original e chaves repetidas.
- Funções de texto deixam de cortar resultados em 255 bytes: SUBSTRING, LEFT/RIGHT, REPLACE, CONCAT_WS, REVERSE, LPAD/RPAD e conversão de caixa usam armazenamento dimensionado. Isso ainda não implementa collations ou conversão Unicode completa.
- Stored functions respeitam o tipo de retorno declarado, preservam argumentos distintos e textos maiores e encaminham builtins ao executor. Os limites internos de rotinas e a avaliação de seus corpos ainda precisam de revisão.
- Catálogo de triggers cresce sob orçamento de memória; CREATE/DROP usam exclusão entre escritores e substituição por arquivo temporário. Leitura recusa registros incompletos. SHOW TRIGGERS e information_schema.TRIGGERS enumeram todas as definições do banco atual. O teste cria 300 triggers, reinicia, remove/substitui definições e verifica falha sem mutação diante de catálogo corrompido: 13 verificações aprovadas.
- Literais SQL preservam o texto completo. IN/NOT IN com listas de strings usa vetor dinâmico, evitando expandir cada elemento em nós da árvore. Testes com 2.000 strings e NULL correspondem à referência. Listas mistas e outras expressões continuam sujeitas ao limite da árvore.

Compat.15 instalado e testado isoladamente no subspace: **349 casos diferenciais**, sendo 272 MATCH, 56 SAME_ERROR_CODE, 4 METADATA, 2 WARNINGS, 9 SETUP_GAP, 3 REJECTS_VALID, 2 DATA e 1 ACCEPTS_REFERENCE_REJECTED. [Resultados completos](implementacao-mariadb-2026-09-10/compat15-resultados.json). Suítes locais: 788 SQL e 276 PostgreSQL, sem falhas. No subspace: 43 verificações de nomes/integridade, 11 de JSON, 13 de catálogo de triggers e 17 de prepared statements aprovadas. A rodada compat.13 também passou dumpcheck e as 29 verificações de triggers.

GLPI 11.0.8: instalação nova concluída com exit 0 em cópia privada do aplicativo e banco separado, com o pacote compat.13. Foram criadas 442 tabelas, 32 com nomes acima de 31 bytes; a entidade raiz conserva ID 0. Com compat.15, o verificador de esquema consegue percorrer todas as tabelas, mas termina com diferenças (exit 2). [Saída integral](implementacao-mariadb-2026-09-10/glpi-compat15-schema.log). Instalação bem-sucedida não equivale a homologação.

Diferenças observadas incluem defaults implícitos indevidamente publicados como declarados, TIME exposto como inteiro e representação de JSON. A correção da declaração de DEFAULT está em desenvolvimento na rodada seguinte. Catálogos antigos não registram essa distinção e exigem o DDL original para reconstruí-la com certeza. SHOW CREATE ainda anuncia InnoDB/unicode_ci apesar de o motor ser SchipDB; essa inconsistência também está pendente, junto à implementação efetiva de collations.

Referências para DEFAULT: [CREATE TABLE MariaDB](https://mariadb.com/docs/server/reference/sql-statements/data-definition/create/create-table), [INSERT e defaults MariaDB](https://mariadb.com/docs/server/reference/sql-statements/data-manipulation/inserting-loading-data/insert-default-duplicate-values), [defaults PostgreSQL](https://www.postgresql.org/docs/current/ddl-default.html).

## Rodadas compat.16 a compat.18: defaults e GLPI

O mapa persistido em `.def` agora distingue DEFAULT declarado de valor implícito do tipo, usando bits antes livres, sem mudar o tamanho dos registros. CREATE, ADD, MODIFY/CHANGE, SET/DROP DEFAULT registram essa informação; mudanças de ON UPDATE a preservam. SHOW CREATE e os metadados PostgreSQL deixam de inventar DEFAULT 0 ou DEFAULT ''. A representação de NULL no COLUMN_DEFAULT de information_schema segue o MariaDB.

INSERT em coluna obrigatória sem default declarado produz 1364 no modo estrito e aviso 1364 com valor implícito no permissivo. BEFORE INSERT pode fornecer o valor; atribuição de NULL a NOT NULL por trigger produz 1048. No protocolo PostgreSQL, a ausência de valor obrigatório produz 23502. Os testes cobrem campo omitido, DEFAULT explícito no INSERT, trigger que preenche o campo, trigger cuja expressão resulta em NULL, efeito sobre os dados e persistência/dump/restauração dos metadados.

**Compat.18:** 358 casos comparados com MariaDB 11.8.6: 278 MATCH, 59 SAME_ERROR_CODE, 4 METADATA, 2 WARNINGS, 9 SETUP_GAP, 3 REJECTS_VALID, 2 DATA e 1 ACCEPTS_REFERENCE_REJECTED. [Evidência completa](implementacao-mariadb-2026-09-10/compat18-resultados.json). No pacote instalado: 43 verificações de nomes/integridade, 17 de JSON/defaults, 13 de catálogo de triggers e 17 de prepared statements aprovadas. Localmente, o código passou 788 verificações SQL, 282 PostgreSQL, 29 triggers e dumpcheck com exportação por mysqldump e restauração em banco limpo. A última diferença entre compat.17 e compat.18 é o mapeamento do erro de NULL por trigger, confirmado na matriz do pacote instalado.

Uma instalação nova de GLPI 11.0.8 com compat.17 concluiu com exit 0, incluindo a validação de campos obrigatórios. O verificador de esquema termina com exit 2 e aponta **36 tabelas com diferenças**: [log completo](implementacao-mariadb-2026-09-10/glpi-compat17-schema.log). Entre elas estão TIME convertido em inteiro, FLOAT apresentado como DOUBLE, CHAR apresentado como VARCHAR e a representação de JSON. O servidor anuncia versão de compatibilidade MySQL 8.0.35; isso também influencia como o GLPI normaliza o esquema MariaDB/JSON. Alterar apenas essa identificação não comprovaria compatibilidade.

Os novos bits de DEFAULT só tornam exatos os catálogos criados/alterados por esta versão. Bancos legados continuam com a interpretação histórica quando a declaração é desconhecida; a correção não inventa retrospectivamente o DDL original. Sua migração explícita ainda é necessária. Defaults longos, expressões/datas dinâmicas e escapes no dump precisam de cobertura adicional.

## Trabalho restante

Etapa preparatória posterior, **compat.22**: API nativa de conversão de TIME em microssegundos com sinal, ainda sem ligação ao tipo SQL existente. Passou 7.063 verificações e 162 comparações diretas com MariaDB; a representação básica PostgreSQL foi testada localmente. [Escopo, evidências e integração pendente](time-compatibilidade.md). Esta etapa não reduz ainda as diferenças do esquema do GLPI.

**Integração TIME, compat.23/compat.24:** novas colunas temporais com precisão persistida, duração MariaDB e horário PostgreSQL distintos, armazenamento em microssegundos, atribuições/comparações/agregados, metadados e protocolos binários. A primeira validação instalada passou a 279 MATCH, 59 SAME_ERROR_CODE, 4 METADATA, 2 WARNINGS, 8 SETUP_GAP, 3 REJECTS_VALID, 2 DATA e 1 ACCEPTS_REFERENCE_REJECTED (358 casos). GLPI reinstalado em banco descartável: 442 tabelas, 32 nomes acima de 31 bytes, entidade raiz 0; verificador ainda retorna 2, com 34 tabelas divergentes, ante 36. Não apareceram diferenças de TIME nessa conferência. Compat.24 inclui as correções finais de coerção numérica e atribuições inválidas por trigger. [Escopo e limitações](time-compatibilidade.md).

**FLOAT e CHAR, 0.3.91 (2026-09-10):** as duas causas eram metadado, não
armazenamento. `Tsql_schema_type` já criava `Type_char` fixo separado de
`Type_varchar` desde a rodada do Zabbix, mas os geradores de SHOW CREATE
TABLE/information_schema (`My_sqltype` em mymeta.c, `Pg_sqltype` em
pgmeta.c) ainda achatavam `Type_char` em "varchar" — sobra de antes da
separação, nunca atualizada. FLOAT nunca teve marcador: `double`, `float` e
`real` sempre foram o mesmo `Type_double` de 8 bytes, e por isso sempre
voltavam como "double". Corrigido com um bit novo em `s_field.index`
(`Fl`, `include/dbschip.h`) que só marca "declarado FLOAT" sem tocar o
armazenamento nem o layout do catálogo — bit 0 em todo banco existente,
que preserva o comportamento anterior. `REAL` decide pelo dialeto: DOUBLE
no MySQL/MariaDB (padrão sem `REAL_AS_FLOAT`), FLOAT no PostgreSQL (que não
tem esse modo). De caminho, achado e corrigido um terceiro defeito só do
protocolo PostgreSQL: `My_is_columns` (o `information_schema.columns` do
lado PG) lia `Types[].sqlname` — uma categoria genérica interna ("decimal"
para toda a família numérica) — em vez do tipo já formatado; o lado MySQL
nunca mostrou o defeito porque tem view própria na engine. GLPI 11.0.8
reinstalado do zero (banco descartável, binário 0.3.91 isolado, sem tocar
produção): verificador de esquema caiu de **34 para 15 tabelas
divergentes**. `make sqlcheck`, `pgcheck` e `dumpcheck` sem falhas.

Restam dois grupos, de natureza diferente do FLOAT/CHAR (não são
metadado esquecido):
- **13 tabelas — JSON**: SHOW CREATE TABLE mostra
  `text ... CHECK (JSON_VALID(...))` onde o esquema do GLPI espera `json`
  puro. Documentado como escolha deliberada em `atualizacao-0.3.89.md`
  (preserva validação em dump/restauração via mysqldump) — mudar exige
  decidir se vale abrir mão dessa garantia, não é bug de metadado
  esquecido como FLOAT/CHAR eram.
- **2 tabelas — FULLTEXT KEY**: `glpi_knowbaseitems` e
  `glpi_knowbaseitemtranslations` declaram índice FULLTEXT; a SchipDB não
  tem esse tipo de índice. Gap de funcionalidade, não de metadado.

1. Completar testes de UPDATE/upsert/DELETE/defaults e eliminar falhas restantes do lote de tipos.
2. Completar integridade e migração das dependências de esquema.
3. Collations reais em comparação, ordenação e UNIQUE, com reconstrução de índices.
4. Catálogos SQL sem heurísticas de aplicativo; GROUP_CONCAT e variáveis de sessão no executor.
5. Identificadores Unicode/aliases, índices maiores, coleções dinâmicas, DECIMAL ampliado, temporais, defaults, views e generated columns, com formato versionado e conversão quando necessária.
6. Homologação de aplicativos, dump/restauração, concorrência e projeto/testes de recuperação após crash antes de promoção.

Limites ainda presentes incluem IDs físicos de tabela de 16 bits e reserva de catálogo de 16.384 posições, 192 campos em partes do parser, 16 joins, árvore de expressão de 1.024 nós, limites de índices e buffers/catálogos de rotinas. A remoção dos vetores de 256 triggers e da expansão de listas IN não remove esses demais limites. Identificadores físicos aceitam os 64 bytes solicitados; MariaDB documenta 64 caracteres e PostgreSQL usa 63 bytes por padrão, portanto os contratos Unicode não são idênticos.

Os pacotes `schipmyserver-compat-regression` são instalados separadamente em `/usr/lib/schipmyserver/compat-regression`, sem substituir o serviço de produção. A matriz original e as evidências da auditoria permanecem em `auditoria-mariadb-2026-09-10/`.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

