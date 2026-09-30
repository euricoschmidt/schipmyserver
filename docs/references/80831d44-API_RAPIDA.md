<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# API Rápida e Referência de Funções C

Este documento fornece a referência completa de funções C, tipos de dados, flags e estruturas principais da biblioteca **SchipDB**.

### FKs SQL agrupadas (formato v3)

- `Tdb_fkeys_linkbuild(db, tabela)`: constrói/reconstrói FKs elegíveis; NULL
  seleciona todas, nome seleciona entrada/saída. Retorna a quantidade selecionada
  construída ou ERRO. Não aceita escritas pendentes na transação.
- `Tdb_fkeys_linkset(db)` / `Tdb_fkeys_refresh(db)`: reabrem vistas dos slots
  compartilhados e acompanham mudanças da geração do esquema.
- `Tdb_fkey_active(link)`: indica se pai e filho possuem gerações válidas
  correspondentes; a existência de um arquivo isolado não basta.
- `Tdb_fkey_parent(link, source)`: resolve a chave SQL para recid físico;
  o resultado pertence ao contexto da operação, não ao slot persistido.

Tlnk agora admite vistas sobre um owner compartilhado; não copiar o mmap nem
fechar seu descritor por relação. Tfile/Tfklink também mudaram de ABI: recompile
os consumidores. Layout, lifecycle e comandos em [FOREIGN_KEYS.md](649246aa-FOREIGN_KEYS.md).

---

## 1. Abrir, Criar e Fechar Banco

```c
Tdb *Tdb_open(Tchar *name, Tchar **argv, Tint flg,
              Tfdata *fdata, Tfile *files, Tvoid (*init)(Tdb *));

Tdb *Tdb_new(Tchar *name, Tchar **argv, Tint flg,
             Tfdata *fdata, Tfile *files, Tvoid (*init)(Tdb *));

Tvoid Tdb_close(Tint flg, Tdb *db);
```

Exemplo com dataset gerado por `teste -o dataset`:

```c
#include <dblib.h>
#include <dbteste.h>

Tdb *db = Tdb_open("teste", argv,
                   Tdb_flg_log_opened | Tdb_flg_init,
                   F_teste, N_teste, dbinit);
```

### Flags de Abertura do Banco (`flg`)

| Flag | Descrição |
|---|---|
| `Tdb_flg_init` | Inicializa as tabelas e índices na abertura. |
| `Tdb_flg_create` | **Reseta e recria** o banco e encerra o processo com `exit(0)`. Flag de ferramenta CLI, não de aplicação — para criar sem encerrar, use `Tdb_new()`. |
| `Tdb_flg_reset` | Reseta (limpa) todas as tabelas na abertura. |
| `Tdb_flg_hash` | Tolera divergência entre o hash de estrutura gravado em `Tfdata` e o schema em disco. **Sem esta flag, a divergência encerra o processo com `exit(ERRO)`.** |
| `Tdb_flg_log_opened` | Emite log detalhado das tabelas abertas. |
| `Tdb_flg_temp` | Cria banco temporário (em `/tmp`). |
| `Tdb_flg_lock` | Força locking estrito nas tabelas. |

> `Tdb_open()` apenas guarda `argv` em `db->argv`; ele não interpreta nada.
> `Tdb_opts()` e `Tdb_cmd()` pertencem à ferramenta `dbschip-admin`
> (`lib/libschip/dbschip-admin.c`): não existem em `libschip.so`/`.a` e **não são
> declarados em `dbschip.h`** — chamá-los de uma aplicação é erro de compilação.
> Num programa que os implemente, um `argv` com `-o <comando>` faz o comando ser
> executado e o processo terminar; passar `NULL` como `argv` evita qualquer
> interpretação de linha de comando.

Para criar o banco quando ele ainda não existe, sem encerrar o processo:

```c
Tchar path[PATH_MAX];

snprintf(path, sizeof(path), "%s/%s/sets/table", _DbRootDir, "meubanco");
if(access(path, W_OK))
    db = Tdb_new("meubanco", NULL, Tdb_flg_init, F_meubanco, N_meubanco, NULL);
else
    db = Tdb_open("meubanco", argv, Tdb_flg_init | Tdb_flg_hash,
                  F_meubanco, N_meubanco, NULL);
```

