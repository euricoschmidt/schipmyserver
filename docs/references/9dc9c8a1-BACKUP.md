<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Backup e restauração

A SchipDB tem três formas de tirar um banco de dentro do disco e colocá-lo em
outro lugar. Elas não competem: cada uma resolve um problema.

| Formato | Comando | Schema | Dados | Serve para |
|---|---|---|---|---|
| **binário** | `-o backup` / `-o restore` | sim | sim | backup e restauração de verdade |
| **JSON** | `-o json` / `-o jsonschema` / `-o jsonimport` | sim | sim | inspeção, `diff`, interoperar |
| **dataset C** | `-o dataset` | sim | não | compilar o schema numa aplicação |

O formato XML foi **removido** em 2026-08-18. A exportação existia, mas o
importador (`Tdb_import`) nunca esteve ligado a comando nenhum — não havia
caminho de volta.

---

## 1. Binário: `-o backup` e `-o restore`

```bash
# banco inteiro para um arquivo
$ SCHIP_DBROOT=/var/lib/schipmyserver dbschip-admin -d meubanco -o backup -f meubanco.sbk

# uma tabela só
$ dbschip-admin -d meubanco -t itens -o backup -f itens.sbk

# sem -f a saída vai para stdout (dá para canalizar)
$ dbschip-admin -d meubanco -o backup | gzip > meubanco.sbk.gz

# restaurar; se o banco não existir, ele é criado pelo cabeçalho do dump
$ SCHIP_DBROOT=/var/lib/outro dbschip-admin -d meubanco -o restore -i meubanco.sbk
```

O restore é **autossuficiente**: não precisa do dump SQL original nem de
compilar um dataset. O cabeçalho traz o schema completo — tipos, flags,
índices compostos, catálogo `s_index` e os `DEFAULT`.

A versão 4 preserva a largura individual `schip32`/`schip64` dos índices. O
leitor aceita também a versão 3. Leitores anteriores recusam backups v4, pois
não interpretam os novos flags de largura no catálogo de índices.

### O formato

```
┌── CABEÇALHO ───────────────────────────────────────────────┐
│ magic "SCHIPBK1" · versão 4 · flags · ntabelas             │
│                                                            │
│ por tabela:                                                │
│   nome · tipo · lkm · nfields · nindexes · nullbytes       │
│   nrecs · maxrecid · primary_key · nfkeys                  │
│   por campo: nome · type · size · dec · mat · flags        │
│              modo · bytes · tabela relacionada (Pt/Lt)     │
│   defaults: espécie · tamanho · texto   (um por campo)     │
│   índices:  nome · unique · colunas por NOME · prefix      │
│   FK:       nome · colunas · tabela e colunas do pai       │
│             ON DELETE · ON UPDATE                          │
├── REGISTROS ───────────────────────────────────────────────┤
│ int64 recid │ bitmap NULL │ campo │ campo │ ...            │
│ int64 recid │ bitmap NULL │ campo │ campo │ ...            │
└────────────────────────────────────────────────────────────┘
```

O nome do campo aparece **uma vez**, no cabeçalho — é o que separa este formato
de um dump textual, onde cada registro repete todos os nomes.

Cada campo tem um **modo**, decidido na geração e gravado no cabeçalho:

| Modo | No arquivo | Quando |
|---|---|---|
| `Tbk_raw` | os bytes crus, largura fixa | campo de até 8 bytes |
| `Tbk_var` | `uint16` tamanho + bytes, sem o padding | campo maior que 8 bytes |
| `Tbk_blob` | `uint32` tamanho + conteúdo | `Type_blob` e todo comprimento variável (`varchar`/`varbin`/`varjson`) |
| `Tbk_none` | nada | `Lt` — descrito, mas não ocupa byte no registro |

O modo `Tbk_var` não é detalhe de implementação: um `varchar(255)` guardando 17
caracteres ocupa os 256 bytes cheios no registro, e sem o corte do padding o
dump binário sai **maior** que o mesmo dado em JSON. Medido com 2000 linhas:
546 KB cru contra 171 KB de JSON; com o corte, 89 KB. O registro é preenchido
com `\0`, então cortar o rabo é exato.

### O `recid` é preservado

Cada registro começa pelo seu `recid`. Sem isso todo campo `Pt` — que guarda o
`recid` do pai — passaria a apontar para outra linha depois da restauração.

