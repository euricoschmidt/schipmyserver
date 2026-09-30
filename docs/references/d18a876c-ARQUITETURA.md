<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Arquitetura Interna do SchipDB

## Modelo de Objetos

```text
Tdb
  |
  +-- Tfdata                           ponteiros para dataset gerado
  +-- Tfile[]                         tabelas abertas
        |
        +-- s_table                   metadados da tabela
        +-- Tvar[]                    campos
        +-- Tflat                     arquivo flat mapeado
        +-- Tkey[]                    índices por campo
        +-- Tlink[]                   links Pt/Lt (cada lado aponta pra um .lkn via Tlnk)
        +-- Tlnk[] pmasters           .lkn dos campos Lt/blob desta tabela
        +-- Tfklink[] pfklinks        vistas das FKs SQL de saida
        +-- Tlnk[] pfkmasters         vistas dos slots SQL onde e pai
        +-- Tlnk[2] fkfiles           owners compartilhados .fk.s.lkn/.fk.m.lkn
        +-- Tvar **blob               campos blob
```

### `Tdb`

Representa o banco de dados aberto. Guarda id, flags, lista de tabelas, ponteiros de conveniência, permissões e estado global de execução. É obtido via @ref Tdb_open ou @ref Tdb_new.

Na abertura, `Tdb_open` recebe o dataset gerado (`Tfdata *fdata` e `Tfile *files`). No banco `teste`, esses parâmetros são `F_teste` e `N_teste`. Eles amarram as tabelas geradas, os ponteiros `P_teste`, e as imagens `R_teste`, `D_teste`, `O_teste` e `T_teste`.

Os arquivos ficam em `<raiz>/<banco>/` e `Tdb_open` faz `chdir(_DbRootDir)` na abertura. A raiz padrão é `/var/lib/schipmyserver`, sobrescrita em runtime pela variável de ambiente **`SCHIP_DBROOT`** (ver [GETTING_STARTED.md](c81a0a20-GETTING_STARTED.md) e [MANUTENCAO.md](8d88420f-MANUTENCAO.md)).

### `Tfile`

Representa uma tabela. Cada `Tfile` possui:
- schema da tabela (`s_table`);
- array de campos (`Tvar`);
- handle flat (`Tflat`);
- links (`Tlink`) quando há campos `Pt`;
- lista de blobs quando há `Type_blob`;
- buffers auxiliares para UI e navegação.

Quando o dataset é gerado, cada tabela ganha um ponteiro de conveniência em `P_<banco>`. Exemplo: `P_teste.cliente` aponta para o `Tfile` da tabela `cliente`, evitando buscas por string em runtime.

### `Tvar`

Representa um campo. O campo conhece seu tipo, tamanho, flags, relação, offset indireto pelos ponteiros `rec`, `old`, `def`, `tmp`, e rotinas de conversão via `Tvar_fromchar`, `Tvar_tochar`, `Tvar_compare` e similares.

Os arrays `Tvar` gerados em `db<nome>.c` são o schema executável do banco. Eles guardam flags como `Ix`, `Pt`, `Lt`, `Nn`, tipos como `Type_cnpj`, `Type_date`, `Type_time`, e referências entre tabelas.

---

## Dataset Gerado vs. API Declarativa (`dbschema.h`)

O SchipDB suporta dois métodos para definição de schemas de dados:

### 1. Dataset Gerado Automático (`teste -o dataset`)

`teste -o dataset` gera dois arquivos principais:

| Arquivo | Conteúdo |
|---|---|
| `db<nome>.h` | Structs C dos registros, enums de tabela/campo, macros de chave/acesso e declarações externas. |
| `db<nome>.c` | Arrays `Tvar`, array `Tfile N_<nome>[]`, `Tfdata F_<nome>[]` e instâncias globais `P/R/D/O/T_<nome>`. |

Na aplicação C:

```c
Db_teste = Tdb_open("teste", argv,
                    Tdb_flg_log_opened | Tdb_flg_init,
                    F_teste, N_teste, dbinit);
```

### 2. API Declarativa de Schemas (`include/dbschema.h`)

`include/dbschema.h` fornece macros declarativas leves para escrever schemas C de forma concisa e limpa:

```c
#include <dbschema.h>

/* 1. Definição dos campos da tabela VENDEDOR */
TDB_FIELDS(a_app_vendedor)
    TDB_INDEX(Type_cnpj, 1, 0, "cnpj", "CNPJ do Vendedor")
    TDB_VALUE(Type_char, 50, 0, "nome", "Nome Completo")
    TDB_VALUE(Type_double, 0, 0, "comissao", "Percentual de Comissão")
    TDB_LIST(a_app_cliente, "clientes", "Lista de Clientes do Vendedor")
TDB_END_FIELDS

/* 2. Definição dos campos da tabela CLIENTE */
TDB_FIELDS(a_app_cliente)
    TDB_INDEX(Type_cnpj, 1, 0, "cnpj", "CNPJ do Cliente")
    TDB_VALUE(Type_char, 60, 0, "nome", "Razão Social")
    TDB_LINK(a_app_vendedor, "vendedorid", "Pai: Vendedor Responsável")
TDB_END_FIELDS

/* 3. Agrupamento das Tabelas no Banco N_app */
TDB_TABLES(N_app)
    TDB_TABLE(a_app_vendedor, Flat, "vendedor", "Tabela de Vendedores"),
    TDB_TABLE(a_app_cliente, Flat, "cliente", "Tabela de Clientes"),
TDB_END_TABLES
```

