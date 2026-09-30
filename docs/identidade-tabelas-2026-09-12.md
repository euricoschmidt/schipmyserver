> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Identidade persistente de tabelas — candidato 0.4.27

## Comportamento e APIs

`Tdb_table_id(tabela, id[16], criar)` fornece uma identidade opaca de 128 bits
para a existência lógica da tabela. A criação usa `RAND_bytes`, valida o
resultado e o persiste no catálogo `.meta`. Leituras posteriores devolvem os
mesmos bytes. O identificador não depende do nome, caminho ou slot do catálogo.
Não se trata de um número sequencial nem de uma representação UUID textual.

`Tdb_column_identity(tabela, nome, table_id[16], &column_id, criar)` fornece o
par identidade de tabela / ID de coluna de 64 bits. Isso distingue colunas que
tenham o mesmo ID local em tabelas diferentes. A API anterior `Tdb_column_id`
continua disponível e mantém seu comportamento da 0.4.26.

Ambas retornam 1 quando encontram a identidade completa, 0 quando ausente e
ERRO em falhas. As saídas são zeradas em ausência ou erro. Consultar sem
criação não modifica bases antigas. Se uma base da 0.4.26 tiver apenas os IDs
de coluna, a consulta do par retorna ausência; a ativação completa acrescenta
a identidade da tabela sem renumerar colunas. Coluna inexistente não ativa
nenhuma identidade. Ativar somente a tabela não cria IDs de coluna.

As ativações usam a transação existente ou abrem uma própria. Quando a API
abre a transação, uma falha desfaz suas gravações. Dentro de uma transação do
chamador, ele continua responsável por rollback/commit, conforme as demais
APIs nativas. Há cobertura de rollback e savepoints. O teste de capacidade
provoca falha na segunda gravação da ativação conjunta e verifica a reposição
byte a byte do catálogo original.

## Ciclo de vida

ALTER de colunas, reconstruções por índices, TRUNCATE e reabertura preservam
a identidade da tabela. DROP remove o arquivo `.meta`; recriar a tabela,
mesmo reutilizando seu nome e slot interno, gera uma nova identidade na
próxima ativação. Os IDs aleatórios têm probabilidade de colisão desprezível,
mas não há uma autoridade global verificando todas as instalações.

Backup binário v6 e schema JSON 2.1 preservam os identificadores completos.
Essa é uma identidade lógica: restaurar o mesmo backup em dois destinos
produz cópias com a mesma identidade, não dois identificadores de instância
física. Referências entre cópias independentes ainda precisam do contexto da
base de destino; não usar esse par como endereço global entre todos os clones.
Importação de dados em base existente mantém as identidades do destino.

## Persistência e compatibilidade

A chave reservada é `(classe=0x53435442, objeto=0, propriedade=1)`, com entrada
obrigatória (`flags=1`) e versão de valor 1. O payload consiste nos 16 bytes
opacos; valor todo zero, tamanho diferente e versão desconhecida são
recusados. O envelope `.meta` mantém seu checksum e enquadramento existentes.
Aplicações devem usar as APIs de identidade e não editar essa chave pelas
APIs genéricas de metadados.

A ativação exige o bit obrigatório 2 em `sets/table.format`, além do bit 0
de metadados: máscara 5 para identidade de tabela, 7 quando também houver
registro de colunas. Esses bits não são removidos por rollback. A 0.4.26
recusa o descritor e também a entrada obrigatória em backup/JSON, evitando
que um restore por ferramenta antiga transforme a identidade em anotação
sem gerenciamento. As versões anteriores à 0.4.22 não inspecionam o descritor
e não devem ser usadas nessas bases.

Não houve mudança das structs persistidas ou das structs públicas da ABI.
Atualizar o pacote não ativa identidades automaticamente nem converte bases.

## Verificação

Resultados locais sem falhas: tableidcheck 74, columnidcheck 100,
objectmetacheck 61, metajsoncheck 65, backupwidthcheck 76 e indexmodelcheck
191. Preflight de formato e diff --check aprovados. As suítes de protocolo
não foram repetidas: não houve alteração de protocolo ou parser SQL.

Pacote: `build/schipmyserver_0.4.27_amd64.deb`.
SHA-256: `232f965270f693b08887c1438e6f8e4df0b82433a40399b0a66710110f40fe16`.

Aceitação do pacote concluída em contêiner descartável no subspace, com o
mesmo SHA-256: atualização 0.4.26 → 0.4.27, restauração de backup anterior,
cinco suítes nativas contra as bibliotecas instaladas e leitura dos valores
por SQL. Os comandos administrativos restauraram os novos backups binários
e JSON. O leitor real da 0.4.26 recusou abertura, restore binário e schema
JSON com identidades de tabela, sem criar os destinos rejeitados; o instalador
antigo também recusou downgrade. Log:
`/var/tmp/schip-tableids-WC8EsU/result.log`.

Contêiner removido ao terminar. Produção do subspace confirmada ativa na
0.4.21; nenhuma base de produção foi montada ou convertida e observium não
foi alterado nesta etapa.

## Pendências

Ainda faltam identidade persistente de índices, descritores de tipos,
collations e namespaces, transporte dos metadados por dumps SQL e recuperação
durável de DDL. Esta etapa não implementa RENAME TABLE nem identidade global
de bases/clones. Não altera a limitação de atomicidade de DDL entre múltiplos
arquivos documentada na 0.4.26.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

