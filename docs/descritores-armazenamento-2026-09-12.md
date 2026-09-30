> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Descritores de armazenamento — candidata 0.4.30

A API `Tdb_column_storage_get(f, nome, &descritor, create)` permite ativar e
consultar uma descrição versionada do armazenamento das colunas. A identidade
persistente da coluna vincula o descritor ao campo, independentemente do nome
ou da posição física. Abrir uma base antiga não ativa esse catálogo.

Esta etapa identifica o formato existente. Não implementa novos tipos SQL,
ENUM/SET, BIT de largura variável, decimais acima do limite atual, collations
ou namespaces. Também não torna os registros legados portáveis entre
arquiteturas. O codec 1, versão 1, conserva a representação nativa existente.

## Contrato da API

O retorno é 1 quando encontrado/criado, 0 quando ausente (inclusive coluna
inexistente), ERRO em falha. A saída é zerada em ausência/erro. O novo tipo C
`Tdb_column_storage` contém ID de coluna, codec, versão, código de tipo,
largura, escala assinada, quantidade de elementos e prefixo inline.
Não deve ser serializado diretamente. Nenhuma struct pública existente ou
registro físico de tabela/campo foi alterado.

`create=True` ativa os IDs de todas as colunas e seus descritores na tabela.
O escopo atual exclui campos de relacionamento Pt/Lt, cuja representação
depende de outras tabelas. Tipos existentes são aceitos até Type_timestamp
(código 32). Códigos desconhecidos, codecs e versões desconhecidos são
recusados. Largura é a unidade do tipo legado, não necessariamente bytes ou
comprimento SQL: por exemplo, CHAR inclui o byte terminador no catálogo.
Escala também preserva marcadores de subtipo SQL que já ocupam `f.dec`.

Quando a API inicia uma transação, uma falha na segunda gravação desfaz
também a criação dos IDs de colunas. Dentro de uma transação do chamador,
ele continua responsável pelo rollback, como nas demais APIs de metadados.
Os bits de capacidade do descritor global são monotônicos mesmo após rollback.

## DDL, abertura e backups

Renomear e reposicionar preservam o ID. Conversões suportadas atualizam o
descritor; DROP remove a entrada e recriar a coluna gera outro ID. O modelo
novo é preparado a partir da tabela temporária normalizada antes de trocar
os arquivos. A abertura confere a correspondência dos descritores com os
campos do catálogo antes de abrir seus dados.

O registro reservado não deve ser alterado pela API genérica `Tdb_meta_put`.
Essa API valida a estrutura binária; correspondência semântica com o catálogo
é verificada pela API de descritores e durante a abertura.

Backup binário v6 e JSON 2.1 preservam os descritores sem mudança de versão.
Exportação SQL ainda não preserva esses metadados. A ampliação de VARCHAR por
MODIFY continua recusada pela conversão atual do motor; o teste confirma que
a recusa não modifica o descritor. Isso é uma limitação anterior, não um novo
formato de VARCHAR.

## Formato binário

Registro obrigatório em `.meta`: classe `0x53435459`, objeto 0, propriedade 1,
versão de valor 1, flag obrigatória 1. Exige o registro de IDs das colunas.
O bit 5 de `table.format` sinaliza a capacidade, mais bits 0 e 1 necessários
(máscara 35). Com todas as identidades anteriores a máscara é 63.

Payload `SCHTYP01`: cabeçalho de 16 bytes (magic 8, quantidade u32 LE,
reservado u32 zero). Entradas de 48 bytes ordenadas por ID de coluna:

| Offset na entrada | Conteúdo |
| --- | --- |
| 0 | ID da coluna, u64 LE, não zero |
| 8 | Tamanho da entrada, u32 LE, 48 |
| 12 | Codec, u32 LE, 1 (legado nativo) |
| 16 | Versão do codec, u32 LE, 1 |
| 20 | Type legado, u32 LE, 1–32 |
| 24 | Largura, u32 LE, até INT32_MAX |
| 28 | Escala/marcador, i32 LE, −128 a 127 nesta versão |
| 32 | Quantidade de elementos, u32 LE, 1–INT32_MAX |
| 36 | Prefixo inline, u32 LE; zero para tipos fixos |
| 40 e 44 | Reservados u32 zero |

O prefixo deve corresponder a `Tvarlen_inline(largura)` para VARCHAR/VARBIN/
VARJSON. A convenção antiga de `mat=0` é normalizada para um elemento no
descritor. IDs duplicados, desordem, truncamento e bytes excedentes são
recusados. O checksum continua no envelope SCHMETA1. Extensões futuras terão
de definir codecs/versões novos, com recusa explícita pelos leitores antigos.

## Limites de durabilidade

Não há WAL nem atomicidade de DDL de múltiplos arquivos diante de queda de
energia/processo. Esta descrição versionada e a publicação atômica de um
arquivo de metadados não substituem essas garantias. Bases sem ativação
permanecem sob o contrato legado; versões anteriores à 0.4.22 não conhecem
o descritor global e não devem abrir bases com recursos posteriores.

## Validação local

`make storagecheck`: 182 verificações sem falhas. Cobre ativação sob demanda,
tipo inteiro, VARCHAR, decimal, timestamp e LONGBLOB; renomeação, reordenação,
conversão INT/BIGINT e DECIMAL(30,9)/(38,9); remoção/recriação; coexistência
com identidades de índices; savepoint; falta de espaço na segunda gravação
com restauração integral do catálogo anterior; descritores malformados,
versões desconhecidas, truncamento, divergência do catálogo e backup/JSON.

Regressões: nativeid 71, indexid 91, tableid 74, columnid 100, objectmeta 61,
metajson 65, backupwidth 76, indexmodel 191, SQL 788, PostgreSQL 319,
transações 43. Total: 2.061 verificações sem falhas. Preflight de formato e
`git diff --check` também passaram.

Pacote instalado e aprovado em contêiner Ubuntu 24.04 no subspace, sem
montagem de dados de produção: upgrade 0.4.29 → 0.4.30, backup anterior,
oito suítes com bibliotecas instaladas, consulta dos dados e restauração
binária/JSON. A 0.4.29 recusou abertura, importações e downgrade após
ativação. Harness: `test/storage_package.sh`. Log remoto:
`/var/tmp/schip-storage-DTUD9w/result.log`.

Pacote: `build/schipmyserver_0.4.30_amd64.deb`. SHA-256:
`c114a448fcc63a29b27a839fce29cea161606179605133cd44a00b30a255f26a`.
Subspace confirmado ativo na 0.4.21. Nenhuma base de produção foi convertida;
observium não foi alterado.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