Gravando na ordem do arquivo, cada inserção cai exatamente no `recid` de
origem. Onde a numeração da origem tem **saltos** (linhas apagadas), o restore
cria um registro-tampão para a sequência não escorregar:

```
origem:   1   2   ✗   4   5   6          (o recid 3 foi apagado)

restore:  1   2  [3]  4   5   6          [3] = tampão
                  │
                  └── no FIM da tabela: Tflat_delete(3)
                      → volta para a lista de deletados, reaproveitável
```

Duas escolhas que não são arbitrárias:

- **O tampão usa `Tflat_writerec`/`Tflat_delete`, nunca `Tdb_write`.** Ele não
  pode entrar em índice nenhum: dois tampões com valores default colidiriam
  numa chave única.
- **A entrega para a lista de deletados fica para o fim da tabela.** Apagando
  na hora, o `Tflat_deleted_remove()` da inserção seguinte reaproveitaria o
  buraco imediatamente e a próxima linha cairia no `recid` errado.

O `recid` só pode ser preservado em tabela **vazia**. Restaurar por cima de
dados existentes acrescenta com numeração nova, e o restore avisa quando isso
acontece numa tabela com `Pt`/`Lt`.

### `Pt`, `Lt` e o religamento

`Pt` é um campo escalar comum (o `recid` do pai) e vai no dump como qualquer
outro. `Lt` não ocupa byte no registro — a lista mora no `.lkn` —, mas **é
descrito no cabeçalho**: sem ele o schema recriado perde o lado mestre do
relacionamento e o `Pt` do filho fica órfão.

Os dois carregam o **nome** da tabela relacionada, não o número: `cdfile` é uma
posição em `db->i`, que pode ser outra no destino. Na criação, o cabeçalho é
lido em duas passadas — a primeira só colhe os nomes das tabelas, porque um
`Lt` do pai aponta para um filho que só aparece adiante no arquivo.

Os arquivos `.lkn` são reconstruídos **no fim**, depois de todas as tabelas,
não durante a carga: um filho pode ser gravado antes do pai. É o mesmo trio que
o comando `manut` usa — `Tdb_linkset()` → `Tdb_linkclear()` → percorrer
religando com `Tdb_writelink()` nas duas fases.

Para FKs SQL, o restore desativa os vínculos anteriores e chama
`Tdb_fkeys_linkbuild()` após carregar os registros. As declarações do catálogo
são preservadas; os slots e gerações dos arquivos agrupados são reconstruídos
no destino, não copiados como posições físicas. Uma FK órfã impede a
reconstrução válida e deve ser investigada. Ver [FOREIGN_KEYS.md](649246aa-FOREIGN_KEYS.md).

### Blob

O conteúdo vai no dump via `Tblob_read()`. Na volta, `Tblob_write()` roda
**depois** do `Tdb_write()`: ele encadeia os pedaços e reescreve o registro
mestre com o ponteiro da cadeia.

Uma armadilha para quem for mexer: `Tfile_fieldbyname()` **nunca acha coluna
blob**, porque passa por `Tvar_valid()`, que recusa `Type_blob` e `Lt` de
propósito (são invisíveis para UI e iteração normal). O casamento por nome no
restore varre `p->F` direto.

---

## 2. Restaurar num banco com schema diferente

O casamento origem → destino é pelo **nome** do campo:

```
dump      hostid   host      status   saldo    descr    aspas
            │        │         │        │        ╳        ╳    ← não existem no destino
            ▼        ▼         ▼        ▼
destino   hostid   host      status   saldo   novacol
         (igual) (128→255) (int→big) (4→2)   (fica no DEFAULT)
```

| Situação | O que acontece |
|---|---|
| mesmo nome, mesmo layout | `memcpy` dos bytes |
| mesmo nome, layout diferente | passa por texto: `Tvar_tochar` → `Tvar_fromchar` |
| coluna só no dump | descartada |
| coluna só no destino | fica no `DEFAULT` dela |
| tabela só no dump | pulada, com aviso e contagem |

A conversão por texto usa o mesmo par de funções do dataset e do import de SQL
— um codificador só para a biblioteca inteira. Para interpretar bytes de origem
num layout que não é o do destino, o restore fabrica um `Tvar` sintético a
partir do cabeçalho; ele precisa de `Tvar_init()`, que é quem instala
`Types[].funcao`, o formatador do tipo. Sem essa chamada `Tvar_tochar` cai no
ramo genérico e devolve `{<campo:21> unknown}` em vez do valor.

