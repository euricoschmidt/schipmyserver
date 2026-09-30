> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Identidade de índices nomeados — candidato 0.4.28

## Escopo

Esta etapa cobre os índices nomeados que vivem em `s_index`: CREATE INDEX,
índices UNIQUE e PRIMARY KEY quando representados nesse catálogo. Algumas
chaves nativas continuam nos atributos dos campos e não têm entrada em
`s_index`; elas ainda não recebem identidade por esta API. O nome `PRIMARY`
não é transformado em uma identidade de chave nativa por inferência.

`Tdb_index_id(tabela, nome, &id, criar)` retorna uma identidade de 64 bits,
local à tabela. `Tdb_index_identity` também devolve a identidade opaca de
128 bits da tabela. Retorno 1 significa identidade encontrada, 0 ausente,
ERRO falha; as saídas são zeradas em ausência ou erro. Os nomes usados são
os nomes efetivos do catálogo, não aliases apresentados por um protocolo.

Consultas sem criação não gravam arquivos. A primeira ativação atribui IDs
a todos os índices nomeados atuais. A API conjunta usa a transação existente
ou abre sua própria transação, conforme as APIs de colunas e tabelas. O tipo
do objeto deve acompanhar referências que misturem índices e colunas: ambos
possuem sequências locais independentes.

## Ciclo de vida

- RENAME INDEX preserva a identidade.
- Reconstruções por renomeação, reposicionamento ou alteração de colunas
  preservam as identidades dos índices sobreviventes.
- CREATE INDEX posterior recebe um ID maior que os já atribuídos.
- DROP INDEX e DROP COLUMN retiram os vínculos dos índices removidos.
- Recriar um nome removido recebe outro ID e não herda suas anotações.
- A sequência é conservada mesmo quando não sobra nenhum índice nomeado.
- PRIMARY KEY adicionada ao catálogo participa dessas mesmas regras.

O recid de `s_index` serve somente para relacionar o modelo anterior ao novo
durante uma alteração. Não é gravado como identidade e pode ser reutilizado
pelo catálogo sem causar reutilização do ID. Modelos declarativos sem recid
preservam os índices de mesmo nome; uma renomeação deve usar a operação
explícita de renomeação.

O alocador suporta `UINT64_MAX` e recusa a criação seguinte sem voltar a zero.
Propriedades opacas de índices removidos podem permanecer no catálogo, mas
não são associadas a um índice novo. DROP TABLE remove o catálogo inteiro.

Backup binário v6 e schema JSON 2.1 conservam as identidades e a sequência.
Ao restaurar o mesmo backup em vários destinos, as identidades lógicas são
iguais; referências entre clones continuam exigindo o contexto da base.

## Persistência

O registro reservado é `(classe=0x53434958, objeto=0, propriedade=1)`, com
`flags=1` (obrigatório) e versão de valor 1. O payload `SCHIDX01` reutiliza o
mesmo codec explícito de nomes/IDs das colunas, com assinatura própria:
24 bytes de cabeçalho (assinatura, último ID u64, quantidade u32, reservado
zero u32), seguidos de entradas ordenadas por ID (ID u64, tamanho do nome
u32, reservado zero u32, bytes do nome). Inteiros são little-endian.

O leitor valida tamanho, ordenação, duplicatas, sequência e nomes. Na abertura
da tabela também exige correspondência com os índices atuais do catálogo.
As aplicações não devem modificar essa chave pelas APIs genéricas de anotações.

O bit obrigatório 3 de `sets/table.format` indica essa capacidade. A máscara
é 9 quando só houver metadados/índices, 13 quando também houver identidade de
tabela, e 15 incluindo colunas. O leitor e instalador da 0.4.27 recusam o
bit novo; seus leitores de backup/JSON recusam a entrada obrigatória. Binários
anteriores à 0.4.22 não verificam o descritor e não devem ser usados.

Não houve mudança das structs persistidas, das structs públicas da ABI ou
dos formatos externos de backup/JSON. A atualização não ativa IDs nem
converte bases existentes automaticamente.

## Correções necessárias

O rebuild agora elimina registros de índices omitidos do novo modelo antes
de recarregar o schema. A exclusão anteriormente feita apenas no chamador de
DROP INDEX não cobria corretamente DROP COLUMN; uma linha antiga podia
referenciar um campo removido ou deslocado. O catálogo também é conciliado
com modelos declarativos que ainda não possuem recid.

Na criação a partir de um schema, incluindo restore, `Tdb_new` passa a guardar
em memória o recid e tableid dos índices gravados e propaga falhas de gravação.
Antes esses descritores podiam conservar recid zero, comprometendo alterações
de índice na mesma sessão. A suíte renomeia índices imediatamente após restore
binário e JSON e confere que a identidade permanece.

## Verificação e pendências

Resultados locais sem falhas: indexidcheck 91, tableidcheck 74, columnidcheck
100, objectmetacheck 61, metajsoncheck 65, backupwidthcheck 76, indexmodelcheck
191, sqlcheck 788, pgcheck 319 e transcheck 43 (1.808 verificações).
Preflight de formato e diff --check aprovados.

Pacote: `build/schipmyserver_0.4.28_amd64.deb`.
SHA-256: `b555f75d1a94d7fbc4c0aac291f10345e0639535f79cfaf1829808981d81b427`.

Aceitação do pacote concluída em contêiner descartável no subspace, com esse
mesmo SHA-256: atualização 0.4.27 → 0.4.28, restauração de backup anterior,
seis suítes nativas contra as bibliotecas instaladas e leitura dos valores
por SQL. Os comandos administrativos restauraram os backups novos. O leitor
real da 0.4.27 recusou abertura, restore binário e schema JSON com identidades
de índice, sem criar os destinos rejeitados; o instalador recusou downgrade.
Log: `/var/tmp/schip-indexids-nUdMVO/result.log`.

Contêiner removido. Subspace confirmado ativo em produção na 0.4.21;
nenhuma base de produção foi montada ou convertida. Observium não foi alterado.

Continuam pendentes as identidades das chaves nativas, descritores de tipos,
collations/namespaces, transporte por dumps SQL e recuperação durável de DDL.
Publicação de schema e metadados envolve múltiplos arquivos: esta etapa não
implementa WAL nem atomicidade de DDL após queda. A validação recusa registros
divergentes; não substitui recuperação por backup em falhas entre publicações.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

