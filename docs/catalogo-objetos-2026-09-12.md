> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Catálogo extensível por objeto — implementação inicial

## O que foi implementado

Cada tabela pode ter um arquivo auxiliar `<tabela>.meta`. Ele armazena propriedades identificadas pela tripla `(classe, objeto de 64 bits, propriedade)`, com valores binários de comprimento variável. A representação é explícita em little-endian, sem gravar structs C. Acrescentar uma propriedade opcional não amplia `s_table`, `s_field` ou `s_index`.

A API do motor oferece `Tdb_meta_get`, `Tdb_meta_put`, importação, exportação e validação. `Tdb_meta_get_ex` também retorna a versão do valor, para o consumidor verificá-la antes de interpretar o conteúdo. A API mantém as entradas ordenadas, recusa duplicatas na importação, verifica tamanho/checksum e preserva propriedades opcionais desconhecidas byte a byte. A versão de cada valor permite evoluir sua interpretação sem mudar a estrutura externa.

Esta é a infraestrutura de persistência. Não ativa collations, múltiplos schemas, tipos decimais novos ou índices por expressão no SQL. Os IDs são opacos e independentes da posição física da coluna: a futura camada que vincular objetos SQL ao catálogo deverá atribuir e manter esses IDs. Não usar a posição do vetor de campos como identidade estável.

## Compatibilidade

* A simples atualização não cria `.meta` nem converte os registros das bases existentes.
* Na primeira gravação de metadados, o motor publica o bit obrigatório 0 (`object metadata`) em `sets/table.format`, antes de publicar o conteúdo novo. O instalador e o leitor da 0.4.24 reconhecem esse bit. As versões 0.4.22/0.4.23 o recusam, evitando que abram a base e produzam backup omitindo o catálogo.
* Essa capacidade é permanente: rollback ou remoção das propriedades não volta a autorizar escritores antigos. Uma reversão de versão exige o conjunto anterior de arquivos/binários ou uma migração explícita que demonstre ausência de metadados necessários.
* Binários anteriores à introdução do descritor na 0.4.22 não sabem verificá-lo. Não há como esse arquivo sozinho obrigá-los a recusar a base: não devem ser usados sobre uma base que já ativou metadados.
* Propriedades obrigatórias que alterem semântica ainda não são aceitas. Tais recursos precisarão de leitores e validações próprios antes de serem habilitados. Propriedades opcionais desconhecidas são preservadas, não interpretadas como recursos SQL implementados.
* O limite de memória atual é 1 MiB por catálogo de tabela, alinhado ao undo de arquivos existente. É um orçamento de execução; os comprimentos persistidos são de 32 bits. Ampliá-lo futuramente não exige mudar a estrutura do arquivo, mas exige ampliar/revisar o undo e os leitores.

## Formato `.meta` v1

Cabeçalho de 24 bytes: assinatura `SCHMETA1` (8), versão de estrutura (u32), quantidade de entradas (u32), comprimento total (u32) e checksum FNV-1a (u32). O checksum cobre o arquivo todo, considerando zero seus próprios quatro bytes; detecta corrupção acidental, não autentica o arquivo.

Cada entrada tem cabeçalho de 32 bytes, seguido do valor: classe (u32), flags (u32), objeto (u64), propriedade (u32), comprimento do valor (u32), versão do valor (u32) e reservado (u32). Flags e reservado devem ser zero nesta versão; versão do valor deve ser positiva. A ordenação é por classe, objeto e propriedade.

## Escrita, DDL e backup

As alterações usam arquivo temporário, fsync, rename e sincronização do diretório. Participam do undo em memória existente, incluindo rollback e savepoints. Isso não implementa recuperação após queda nem atomicidade global de DDL.

Rebuild de tabela preserva o catálogo; a cópia de segurança do rebuild o inclui. DROP TABLE remove o arquivo e a recriação não herda propriedades antigas. O gerenciamento semântico de objetos internos removidos/renomeados caberá à camada futura que atribuir seus IDs; ainda não há vínculo automático de propriedades a colunas SQL.

O backup binário passa a v6. Depois das FKs de cada tabela há um comprimento u32 little-endian e o catálogo completo. A restauração de uma base nova aplica os metadados após criar o schema. A restauração de dados sobre uma base existente mantém os metadados do destino, seguindo a regra existente de conservar seu schema. Os leitores continuam aceitando v3/v4/v5; ferramentas antigas recusam v6.

O leitor valida os metadados também na primeira passagem do backup, antes de criar a base de destino. Cópias físicas devem incluir `.meta` e `sets/table.format`. Na 0.4.24, exportadores SQL/JSON ainda não transportam esse catálogo. A etapa [0.4.25](metadados-json-2026-09-12.md) acrescenta o transporte JSON; a integração SQL continua pendente antes de expor propriedades com semântica SQL.

## Verificação

`make objectmetacheck` exercita IDs acima de 32 bits, bytes nulos, ordenação, substituição, remoção, rollback, savepoints, versões opcionais desconhecidas, rejeição de metadados obrigatórios desconhecidos, rebuild, backup/restore, reabertura, DROP/recriação e recusa de arquivo corrompido.

O teste de pacote instala primeiro 0.4.23 em contêiner descartável, gera um backup v5, instala 0.4.24 e restaura esse backup. Também testa a biblioteca empacotada e a recusa do downgrade para 0.4.23 após ativar o catálogo.

Esse teste revelou e corrigiu uma falha do preinst introduzida na etapa do descritor: a comparação usava 143/154 (registros físicos) onde o descritor grava 159/170 (`sizeof` das structs com slots virtuais de listas). A 0.4.24 aceita os descritores reais das versões anteriores. O teste também verifica diretamente que o leitor da 0.4.23 recusa a capacidade nova, com checksum válido.

Resultados locais: objectmetacheck 61, backupwidthcheck 76, indexmodelcheck 191, sqlcheck 788, pgcheck 319 e transcheck 43, sem falhas. Preflight de formato aprovado. Pacote candidato `build/schipmyserver_0.4.24_amd64.deb`, SHA-256 `66122f69bd45baa57b24e45f21e89e350968662dabfbca5bd94fa734791c597a`.

Aceitação do pacote concluída no subspace em contêiner descartável: atualização 0.4.23 → 0.4.24, restauração v5, backupwidth 76 e objectmeta 61 sem falhas, além da recusa esperada de downgrade após ativar metadados. Log: `/var/tmp/schip-meta-Lxpopa/result.log`. O contêiner foi removido; dados de produção não foram montados nem convertidos. Serviço de produção confirmado ativo na 0.4.21.

Próximas etapas: vincular objetos SQL a IDs persistentes e implementar descritores concretos de tipos/collation/namespace; evoluir os demais exportadores; implementar recuperação transacional durável. Não considerar a estabilização completa nesta entrega.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