---

## 3. JSON

```bash
$ dbschip-admin -d meubanco -o json > meubanco.json        # schema + dados
$ dbschip-admin -d novo -o jsonschema -i meubanco.json     # cria o banco
$ dbschip-admin -d novo -o jsonimport -i meubanco.json     # carrega as linhas
```

A exportação carrega tipo da tabela, flags de cada campo (inclusive
`Icg`/`Icp`/`Ixs`), `DEFAULT` (`"default"` ou `"dnull"`), o catálogo de índices
e os dados:

```json
{"recid":3,"lkm":0,"type":"Flat|Nullmap","nf":8,"rel":"hosts",
 "fields":{
   "hostid":{"index":"Ix|Nn","type":"Type_ulong","size":1},
   "status":{"index":"Nn","type":"Type_int","size":1,"default":"3"},
   "descr" :{"index":"0","type":"Type_char","size":65,"dnull":1}},
 "indexes":[{"name":"hosts_2","unique":1,"fields":["host","status"],
             "prefix":[0,0]}],
 "data":[ ... ]}
```

`jsonschema` monta `Tfile[]`/`Tvar[]` e chama `Tdb_new()` — o mesmo caminho do
`schipmyimport` e do restore binário. **A criação de banco tem um lugar só na
biblioteca**: o que muda de um importador para o outro é de onde vem a
descrição, nunca como o banco nasce.

Escolha entre os dois: JSON é legível e diffável; o binário é 2× menor, guarda
o `recid`, atravessa `Pt`/`Lt` e blob, e não passa valor nenhum por texto
quando o layout bate.

---

## 4. API

```c
Tint  Tdb_backup(Tdb *db);                        /* db->file ou stdout */
Tint  Tdb_restore(Tdb *db);                       /* db->infile, banco aberto */
Tdb  *Tdb_restore_create(Tchar *id, Tchar *path); /* cria pelo cabeçalho */
Tdb  *Tdb_json_create(Tchar *id, Tchar *path);    /* cria pelo schema JSON */
Tint  Tdb_json_import(Tdb *db);                   /* dados, banco aberto */
```

---

## 5. Limites

- **Tabela não vazia não preserva `recid`.** O restore avisa quando a tabela
  tem `Pt`/`Lt`, porque os ponteiros vão apontar errado.
- **Só acrescenta.** Não há modo "substituir": para restaurar por cima,
  esvazie o destino antes.
- **Sem transação.** O restore grava registro a registro; uma queda no meio
  deixa a carga pela metade. Restaure para um diretório novo e troque depois.
- **Dump da versão 2 não é lido.** A checagem de versão é por igualdade, e a
  v3 mudou o cabeçalho: ganhou `primary_key` e as FOREIGN KEY, a largura do
  campo passou de 16 para 32 bits (sem isso `text` voltava como `varchar(1)`),
  e o `DEFAULT` passou a ter três estados — sem default, `NULL` e valor, que
  pode ser vazio. Na prática não há dump v2 de banco SQL para ler: qualquer
  tabela com coluna de texto e ao menos uma linha derrubava o `-o backup`.

---

## 6. Tabela `Raw`

O arquivo de uma tabela `Raw` é **externo** e a biblioteca nunca o cria — se
faltar, o open falha apontando o caminho, porque para uma aplicação isso é
quase sempre disco não montado, e um arquivo vazio esconderia a falha.

O restore é a exceção: o dump traz as linhas, então ele abre com `O_CREAT`
(`Tdb_flg_rawcreate`). Sem isso um único `Raw` no banco tornava o backup
inteiro não-restaurável. Arquivo existente continua sendo respeitado — nunca
há truncamento.

---

## Veja também

- [DATASET.md](c1a2776b-DATASET.md) — o dataset C, os flags e os `DEFAULT`
- [LINKS_E_BLOBS.md](c4dfeb21-LINKS_E_BLOBS.md) — `Pt`, `Lt`, `.lkn` e blobs
- [MANUTENCAO.md](8d88420f-MANUTENCAO.md) — os demais comandos do `dbschip-admin`
- [ARQUIVOS_E_INDICES.md](f7aa0bcb-ARQUIVOS_E_INDICES.md) — flat-file, `recid` e a
  free-list de deletados

---

### Propriedade Intelectual e Contato

**libschip** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*