> **Diretório raiz.** `_DbRootDir` é a raiz onde ficam `<banco>/sets/` e
> `<banco>/data/` (padrão `/var/lib/schipmyserver`). `Tdb_open()` faz `chdir(_DbRootDir)` na
> abertura. A raiz pode ser trocada em runtime pela variável de ambiente
> **`SCHIP_DBROOT`** (se definida, sobrescreve `_DbRootDir` antes do `chdir`),
> permitindo apontar a mesma aplicação/ferramenta para qualquer raiz sem
> recompilar.

---

## 2. Tipos de Domínio (`dbtypes.h`)

O SchipDB possui suporte nativo a tipos de dados de domínio com validação, conversão e formatação automática via `Tvar`:

| constante | representação | descrição |
|---|---|---|
| `Type_double` | `double` | Ponto flutuante de dupla precisão. |
| `Type_val` / `Type_uval` | inteiro escalado | Decimal EXATO: inteiro de 1, 2, 4, 8 ou 16 bytes conforme `size`, dividido por 10^`dec`. É o alvo de `DECIMAL`/`NUMERIC`, até 38 dígitos. |
| `Type_byte` / `Type_ubyte` | 8 bits | Com e sem sinal. |
| `Type_short` / `Type_ushort` | 16 bits | Com e sem sinal. |
| `Type_int` / `Type_uint` | 32 bits | Com e sem sinal. |
| `Type_long` / `Type_ulong` | 64 bits | Com e sem sinal. `BIGINT` é o COM sinal nos dois dialetos SQL. |
| `Type_i128` / `Type_ui128` | 128 bits | Com e sem sinal. |
| `Type_date` | `Tdate` | Data no formato `YYYYMMDD`. |
| `Type_time` | `Ttime` | Data e hora **empacotadas**: `YYYYMMDD * 1000000 + HHMMSS`. **Não é epoch Unix** — use `Ttime_now()`, nunca `time(0)`. |
| `Type_times` | `Ttime` | Mesma representação; difere só na apresentação da TUI. |
| `Type_rec` | `Trec` | Chave de registro. |
| `Type_char` | String C | Largura FIXA, preenchida com espaços, comparada por `strcmp`. |
| `Type_string` | bytes crus | Largura FIXA de `size` bytes, **sem terminador** — o `PIC X(n)` do COBOL. Lê e escreve exatamente `size` bytes, inclusive `0x00`. Não confundir com `Type_char`. |
| `Type_varchar` | varlen | Texto de comprimento VARIÁVEL: cabeçalho e prefixo inline no registro, transbordo em `<tabela>.<campo>.var`. É onde caem `varchar`, `text` e `longtext`. |
| `Type_varbin` | varlen | Binário de comprimento variável (`blob`, `bytea`, `binary`). |
| `Type_varjson` | varlen | JSON validado por `Tjson_parse` na escrita. |
| `Type_bit` | 1 bit | Booleano 0/1. |
| `Type_bool` | `Tbool` | Booleano S/N. |
| `Type_opt` | índice | Enumeração (índice em array `Toptm`). |
| `Type_num` / `Type_unum` / `Type_comp` | COBOL | Numérico compactado com e sem sinal; `Type_comp` é binário big-endian. |
| `Type_memo` | arquivo separado | **Legado.** `text`/`longtext` mapeiam para `Type_varchar` desde o formato varlen: o `Type_memo` reservava a largura declarada em TODA linha, paga vazia ou não. |

A lista viva é o `enum` em `include/dbtypes.h`; a tabela de comportamento por
tipo (nome SQL, se é numérico, largura) é `Types[]` em `src/dbvar.c`.

---

## 3. Flags de Campos (`s_field.index`)

Ao declarar um campo `Tvar`, os seguintes flags podem ser combinados:

| Flag | Máscara | Função |
|---|---|---|
| `Ix` | `0x0001` | **Índice:** O campo possui índice `schiptree` para busca e ordenação. Sem `Dp`, é chave **única**: a segunda gravação com o mesmo valor retorna `ERRO` (`Tdb_err_dupkey`). |
| `Dp` | `0x0002` | **Duplicatas permitidas:** o `recid` entra na chave, autorizando valores repetidos no índice. |
| `Pt` | `0x0004` | **Pointer:** Chave estrangeira para outra tabela. O encadeamento prev/next mora num arquivo externo `.lkn`, não no registro. |
| `Lt` | `0x0008` | **List:** Marca a lista 1:N no pai. Não ocupa espaço no registro — só nomeia o `.lkn` que guarda o head/tail. |
| `Vw` | `0x0010` | **View:** Exibido em listas rápidas e resumos de TUI. |
| `Nn` | `0x0020` | **Not Null:** Campo de preenchimento obrigatório. |
| `Sf` | `0x0040` | **Self-reference:** Auto-relacionamento (tabela com ela mesma). |
| `Ck` | `0x0080` | **Check:** Campo com validação por callback customizado. |
| `I8` | `0x8000` | **Índice 64 bits:** Força a criação do índice em 64 bits (para tabelas com mais de 2^31 registros). O default de criação na biblioteca já é 32 bits (`Tschiptree_flg_rec32`). |
| `Icg(n)` | `0x0E00` | **Grupo composto:** campos `Ix` com o mesmo grupo `n` (1..7) formam UMA chave concatenada. |
| `Ixs` | `0x1000` | **Índice próprio além do composto:** devolve ao campo a chave de coluna única que ele perderia por participar de um grupo. |
| `Icp(n)` | `0x6000` | **Posição na chave composta** (0..3). Decide quem lidera a chave e, portanto, quais buscas por prefixo o índice atende. |

