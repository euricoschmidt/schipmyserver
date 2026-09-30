> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Identidade persistente de chaves nativas — candidata 0.4.29

As chaves nativas sem nome, definidas nos campos, passam a ter IDs lógicos
persistentes. Complementam os índices nomeados de `s_index`, tratados na
0.4.28. A ativação é explícita pela API; abrir uma base antiga não converte
seus catálogos. Não há mudança de layout das structs públicas ou dos
registros de dados, nem aumento adicional no limite de 32 componentes.

## API e identidade

- `Tdb_native_index_id(f, key_number, &id, create)` retorna 1 quando encontra
  ou cria, 0 quando ausente/inaplicável, e ERRO em falha.
- `Tdb_native_index_identity` também retorna os 16 bytes da identidade da
  tabela, ativando-a quando solicitado. Saídas são zeradas em ausência/erro.
- `key_number` é o seletor atual de `Tkey`, contado desde zero. Deve ser
  obtido novamente após DDL; não é o ID persistente. Chaves nomeadas e a
  chave interna de recid são excluídas desta API.

Cada assinatura contém os IDs persistentes das colunas componentes, na ordem
da chave, e a regra de unicidade. Renomear/reordenar fisicamente colunas ou
alterar sua largura preserva a identidade. Alterar os componentes, sua ordem
lógica ou a unicidade produz outra assinatura e outro ID. A indicação de
PRIMARY KEY e o formato físico schip32/schip64 não compõem a assinatura.
IDs são uint64, não são reutilizados e a exaustão é recusada antes da troca
dos arquivos. Assinaturas duplicadas são recusadas pelo codec.

O contexto completo é base + tabela + classe de objeto + ID. Índices nativos
e nomeados têm sequências distintas. Clones de backups preservam os IDs
lógicos e precisam do contexto da base para serem distinguidos.

## Formato e compatibilidade

Registro reservado em `.meta`: classe `0x53434e4b`, objeto 0, propriedade 1,
versão 1, flag obrigatória 1. Payload `SCHNAT01` usa o codec compartilhado de
IDs: cabeçalho de 24 bytes (magic 8, maior ID alocado u64 LE, quantidade u32
LE, reservado u32 zero), seguido de entradas ordenadas por ID. Cada entrada
tem ID u64 LE, tamanho do nome u32 LE, reservado u32 zero e nome sem NUL.

O nome é SHA-256 em 64 caracteres hexadecimais minúsculos. A entrada do hash
começa com quatro bytes: versão 1, unicidade (0/1), quantidade de componentes,
zero. Seguem os IDs das colunas em u64 LE, na ordem da chave. O registro de
colunas é obrigatório quando há registro nativo. A abertura verifica se as
assinaturas correspondem às chaves efetivamente carregadas.

O bit 4 de `table.format` sinaliza a capacidade. Sua ativação exige também
metadados e colunas: máscara 19; com identidade de tabela, 23; com índices
nomeados, 31. Bits são monotônicos, inclusive após rollback. Backup binário
v6 e JSON 2.1 continuam preservando o envelope completo. Leitores anteriores
recusam o novo registro obrigatório, e o preinst recusa downgrade de bases
ativadas. Versões anteriores ao descritor de formato (0.4.22) não oferecem
essa proteção e não devem abrir essas bases.

## Validação

`make nativeidcheck`: 71 verificações, incluindo chave composta, renomeação,
reordenação/tipo, exclusão de coluna, unicidade, coexistência com índice
nomeado, rollback de ativação, exaustão u64, reabertura, backup/JSON e recusa
de assinatura divergente. A chave SQL de 32 componentes usa `s_index`; o
teste confirma a preservação de seu ID nomeado após renomeação/reordenação.

Regressões: indexid 91, tableid 74, columnid 100, objectmeta 61, metajson 65,
backupwidth 76, indexmodel 191, SQL 788, PostgreSQL 319, transações 43.
Total com a suíte nova: 1.879 verificações sem falhas. Preflight do formato
e `git diff --check` aprovados.

Pacote instalado e aprovado em contêiner descartável Ubuntu 24.04 no
subspace, sem montar dados de produção. Validou upgrade 0.4.28 → 0.4.29,
backup anterior, sete suítes com bibliotecas instaladas, consulta dos dados,
restore binário/JSON e recusa pelo leitor 0.4.28 de abertura/importação e
downgrade. Harness: `test/native_id_package.sh`. Log remoto:
`/var/tmp/schip-nativeids-6rl0DW/result.log`.

Pacote: `build/schipmyserver_0.4.29_amd64.deb`. SHA-256:
`e83525a75d89d6a6fb6f214a27364b7ec07b84071302b9adcc7f09d9b5d00618`.
Produção subspace confirmada ativa na 0.4.21. Observium não foi alterado;
nenhuma base de produção foi convertida nesta etapa.

## Limites que continuam pendentes

Esta etapa não elimina futuras evoluções estruturais. Tipos, collations,
namespaces e exportação SQL dos metadados ainda precisam de trabalho.
Não há WAL nem atomicidade de DDL envolvendo múltiplos arquivos diante de
queda de energia/processo. A publicação atômica de um arquivo de metadados
e o rollback disponível não substituem essas garantias.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