O resultado dessa expansão é 100% compatível com os mesmos arrays `Tvar` e `Tfile` consumidos por `Tdb_open`, `Tdb_new`, `-o dataset` e `-o migrate`.

---

## Layout e Mapeamento `Tflat`

O arquivo de dados da tabela (`Tflat`) é mapeado em memória usando `mmap`:

```text
Tschiptree_map_header
  magic
  keylen
  version
  count            (último registro lógico)
  users            (contador de processos com o mmap aberto)
  hdrlen
  deleted[2]       (head/tail da lista de deletados)
  node
  mutex            (pthread_mutex_t robusto compartilhado)

Registro 1
Registro 2
...
Registro N
```

O primeiro campo de registros normais é `Trec` (chave/recid). Quando um registro é deletado, seu bit mais significativo é ligado (registro inativo) e os 63 bits restantes passam a guardar o `next` da lista de livres. O `prev` fica no segundo `Trec`. Assim a lista livre ocupa 16 bytes, não três células.

### `count`, crescimento e recuperação de espaço

`count` é o high-water — o maior id em uso, não a quantidade de registros vivos.
O arquivo cresce em blocos e só encolhe até `count`; nós deletados no meio vão
para a lista de livres e são **reusados**, não devolvidos ao disco. O arquivo é
truncado a `offset + count*recsize` no `close`, mas **apenas pelo último dono**
(lock exclusivo OFD) — uma saída suja deixava a cauda pré-alocada presa no
tamanho de pico. O comando `dbschip-admin -d <banco> -o trim -hash` faz essa redução
sob demanda em todas as tabelas e índices (via `Tschiptree_map_trim()`),
pulando com segurança os arquivos que estejam abertos por outro processo. Veja
o comando `-o trim` em [MANUTENCAO.md](8d88420f-MANUTENCAO.md).

---

## Buffers da Tabela e Imagens Globais

Cada tabela mantém 4 imagens de registro em memória:

| Buffer | Papel |
|---|---|
| `rec` | Registro corrente, usado para leitura e escrita em disco. |
| `old` | Imagem anterior, usada para detectar mudança de chave ou relacionamento. |
| `def` | Registro default usado por `Tfile_initrec`. |
| `tmp` | Conversões temporárias e cálculos auxiliares. |

No dataset gerado, essas imagens são expostas como ponteiros nativos C:

| Imagem Gerada | Acesso |
|---|---|
| `R_<banco>` | Ponteiro direto para o registro ativo da tabela (`R_teste.vendedor->nome`). |
| `D_<banco>` | Ponteiro direto para o registro default. |
| `O_<banco>` | Ponteiro direto para a imagem anterior. |
| `T_<banco>` | Ponteiro direto para o registro temporário. |

---

## Tipos de Tabela e Flags de Campos

### Tipos de Tabela (`s_table.type`)
- `Indexed`: Tabela indexada com chaves `schiptree`.
- `Flat`: Tabela flat sequencial sem chave primária complexa.
- `Binary`: Arquivo binário cru.
- `Blob`: Subtabela usada para gerenciar blocos de campos `Type_blob`.
- `Auto`: Tabela com criação automática de pai durante operações de link.

### Flags de Campos (`s_field.index`)
- `Ix`: Campo indexado com árvore `schiptree`.
- `Dp`: Permite chaves duplicadas no índice incorporando o `recid`.
- `Pt`: Chave estrangeira do filho para o pai. O par de ponteiros de
  encadeamento (prev/next) não fica no registro — vive num arquivo externo
  `.lkn` indexado pelo recid (ver [LINKS_E_BLOBS.md](c4dfeb21-LINKS_E_BLOBS.md)).
- `Lt`: Marcador da lista 1:N no pai — puro metadado de schema, sem espaço no
  registro. O head/tail da lista vive no `.lkn` do lado pai.
- `Nn`: Campo Not Null.
- `Sf`: Auto-relacionamento (Self-reference).
- `Vw`: Campo incluído em visões rápidas de TUI.

---

## Módulos do Sistema

| Arquivo | Responsabilidade |
|---|---|
| `src/dbschip.c` | Abertura, fechamento, schema, escrita, rewrite, delete, links, blobs e migração. |
| `src/dbflat.c` | I/O em `mmap`, navegação flat/índice, delete e reindex. |
| `src/dbsql.c` | Parser SQL, otimizador de planos, execução e formatação JSON. |
| `src/dbvar.c` | Tipos de domínio, conversão, comparação e formatação de dados. |
| `src/dbreport.c` | Gerador de relatórios e relatórios formatados. |
| `src/dbhtml.c` | Gerador de relatórios e exportações HTML. |
| `src/dbtags.c` | Processador de tags e templates. |
| `src/dbwin.c` | Interface TUI em terminal, formulários, menus e tratamento de `SIGWINCH`. |

---

### Propriedade Intelectual e Contato

**libschip** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*
