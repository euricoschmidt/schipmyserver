> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Identidade persistente de colunas — candidato 0.4.26

## Comportamento

`Tdb_column_id(tabela, nome, &id, criar)` associa colunas nomeadas a IDs de
64 bits, independentes da posição no registro e do recid do catálogo de
campos. Retorna 1 quando encontra a identidade, 0 quando ausente e ERRO
quando a operação ou validação falha. O parâmetro de saída fica zero na
ausência ou erro.

Consultar sem criar não grava arquivos. A primeira solicitação com criação
atribui IDs a todas as colunas nomeadas atuais, exceto o recid interno.
A ativação usa a posse transacional do banco e participa do undo existente.
Uma coluna inexistente não ativa o registro. Não há migração em massa nem
atribuição automática durante a abertura de bases antigas.

Após a ativação, os caminhos de reconstrução de schema mantêm o vínculo:

- RENAME COLUMN, CHANGE, MODIFY e FIRST/AFTER preservam a identidade;
- ADD COLUMN recebe um ID maior que os já atribuídos;
- DROP COLUMN retira o vínculo, sem diminuir a sequência;
- recriar um nome removido ou reutilizar um nome antigo de coluna renomeada
  recebe identidade nova, sem herdar suas propriedades;
- reconstruções por índices preservam as identidades sobreviventes;
- DROP TABLE remove o catálogo; uma tabela recriada inicia outra existência.

Os IDs são locais à existência daquela tabela. Ainda não existe identidade
global persistente da tabela para formar uma referência entre bancos.
Propriedades opacas de IDs de colunas removidas podem permanecer no catálogo,
mas esses IDs não voltam a ser associados a colunas. A recuperação desse
espaço e a identidade de índices continuam pendentes.

A API faz parte da engine; não foram acrescentadas colunas novas aos
catálogos SQL expostos pelo protocolo, nem ativados tipos/collations/schemas.
Consumidores futuros devem pedir a identidade pela API, e não usar ordinais.

## Representação e compatibilidade

O registro usa o envelope `.meta` existente, na chave reservada
`(classe=0x53434f4c, objeto=0, propriedade=1)`. Essa entrada é obrigatória
(`flags=1`), com versão do valor 1. Aplicações não devem editar essa chave
diretamente pelas APIs de anotações: ela pertence ao gerenciamento de schema.
Outras propriedades opcionais continuam sendo preservadas.

Seu valor começa com 24 bytes: `SCHCOL01` (8), último ID atribuído (u64),
quantidade de colunas ativas (u32) e reservado zero (u32). Seguem entradas
ordenadas por ID: ID (u64), comprimento do nome (u32), reservado zero (u32)
e bytes do nome, sem terminador. Todos os inteiros são little-endian.
IDs zero, repetidos ou fora da sequência, nomes duplicados, nomes inválidos,
tamanhos incorretos e versões desconhecidas são recusados.

O alocador aceita o último valor de 64 bits. A tentativa seguinte de ADD
falha antes de substituir arquivos do schema; não há retorno a zero.

A ativação publica os bits obrigatórios 0 (metadados) e 1 (identidade de
colunas) em `sets/table.format`. Essa marca é permanente, inclusive após
rollback da ativação. Leitores 0.4.22–0.4.25 recusam o bit novo. Leitores de
backup/JSON 0.4.24–0.4.25 também recusam a entrada obrigatória, impedindo que
restaurem o catálogo como uma anotação opcional e depois o desatualizem.
Binários anteriores à 0.4.22 não verificam o descritor: não devem ser usados
nessas bases.

O backup binário permanece v6 e o JSON permanece 2.1; ambos transportam a
entrada obrigatória completa e o último ID atribuído. Não há alteração de
layout nas structs persistidas ou nas structs públicas da ABI.

## Correções de ALTER encontradas durante a validação

O migrador usava `f.rel`, persistido após uma renomeação, como apelido de
origem em operações posteriores. Isso fazia a recriação do nome antigo
selecionar a coluna renomeada como origem. Os apelidos agora ficam restritos
ao contexto explícito da operação de renomeação.

A limpeza do catálogo de campos consultava `ptfield` depois de uma leitura
flat, que não carrega os cabeçalhos virtuais de listas. A exclusão podia ser
pulada, acumulando versões antigas dos campos a cada rebuild. A limpeza
agora coleta os recids físicos pertencentes à tabela e os exclui antes de
gravar o schema substituto. DROP usa a mesma correção. A suíte confere que
a quantidade de campos persistidos coincide com a do schema e reabre a base.

Isso não é uma auditoria nem uma reparação automática de catálogos antigos
que já tenham acumulado campos. A atualização de produção continua exigindo
backup e validação das bases reais.

## Verificação e limites

Resultados locais sem falhas: columnidcheck 100, objectmetacheck 61,
metajsoncheck 65, backupwidthcheck 76, indexmodelcheck 191, sqlcheck 788,
pgcheck 319 e transcheck 43. Preflight de formato e diff --check aprovados.

Na abertura, o registro de identidades deve corresponder aos nomes do schema;
divergências são recusadas. O mapa é preparado antes de substituir arquivos
e publicado após atualizar o catálogo de campos. Isso NÃO fornece atomicidade
de DDL ou recuperação após queda: falhas entre publicações de arquivos ainda
podem exigir recuperação pelos backups. WAL/DDL durável continuam pendentes.
A suíte transcheck aprovada não constitui garantia de rollback completo de DDL.

Pacote: `build/schipmyserver_0.4.26_amd64.deb`.
SHA-256: `3331b893310ad15b3392206a6770963e145609e3f13e91131e08a7bf8acc0437`.

Aceitação do pacote concluída em contêiner descartável no subspace: instalação
0.4.25 → 0.4.26, restauração de backup anterior, quatro suítes nativas,
leitura dos valores após os ALTERs e restauração por comandos administrativos.
O leitor real da 0.4.25 recusou abertura, restauração binária e schema JSON
com identidades; os destinos rejeitados não foram criados. O instalador antigo
também recusou downgrade. Log: `/var/tmp/schip-columns-EGVnTc/result.log`.
O contêiner foi removido; nenhuma base de produção foi montada ou convertida.
Serviço de produção do subspace confirmado ativo na 0.4.21.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