O `dup` de uma chave composta sai do flag do **primeiro** campo do grupo: um
`Dp` sobrando ali torna a chave inteira duplicável e ainda paga os 8 bytes do
`recid` por entrada.

Além dos flags, o `Tvar` carrega o `DEFAULT` da coluna quando vem de um
dataset: `.d = "texto"` ou `.dnull = 1` (ver [DATASET.md](c1a2776b-DATASET.md)).

---

## 4. Localização de Tabelas e Campos

```c
Tfile *Tdb_filebyname(Tdb *db, char *name);
Tint   Tdb_codbyname(Tdb *db, char *name);
Tvar  *Tfile_fieldbyname(Tfile *p, Tchar *str, Tint flg);
Tint   Tfile_posbyname(Tfile *p, Tchar *str, Tint flg);
```

Para código de alta velocidade, utilize os ponteiros compilados gerados no dataset:

```c
Tfile *cliente = P_teste.cliente;
Tvar  *cnpj    = cliente->F + f_teste_cliente_cnpj;
```

---

## 5. Preparação, Escrita, Reescreva e Exclusão

```c
/* Inicializa registro com valores padrão (reset_fields = True/False) */
Tvoid Tfile_initrec(Tfile *p, Tbool reset_fields);

/* Escreve novo registro (key = Tflat_flg_newrec) ou atualiza existente */
Trec Tdb_write(Tfile *p, Trec key);

/* Reescreve o registro corrente posicionado */
Trec Tdb_rewrite(Tfile *p);

/* Exclui o registro pelo seu recid (flatkey) */
Trec Tdb_delete(Tfile *p, Trec flatkey);
```

Exemplo idiomático:

```c
Tfile_initrec(P_teste.vendedor, True);
R_teste.vendedor->cnpj = 66222333000181ULL;
strcpy(R_teste.vendedor->nome, "Vendedor Exemplo");
R_teste.vendedor->criadoEm = Ttime_now();   /* Type_time: nunca time(0) */
Tdb_write(P_teste.vendedor, Tflat_flg_newrec);
```

> `Tfile_initrec()` copia a imagem de defaults sobre o registro, e nela os campos
> `Type_time` valem o instante corrente. Campos de prazo, bloqueio ou expiração
> precisam ser zerados explicitamente, sob pena de nascerem "vencendo agora".

---

## 6. Leitura e Seleção de Índices

Não há uma chamada que "seleciona o índice ativo": o índice é escolhido pelo
`Tkey *` que se passa na leitura. `Tflat_readrec` vai direto pelo recid;
`Tflat_readkey` vai pela chave que o `Tkey` descreve.

```c
/* Leitura direta por chave primária (recid) */
Trec Tflat_readrec(Tflat *f, Trec flatkey);

/* Leitura por chave de índice */
Trec Tflat_readkey(Tflat *f, Tkey *k, Tvoid *key);

/* Lê recursivamente todos os pais (FKs) do registro corrente de uma só vez */
Tshort Tdb_readeep(Tfile *p);
```

---

## 7. Navegação com `Tkey_for` e `Tdb_forlist`

### Varredura de Tabela ou Índice (`Tkey_for`)

```c
/* Varre a tabela flat do início ao fim */
Tkey_for(f, Tflat_flg_flat, NULL, Tflat_flg_next) {
    /* Registro corrente disponível no buffer */
}

/* Varre por um índice em ordem reversa */
Tkey_for(f, Tflat_flg_pkey, NULL, Tflat_flg_prev) {
    /* Processamento em ordem descendente */
}
```

