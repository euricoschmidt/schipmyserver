> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Metadados no schema JSON — candidato 0.4.25

## Problema e escopo

A 0.4.24 preserva o catálogo `.meta` em cópias físicas e backup binário v6,
mas a exportação JSON não o carregava. Vincular propriedades a objetos SQL
antes de fechar esse caminho permitiria perdê-las ao recriar uma base por
JSON. Esta etapa resolve esse pré-requisito; a identidade persistente de
colunas, tipos, collations e namespaces ainda não foi implementada.

Não há alteração das structs persistidas, da ABI de structs públicas ou do
backup binário. A atualização não converte bases existentes. Continua sendo
necessário incluir `.meta` nas cópias físicas.

## Transporte e validação

O exportador `Tags_database` / `dbschip-admin -o json` emite versão JSON
`2.1`. Cada tabela com catálogo recebe `object_metadata`, contendo:

- `format`: `schip-object-meta-v1`;
- `hex`: array de strings hexadecimais que, concatenadas e decodificadas,
  reproduzem o envelope binário completo `SCHMETA1`.

Cada bloco emitido representa até 128 bytes. O limite evita truncamento pelo
buffer de formatação de escalares JSON. IDs de 64 bits não passam por números
JSON; bytes nulos, valores grandes e versões opcionais desconhecidas são
preservados sem arredondamento ou interpretação.

O leitor aceita maiúsculas e minúsculas nos dígitos, mas exige strings com
pares de dígitos hexadecimais, sem escapes, e rejeita blocos vazios, separador
final, campos duplicados no envelope e formatos desconhecidos. O catálogo
decodificado continua limitado a 1 MiB e passa pela validação binária de
tamanho, checksum, ordenação e capacidades. Uma tabela sem catálogo omite
`object_metadata`; ausência não cria arquivo vazio no destino.

`Tdb_json_create` valida todos os catálogos antes de criar a base, e os aplica
às respectivas tabelas após criar o schema. `Tdb_json_import`, destinado a
importar linhas numa base existente, valida todos os catálogos de entrada
antes da primeira linha e mantém os metadados do destino. Falhas posteriores
de E/S na criação ou importação não ganham atomicidade global nesta etapa.

Versões de JSON `2.0`, `2.1` e schemas antigos sem versão são aceitos. Versões
explícitas desconhecidas são recusadas. Importadores anteriores à 0.4.25 não
fazem essa verificação e podem ignorar `object_metadata`: usar 0.4.25 ou mais
recente para recriar bases a partir desse JSON.

`Tags_database` agora retorna `Tint` (`Ok`/`ERRO`). O comando administrativo
de exportação JSON e `jsonimport` devolve status de processo não zero quando
essas operações falham. Uma exportação interrompida pode deixar saída parcial;
ela não deve ser usada como backup.

## Verificação

- `make metajsoncheck`: 65 verificações sem falhas. Inclui catálogo com 70 KB,
  ID `UINT64_MAX`, versão opcional 7, comparação byte a byte, ausência de
  catálogo, dados, preservação do destino, versões JSON e corrupção.
- `make objectmetacheck`: 61 verificações sem falhas.
- `make backupwidthcheck`: 76 verificações sem falhas.
- `test/meta_json_verify.py`: parser JSON independente, checksum recalculado,
  ID de 64 bits e comparação de todos os bytes da propriedade.
- `git diff --check` aprovado nos dois repositórios.

Pacote: `build/schipmyserver_0.4.25_amd64.deb`.
SHA-256: `0000e150026b8726c5f4739945c3da7322c047ed979956ac0669496538472f06`.

Aceitação concluída no subspace em contêiner descartável, com esse mesmo
SHA-256: instalação 0.4.24 → 0.4.25, restauração v6, três suítes nativas e
exportação/recriação/importação pelos comandos administrativos. JSON do teste
nativo e JSON reexportado pelo pacote passaram no verificador Python.
Entradas inválidas devolveram status não zero. Log:
`/var/tmp/schip-json-GTTXiX/result.log`. Contêiner removido ao terminar;
produção confirmada ativa na 0.4.21, sem conversão nem atualização nesta etapa.

## Pendências estruturais

Vincular os metadados aos objetos SQL e definir seu ciclo de vida continua
pendente. Dumps SQL ainda não transportam o catálogo; isso deverá ser tratado
antes de habilitar propriedades que alterem semântica SQL. Recuperação
transacional durável e atomicidade de DDL após queda também continuam
pendentes. Esta entrega não torna o motor equivalente a MySQL/PostgreSQL.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