### Navegação de Relacionamento 1:N (`Tdb_forlist`)

```c
Tdb_forlist(tabela_filha, campo_pai_enum, Tflat_flg_next) {
    /* Percorre todos os filhos vinculados ao registro pai corrente */
}
```

---

## 8. Execução e Processamento de SQL em C

```c
Tsql_result *Tsql_exec(Tdb *db, Tchar *sql);
Tchar       *Tsql_json(Tsql_result *r);
Tvoid        Tsql_free(Tsql_result *r);
```

O subconjunto SQL atual cobre `SELECT` com `JOIN`, `UNION`, subconsultas,
agregações, `INSERT`/`UPDATE`/`DELETE` e `RETURNING` simples
(`RETURNING *` ou lista de colunas). O parser de DDL usado pelo servidor aceita
também `SERIAL`/`BIGSERIAL`, `JSONB` e arrays PostgreSQL como armazenamento
textual para importação/round-trip.

### Processando a Struct `Tsql_result` diretamente em C (Sem JSON)

```c
Tsql_result *res = Tsql_exec(db, "SELECT id, nome FROM cliente WHERE comissao > 5.0");
if (res && res->ok) {
    printf("Total de registros: %d | Colunas: %d\n", res->count, res->ncols);

    /* Exibe os nomes das colunas */
    for (int c = 0; c < res->ncols; c++) {
        printf("Coluna [%d]: %s\n", c, res->cols[c]);
    }

    /* Iteração sobre as linhas retornadas */
    for (int r = 0; r < res->count; r++) {
        char **row = res->rows[r];
        printf("Linha %d: ID=%s | Nome=%s\n", r, row[0], row[1]);
    }

    Tsql_free(res);
}
```

---

## 9. Dataset escrito à mão

O formato de `db<nome>.h` / `db<nome>.c` é o mesmo, seja gerado por
`-o dataset` ou escrito manualmente. As regras de layout — pareamento
`Pt`/`Lt` (nenhum dos dois ocupa espaço na struct), enums, macros `k_*` e o
fluxo do hash de estrutura — estão em [DATASET.md](c1a2776b-DATASET.md).

---

## 9b. Backup, restauração e importação

```c
/* Dump binario autodescrito: db->file, ou stdout quando nao houver -f.
 * Honra db->tableid (-t) para uma tabela so'. */
Tint  Tdb_backup(Tdb *db);

/* Le o dump de db->infile no banco ABERTO, casando os campos pelo NOME --
 * o destino pode ter schema diferente do da origem. */
Tint  Tdb_restore(Tdb *db);

/* Cria o banco vazio com o schema do cabecalho do dump e devolve-o aberto. */
Tdb  *Tdb_restore_create(Tchar *id, Tchar *path);

/* Cria o banco a partir do SCHEMA de um dump `-o json` (sem os dados). */
Tdb  *Tdb_json_create(Tchar *id, Tchar *path);

/* Importa os DADOS de um JSON para dentro do banco aberto. */
Tint  Tdb_json_import(Tdb *db);
```

Detalhes do formato, da preservação de `recid` e do casamento por nome em
[BACKUP.md](9dc9c8a1-BACKUP.md).

### `DEFAULT` das colunas

```c
/* Grava na imagem `.def` os DEFAULT declarados no dataset (Tvar.d/Tvar.dnull).
 * Chamado por Tdb_new(); so' faz sentido na criacao do banco. */
Tint    Tfile_default_apply(Tfile *p);

/* Persiste a imagem `.def` corrente da tabela. */
Tint    Tfile_default_save(Tfile *p);

/* Prepara em `tmp` o valor natural de cada tipo -- referencia de
 * Tdb_defaultstr(). Chamar uma vez por tabela. */
Tvoid   Tdb_defaultbase(Tfile *p);

/* Texto do DEFAULT gravado em `.def`, ou NULL se a coluna nao tem default
 * proprio (isto e', se o valor e' igual ao natural do tipo). */
Tchar  *Tdb_defaultstr(Tvar *v, Tchar *buf, Tint sz);
```

---

## 10. Funções Utilitárias Gerais

```c
/* Gera o hash MD5 da estrutura do schema para verificação de integridade */
Tchar *Tdb_gethash(Tdb *db, Tchar *buf);

/* Executa um callback para cada tabela aberta no banco */
Tvoid Tdb_nextfile(Tdb *db, Tvoid (*funcao)(Tdb *, Tfile *, Tshort), Tshort flg);
```

---

### Propriedade Intelectual e Contato

**libschip** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*
