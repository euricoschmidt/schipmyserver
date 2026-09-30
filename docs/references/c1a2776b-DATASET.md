<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Dataset C: escrevendo e mantendo `db<nome>.h` / `db<nome>.c`

> Esta documentação também incorpora as lições verificadas em uma aplicação
> real de gestão BaaS. Os exemplos do Ereisma usam o mesmo formato manual de
> dataset e ajudam a identificar os erros que só aparecem quando o banco é
> aberto por um serviço multiprocesso.

O dataset é o par de arquivos que descreve o banco para a biblioteca e, ao mesmo
tempo, entrega à aplicação structs nativas para acesso direto no caminho quente.
Ele pode ser gerado por `<app> -o dataset` ou escrito à mão — o formato é o
mesmo, e este documento descreve as regras que o formato precisa respeitar.

Escrever à mão é comum quando o schema nasce junto com a aplicação e o
programador quer controlar índices, relacionamentos e nomes desde o início. Em
troca, é preciso manter as duas metades sincronizadas manualmente: **a struct C
e o array `Tvar` descrevem o mesmo registro e precisam bater byte a byte**.

---

## 1. As duas metades

`db<nome>.h` declara a struct de cada tabela; `db<nome>.c` declara o array `Tvar`
correspondente. A biblioteca calcula os offsets a partir do array `Tvar` e grava
diretamente na struct. Divergência entre os dois não é detectada em compilação:
os campos passam a ser lidos e escritos em posições trocadas.

```c
/* db<nome>.h */
#pragma pack(1)
typedef struct {
    Trec  recid;         /* sempre o primeiro campo, gerado pela biblioteca */
    Tchar cnpj[20];
    Tchar razaoSocial[80];
    Tlong volume30d;
    Ttime criadoEm;
} s_meubanco_tenant;
#pragma pack()
```

```c
/* db<nome>.c — o primeiro elemento {} corresponde ao recid */
Tvar a_meubanco_tenant[] = {{},
    {{0,f_null,Ix|Nn,  Type_char,20,0,  "cnpj",        "CNPJ" }},
    {{0,f_null,Vw,     Type_char,80,0,  "razaoSocial", "Razao social" }},
    {{0,f_null,0,      Type_long,1,2,   "volume30d",   "Volume 30d" }},
    {{0,f_null,0,      Type_time,1,0,   "criadoEm",    "Criado em" }},
};
```

O `#pragma pack(1)` é obrigatório: a biblioteca calcula offsets sem padding.

> **`recid` é sempre `Trec`, nunca `Tint`.** `Trec` é sempre 64 bits — a
> biblioteca trata o primeiro campo como `Tflat_recid_size` bytes
> (`sizeof(Trec)` == 8, ver seção 13) independentemente do tipo declarado na
> struct. Declarar
> `Tint recid` (4 bytes) desalinha **todos os campos seguintes** em 4 bytes —
> silenciosamente, sem erro de compilação nem de abertura do banco. O sintoma
> típico não aparece no próprio campo, e sim adiante: um `Pt` lendo lixo de
> memória e sendo recusado como `Tdb_err_badlink` na gravação, ou pior, um
> campo comum gravando/lendo o valor errado sem qualquer erro. Sempre
> confirme com `-sql "SELECT recid, ..."` (seção 10) depois de escrever a
> struct à mão.

---

## 2. Campos `Pt` e `Lt` sempre andam em par

`Pt` marca a chave estrangeira no filho; `Lt` marca a cabeça da lista no pai.
Nenhum dos dois ocupa espaço no registro: o encadeamento (head/tail no pai,
prev/next no filho) vive em arquivos externos `.lkn` (`{tabela}.{campo}.lkn`),
um por relacionamento, indexados pelo recid. A struct C fica simples — só o
campo com a chave estrangeira aparece no filho, e o `Lt` no pai é puro
metadado de schema (não gera membro na struct):

```c
/* filho */
typedef struct {
    Trec  recid;
    Tint  tenantid;        /* o campo Pt — nada mais depois dele */
    Tchar numero[16];
} s_meubanco_conta;

/* pai */
typedef struct {
    Trec  recid;
    Tchar cnpj[20];        /* o Lt nao aparece aqui: e so metadado de schema */
} s_meubanco_tenant;
```

```c
a_meubanco_conta[] = {{},
    {{0,f_meubanco_tenant,Pt, Type_int,1,0, "tenantid", "Tenant" }},
    {{0,f_null,Ix|Dp,         Type_char,16,0, "numero", "Numero" }},
},
a_meubanco_tenant[] = {{},
    {{0,f_null,Ix|Nn,  Type_char,20,0, "cnpj", "CNPJ" }},
    {{0,f_meubanco_conta,Lt }},
};
```

> **Um `Pt` sem o `Lt` correspondente no pai encerra o processo na abertura do
> banco**, com `Tdb_err_orphanpt` (`Tdb_linkset`). Não é mais um erro silencioso
> que só aparece na primeira gravação — a biblioteca recusa abrir um schema
> assim. Da mesma forma, **dois `Pt` no mesmo filho apontando para o mesmo
> pai** encerra o processo com `Tdb_err_ptdup`: a busca por `Lt` casaria os
> dois com o mesmo campo do pai, misturando as duas listas no mesmo `.lkn`.

A navegação usa o **enum da tabela pai**, não o do campo:

```c
Tflat_readrec(P_meubanco.tenant->f, tenantid);
Tdb_forlist(P_meubanco.conta, f_meubanco_tenant, Tflat_flg_next) {
    /* R_meubanco.conta posicionado em cada filho */
}
```

---

## 3. Enums e macros de índice

O enum de tabelas começa em `f_nsysfiles` (as duas tabelas de sistema `table` e
`field` ocupam as posições 0 e 1):

```c
enum {
    f_meubanco_tenant = f_nsysfiles,
    f_meubanco_conta,
    f_meubanco_maxtables
};
```

O enum de campos acompanha a ordem do array `Tvar` — um campo, uma entrada,
sem exceção. `Lt` também entra, nomeado `f_<banco>_<tabela>_Lt<filho>`, no fim
(mesmo não tendo membro na struct: o enum indexa o array `Tvar`, não a
struct C).

```c
enum {
    f_meubanco_tenant_recid,
    f_meubanco_tenant_cnpj,
    f_meubanco_tenant_razaoSocial,
    f_meubanco_tenant_Ltconta
};
```

Para cada campo `Ix` declare a macro do índice, numerada a partir de 0 na ordem
em que os campos indexados aparecem na tabela:

```c
#define k_meubanco_tenant_cnpj    0
#define k_meubanco_tenant_status  1
```

Essas macros alimentam `Rk_<banco>()` e `Rv_<banco>()` para leitura por chave.

O nome é o do **primeiro campo** da chave. Duas chaves da mesma tabela podem
começar pelo mesmo campo — a própria de `nome` e a composta `(nome,status)` —
e aí o `#define` sairia duplicado. Quem gera o dataset resolve renomeando
**só quem colide**, usando o nome do índice (`k_meubanco_host_host_2`); as
macros que não colidem não mudam.

---

## 4. `Ix`, `Nn`, `Dp`: quando a segunda gravação falha

| Flag | Significado |
|---|---|
| `Ix` | O campo ganha um índice `schiptree` (`<tabela>_<campo>.idx`). |
| `Nn` | Preenchimento obrigatório. |
| `Dp` | **Permite valores repetidos** no índice: o `recid` entra na chave. |
| `Vw` | Campo exibido em listagens e resumos. |
| `Mt` | Campo matriz (`mat > 1`) exibido como vetor na TUI. |
| `Icg(n)` | O campo faz parte da **chave composta** do grupo `n` (1..7). |
| `Icp(n)` | Posição do campo **dentro** da chave composta (0..3). |
| `Ixs` | Além do grupo composto, o campo tem um índice **próprio**. |

`Dp` é a flag que mais gera surpresa. Um campo `Ix` **sem** `Dp` é chave única:
a segunda gravação com o mesmo valor retorna `ERRO` com `Tdb_err_dupkey`
(`dbschip.c`, `Tdb_write`). Use `Ix|Nn` só onde o valor é de fato único (CNPJ,
e-mail, código); use `Ix|Dp` para campos indexados que se repetem por natureza —
número de conta por tenant, código de ação em uma trilha de auditoria, token de
sessão que pode ficar vazio em vários registros.

```c
{{0,f_null,Ix|Nn, Type_char,20,0, "cnpj",  "CNPJ" }},   /* unico */
{{0,f_null,Ix|Dp, Type_char,48,0, "acao",  "Acao" }},   /* repete */
```

`Dp` custa `sizeof(Trec)` = **8 bytes por entrada de índice** (`Tkey_setup`
soma `Tflat_recid_size` ao tamanho da chave, e a árvore é aberta com
`Tschiptree_flg_duplicate`, que fica gravado no cabeçalho do `.idx`). Não é um
botão de desempenho: sem `Dp` onde há repetição, a segunda gravação **falha**.

### Chave composta: `Icg`, `Icp` e `Ixs`

Campos `Ix` que compartilham o mesmo grupo formam **uma** chave, concatenada:

```c
a_meubanco_hist[] = {{},
    {{0,f_null,Ix|Nn|Icg(1),         Type_ulong,1,0, "itemid", "Item"  }},
    {{0,f_null,Ix|Nn|Icg(1)|Icp(1),  Type_int,  1,0, "clock",  "Clock" }},
    {{0,f_null,Ix|Nn|Icg(1)|Icp(2),  Type_int,  1,0, "ns",     "Ns"    }},
};
```

Três campos, **uma** chave de 16 bytes — não três chaves de coluna única. O
`dup` do grupo sai do flag do **primeiro** campo: um `Dp` sobrando na primeira
coluna torna a chave inteira duplicável e ainda paga os 8 bytes do `recid`.

`Icp` é a posição **declarada**, e é ela que decide quem lidera a chave —
portanto quais buscas por prefixo o índice atende. São 2 bits: posições 0..3.
Sem `Icp` a ordem é a ordem dos campos no dataset.

`Ixs` devolve a um campo do grupo o índice de coluna única que ele perderia
(um campo pertence a UMA chave). O índice próprio de um campo com `Ixs` aceita
duplicatas por definição: se fosse único, o composto seria redundante.

---

## 5. Tipos: o que o `Tvar` diz e o que a struct guarda

A tupla depois das flags é `Type_*, tamanho, decimais`.

| `Type_*` | Tipo C na struct | Observação |
|---|---|---|
| `Type_char` | `Tchar campo[N]` | `N` é o tamanho **com** o terminador. `Type_char,20,0` guarda 19 caracteres. |
| `Type_string` | `Tchar campo[N]` | Variável; converta com `Tchar_fromstring()` / `Tstring_fromchar()`. |
| `Type_short` | `Tshort` | `Type_short,1,0` |
| `Type_int` | `Tint` | `Type_int,1,0` |
| `Type_long` | `Tlong` | O terceiro número são casas decimais: `Type_long,1,2` é valor monetário em centavos. |
| `Type_bool` | `Tbool` | `True` / `False` |
| `Type_date` | `Tdate` | `YYYYMMDD` |
| `Type_time` | `Ttime` | `YYYYMMDDHHMMSS` — **não é epoch Unix**, veja a seção 6. |

Dimensionar `Type_char` sem contar o `\0` é uma falha silenciosa: o valor é
truncado na gravação, e comparações posteriores contra o valor íntegro nunca
casam. Um hash SHA-256 em hexadecimal ocupa 64 caracteres e precisa de
`Type_char,65,0` no mínimo.

---

## 6. `Ttime` é `YYYYMMDDHHMMSS`, não `time_t`

Esta é a diferença que mais custa tempo. `Ttime` é um `Tlong` com a data e a
hora empacotadas em decimal — `20260726143022` são 26/07/2026 14:30:22 — e
**não** os segundos desde 1970.

Atribuir `time(0)` a um campo `Type_time` compila sem aviso, grava, e produz
datas absurdas na formatação e na TUI. Pior: comparações entre dois campos
gravados assim continuam funcionando (ambos em epoch), então o erro passa
despercebido até alguém olhar o valor formatado.

```c
#include <dbtime.h>

R_meubanco.tenant->criadoEm = Ttime_now();          /* certo */
R_meubanco.tenant->criadoEm = time(0);              /* errado: grava lixo */
```

Como o formato é monotônico, comparações de prazo continuam sendo comparações
numéricas diretas:

```c
if(R_meubanco.sessao->expiraEm < Ttime_now()) { /* expirada */ }
```

Para aritmética de prazo, converta para epoch e volte:

```c
static time_t ttime2unix(Ttime ts) {
    struct tm tm; Tint a, m, d, h, mi, s;
    if(ts <= 0) return 0;
    Ttime_components(ts, &a, &m, &d, &h, &mi, &s);
    memset(&tm, 0, sizeof(tm));
    tm.tm_year = a - 1900; tm.tm_mon = m - 1; tm.tm_mday = d;
    tm.tm_hour = h; tm.tm_min = mi; tm.tm_sec = s; tm.tm_isdst = -1;
    return mktime(&tm);
}

static Ttime unix2ttime(time_t t) {
    struct tm tm;
    if(t <= 0) return 0;
    localtime_r(&t, &tm);
    return Ttime_make(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                      tm.tm_hour, tm.tm_min, tm.tm_sec);
}

/* daqui a 8 horas */
R_meubanco.sessao->expiraEm = unix2ttime(time(0) + 8 * 3600);
```

Funções úteis em `dbtime.h`: `Ttime_now()`, `Ttime_today()`, `Ttime_make()`,
`Ttime_components()`, `Ttime_2date()`, `Ttime_diff()`, `Ttime_parse()`,
`Ttime_format()`. Para ISO 8601, monte a partir de `Ttime_components()`.

---

## 7. `Tfile_initrec()` preenche campos de tempo com o instante corrente

`Tfile_initrec()` copia a imagem de defaults sobre o registro, e nessa imagem os
campos `Type_time` valem "agora". Para campos de data de criação isso é o que se
quer; para prazos, bloqueios e expirações **não é**:

```c
Tfile_initrec(P_meubanco.usuario, Ok);
R_meubanco.usuario->criadoEm = Ttime_now();
R_meubanco.usuario->bloqueadoAte = 0;   /* senao nasce bloqueado ate agora */
R_meubanco.usuario->tokenExp     = 0;
```

Um registro recém-criado com `bloqueadoAte` no default faz `bloqueadoAte >
Ttime_now()` ser verdadeiro durante o mesmo segundo da criação — uma falha
intermitente que só aparece sob carga ou em testes rápidos. Zere explicitamente
todo campo de tempo cuja semântica seja "ainda não aconteceu".

---

## 8. Abrir o banco: `Tdb_open`, `Tdb_new` e `Tdb_flg_create`

`Tdb_flg_create` **não** significa "crie se não existir". Ele reseta o banco,
recria os arquivos e **encerra o processo com `exit(0)`** ao final de
`Tdb_cmd()`. É uma flag de ferramenta de linha de comando, não de aplicação.

Um servidor que abre o banco com `Tdb_flg_create` cria as tabelas vazias e sai
silenciosamente, sem log e com status 0.

Para criar sem encerrar, use `Tdb_new()`, que é o que o próprio caminho de
`Tdb_flg_create` chama internamente:

```c
Tchar path[PATH_MAX];

snprintf(path, sizeof(path), "%s/%s/sets/table", _DbRootDir, "meubanco");
if(access(path, W_OK))
    db = Tdb_new("meubanco", NULL, Tdb_flg_init, F_meubanco, N_meubanco, NULL);
else
    db = Tdb_open("meubanco", argv, Tdb_flg_init | Tdb_flg_hash,
                  F_meubanco, N_meubanco, NULL);
```

Os dados ficam em `<_DbRootDir>/<banco>/data/` e os metadados em
`<_DbRootDir>/<banco>/sets/`, com `_DbRootDir` valendo `/var/lib/schipmyserver` por padrão.

### `argv` e o risco de `exit(0)` inesperado

`Tdb_open()` **não** interpreta `argv`: ele apenas guarda o ponteiro em
`db->argv`. Quem interpreta é `Tdb_opts(db, argv)`, implementado na ferramenta
`dbschip-admin` (`lib/libschip/dbschip-admin.c`) — **não** na `libschip`. Só a opção `-o` define `db->strcmd`, e é
`strcmd` que faz `Tdb_cmd()` executar um comando e sair.

Portanto, numa aplicação que só linka a `libschip`, passar `argv` para
`Tdb_open()` é inofensivo — nada será interpretado, e chamar `Tdb_opts()`
diretamente nem compila: `dbschip.h` não declara essas rotinas. O risco de `exit(0)` inesperado
existe apenas em programas que implementam essas rotinas: aí um `argv` contendo
`-o` faz o processo executar o comando e encerrar. O `argv` de um serviço
iniciado pelo inetd (apenas `argv[0]`) é seguro nos dois casos.

---

## 9. Hash de estrutura: `Tdb_flg_hash` e a evolução do schema

O último campo de `Tfdata` é o hash SHA-256 da estrutura do banco. Na abertura,
a biblioteca recalcula o hash a partir dos metadados em disco e compara. **Se
divergir e `Tdb_flg_hash` não estiver ligada, o processo termina com
`exit(ERRO)`** — em um serviço servido por inetd isso aparece como conexão
fechada sem resposta.

Fluxo de trabalho ao evoluir o schema:

1. abra com `Tdb_flg_hash` durante o desenvolvimento, para que a divergência
   vire apenas um registro de erro;
2. depois de alterar o dataset, recrie o banco (o layout dos registros mudou);
3. leia o novo hash e fixe-o na constante usada em `Tfdata`;
4. recompile.

Um modo utilitário de duas linhas na própria aplicação resolve o passo 3:

```c
if(argc > 1 && strcmp(argv[1], "-schema-hash") == 0) {
    Tchar buf[PATH_MAX];
    if(abrir_banco() == NULL) return 1;
    printf("%s\n", Tdb_gethash(db, buf));
    return 0;
}
```

> Alterar tamanho de campo, tipo, ordem ou flags muda o layout físico. Não há
> migração automática: recrie o banco ou use `-o migrate`.

---

## 10. Inspecionar o que foi realmente gravado

Ao escrever um dataset à mão, o modo mais rápido de confirmar que a struct e o
array `Tvar` estão alinhados é ler os dados de volta pelo SQL embutido, que
percorre os metadados em vez da struct:

```c
if(argc > 2 && strcmp(argv[1], "-sql") == 0) {
    Tsql_result *r = Tsql_exec(db, argv[2]);
    if(r && r->ok) { printf("%s\n", Tsql_json(r)); Tsql_free(r); }
    return 0;
}
```

```bash
$ meuapp -sql "SELECT recid, cnpj, razaoSocial, criadoEm FROM tenant LIMIT 3"
```

Campos trocados, datas absurdas e strings truncadas aparecem imediatamente. Vale
como primeiro teste depois de qualquer mudança no dataset.

### Gerar o dataset a partir de um banco existente

```bash
$ SCHIP_DBROOT=/var/lib/schipmyserver dbschip-admin -d meubanco -o dataset
```

Sai `/tmp/db<nome>.c` e `/tmp/db<nome>.h`. A geração é **fiel**: tipo da tabela
(inclusive `Nullmap`, `Raw` e `I8` para capacidade de 64 bits), todos os flags de campo (`Icg`, `Icp`, `Ixs`,
`Mt`, `I8`), o catálogo de índices adicionais e os `DEFAULT`. Tabelas e campos configurados
no padrão compacto de 32 bits (`schip32`) omitem a flag `I8`, gerando código limpo.
Compilar o arquivo gerado e chamar `Tdb_new()` reproduz o mesmo conjunto de chaves, tamanhos de nó
e os mesmos defaults do banco de origem.

> **Até 2026-08-18 não era.** `Tflg_index()`/`Tflg_type()` não conheciam
> `Icg`/`Icp`/`Ixs`/`Mt`/`Nullmap`/`Raw`/`I8`, e o `s_index` e os defaults não eram
> emitidos. Uma PK composta `(itemid,clock,ns)` saía como três chaves únicas de
> coluna única, e o banco recriado recusava a segunda linha do mesmo `itemid`
> com `Tdb_err_dupkey`. Datasets gerados antes dessa data devem ser
> **regerados**, não corrigidos à mão.

---

## 10b. `DEFAULT` da coluna: `.d` e `.dnull`

O valor default de uma coluna vai no dataset **como texto**, num membro do
`Tvar` fora das chaves do `s_field`:

```c
a_meubanco_item[] = {{},
    {{0,f_null,Ix|Nn, Type_ulong,1,0, "itemid","Item"   }},
    {{0,f_null,Nn,    Type_int,  1,0, "status","Status" },  .d = "3" },
    {{0,f_null,Nn,    Type_val, 10,4, "saldo", "Saldo"  },  .d = "1.5000" },
    {{0,f_null,0,     Type_char,65,0, "descr", "Descr"  },  .dnull = 1 },
};
```

| | Significado |
|---|---|
| `.d = "texto"` | `DEFAULT <texto>` |
| `.dnull = 1` | `DEFAULT NULL` — acende o bit da coluna no bitmap |
| nenhum dos dois | coluna **sem** default declarado |

`.dnull` não é `.d = ""`: o primeiro liga o bit de NULL, o segundo grava string
vazia com o bit apagado.

O texto é aplicado **uma vez**, na criação (`Tdb_new` → `Tfile_default_apply`),
pelo mesmo `Tvar_fromchar(..., Tvar_flg_def)` que o import de SQL usa; depois
disso o default vive na imagem `.def` da tabela. Texto e não valor binário de
propósito: `Type_val` é inteiro escalado por `dec` — `DECIMAL(10,4) DEFAULT
'1.5'` grava `15000` —, e escrever o literal na mão significaria um segundo
codificador para divergir do primeiro.

Só é emitido o que **difere do valor natural do tipo**. `DEFAULT '0'` num
inteiro e `DEFAULT ''` num char não aparecem: dariam o mesmo resultado.

---

## 10c. Chaves que não vivem nos flags: `.indexes`

Índice criado por `CREATE INDEX` em runtime mora no catálogo `s_index`, não nos
flags dos campos. No dataset ele vira um array estático amarrado à `Tfile`:

```c
s_index i_meubanco_host[] = {
    { 0,f_meubanco_host,1,2,
      { f_meubanco_host_nome, f_meubanco_host_status }, { 0,0 }, "host_2" },
};

Tfile N_meubanco[] = {
    { a_meubanco_host, { 0,0,Flat|Nullmap, nfields(a_meubanco_host),
                         "host","Hosts" },
      .indexes = i_meubanco_host, .nindexes = nfields(i_meubanco_host) },
    { NULL },
};
```

Os campos são referenciados pela **posição** (o enum `f_<banco>_<tabela>_<campo>`
serve exatamente para isso) e `prefix[]` limita quantos bytes de cada coluna
entram na chave (0 = a coluna inteira).

`Tdb_new()` grava essas entradas no catálogo `index` do banco novo — sem isso o
banco funcionaria pelo dataset compilado, mas quem o reabrisse pelo catálogo (o
`schipmyserverd`, o próprio `dbschip-admin`) montaria menos chaves.

---

## 10d. O que fica fora do catálogo de campos: PRIMARY KEY e FOREIGN KEY

Duas declarações não cabem em `s_field` nem em `s_index`, e por isso precisam
de espaço próprio no dataset. Sem elas o banco recriado tinha as colunas e as
chaves certas, mas **não** as restrições que o usuário declarou.

**`.primary_key`** diz qual chave é a PRIMARY: positivo aponta para a
`pkeys[]` nativa (base 1), negativo para `indexes` (`-1` = `indexes[0]`), `0` =
sem PRIMARY. Vive no arquivo `.def` (cabeçalho `SDF3`), não no catálogo de
campos. Omiti-lo não perdia a unicidade — a chave continuava única — mas
rebaixava a PRIMARY a chave comum aos olhos de todo cliente SQL:

```c
Tfile N_meubanco[] = {
    { a_meubanco_host, { 0,0,Flat|Nullmap, nfields(a_meubanco_host),
                         "host","Hosts" }, .primary_key = 1 },
    { NULL },
};
```

**As FOREIGN KEY** moram no catálogo `<banco>/sets/fkey`, e o dataset as
descreve num vetor `s_fkey` apontado pelo último campo de `Tfdata`. As colunas
vão como o catálogo as guarda (com crase); `ondel`/`onupd` são a ação sem o
`ON DELETE`/`ON UPDATE`, ou `""` quando não há:

```c
s_fkey K_meubanco[] = {
    { "item","c_item_1","`hostid`","host","`hostid`","CASCADE","" },
    { NULL },
};

Tfdata F_meubanco[1] = {
    { (Tfile **) &P_meubanco, (Tvoid **) &R_meubanco, (Tvoid **) &D_meubanco,
      (Tvoid **) &O_meubanco, (Tvoid **) &T_meubanco, "<hash>", K_meubanco },
};
```

`Tdb_new()` grava o vetor com `Tdb_fkeys_apply()` no fim da criação. O campo é
o **último** da `Tfdata` de propósito: dataset antigo, gerado antes dele,
continua compilando e deixa `fk` em NULL — nenhuma FK a aplicar, exatamente o
comportamento de antes.

Desde 21/09/2026, depois de gravar esse catálogo, `Tdb_new()` também constrói
as listas de FKs elegíveis no formato agrupado v3. O dataset preserva as
declarações (`s_fkey`) e os índices (`s_index`), sem gravar caminhos, números
de slots ou recids físicos do banco exportado. Cada lado usa slots fixos de
16 bytes em até dois arquivos por tabela, sem `.ready`. Consulte
[FOREIGN_KEYS.md](649246aa-FOREIGN_KEYS.md) para elegibilidade, layout e migração.

Verificação de 21/09/2026: `dbschip-admin -o dataset`, compilação dos arquivos
gerados, criação de banco novo e reabertura pelo catálogo passaram em 24
verificações: 10 FKs ativas, índice único, índice composto com ordem de campos
preservada, tamanhos das structs nativas, JOIN e cascatas.

---

## 11. Lições confirmadas em uma aplicação real

O dataset do Ereisma foi mantido manualmente e usado em produção com processo
por conexão. As seguintes regras deixaram de ser apenas convenções e devem ser
tratadas como requisitos práticos:

### O schema C é código executável

`db<nome>.h` e `db<nome>.c` não são apenas documentação. O primeiro define o
layout que a aplicação acessa e o segundo define os offsets e metadados que o
SchipDB grava. Uma alteração em apenas um lado pode compilar e corromper os
campos silenciosamente. A revisão deve comparar ordem, tamanho, tipo, flags e
campos auxiliares de relacionamento.

### Relacionamento precisa de uma conferência

Para cada `Pt`, confira que existe um `Lt` correspondente na tabela pai — a
própria abertura do banco já recusa (`Tdb_err_orphanpt`/`Tdb_err_ptdup`) um
`Pt` órfão ou dois `Pt` do mesmo filho para o mesmo pai, então esses dois erros
não escapam mais para a primeira gravação. O que ainda vale conferir na
revisão é o enum usado por `Tdb_forlist`: ele é o enum da tabela pai, não o
do campo.

### Defaults de tempo são perigosos

`Tfile_initrec()` inicializa campos `Type_time` com o instante atual. Isso é
útil para `criadoEm`, mas errado para `expiraEm`, `fechadoEm`, `decididoEm` ou
qualquer campo que signifique "ainda não ocorreu". Zere esses campos
explicitamente antes de `Tdb_write()`.

### Hash não substitui migração

`Tdb_flg_hash` evita que uma divergência encerre o processo, mas não converte
registros antigos. Mudança estrutural exige plano de migração, backup e
validação por SQL; recriar o banco é a opção segura quando os dados são
demonstrativos.

### Índice é regra de integridade

`Ix` sem `Dp` rejeita duplicatas. Isso é adequado para e-mail, CNPJ, código e
E2E, mas não para tokens vazios, eventos repetidos ou registros por cliente.
Escolher a flag errada transforma uma regra de negócio em erro de baixo nível.

### Transação e tabelas com `Pt`/`Lt`

Os locks protegem registro, índices, lista de deletados e links durante uma
operação `Tdb_write`, `Tdb_rewrite` ou `Tdb_delete`. Acima deles,
`Tdb_begin`/`Tdb_commit`/`Tdb_rollback` agrupam várias escritas numa transação
única, com desfazer por imagem-anterior.

Tabelas com `Pt`/`Lt` podem participar da transação. A primeira alteração de
cada ponteiro `.lkn` guarda uma imagem anterior em memória; no rollback ela é
restaurada junto dos registros. Portanto um lançamento pode atualizar razão,
resumo diário e listas de extrato no mesmo `BEGIN`/`COMMIT`.

Isso não substitui durabilidade após queda: a imagem anterior é de memória.
Para valores financeiros, use a lista como índice de leitura do razão e
planeje WAL ou reconstrução após interrupção do processo.

### Validação recomendada após qualquer mudança

Compile o dataset, abra/recrie uma cópia do banco, rode `-schema-hash`, execute
consultas `-sql` cobrindo índices e relações, e só então publique. Em serviço
inetd, valide também uma requisição HTTP real: uma falha de hash sem
`Tdb_flg_hash` aparece apenas como conexão encerrada.

## 12. Lista de verificação

Ao acrescentar uma tabela ou um campo:

- [ ] struct e array `Tvar` na mesma ordem, com `#pragma pack(1)`
- [ ] primeiro campo de toda struct é `Trec recid` — nunca `Tint` (seção 1)
- [ ] todo `Pt` tem o `Lt` correspondente na tabela pai (a abertura recusa se
      não tiver — `Tdb_err_orphanpt`/`Tdb_err_ptdup`)
- [ ] enum de campos com os `_Lt<filho>` (o `Lt` não tem membro na struct, mas
      tem entrada no enum)
- [ ] macro `k_<banco>_<tabela>_<campo>` para cada campo `Ix`
- [ ] `Ix` sem `Dp` só onde o valor é realmente único
- [ ] `Type_char,N` com `N` incluindo o `\0`
- [ ] campos `Type_time` recebendo `Ttime_now()`, nunca `time(0)`
- [ ] prazos e expirações zerados depois de `Tfile_initrec()`
- [ ] banco recriado ou migrado com backup e hash de estrutura atualizado
- [ ] `dbschip-admin -d <banco> -o dataset -hash` conferido contra o dataset compilado
      (ver [MANUTENCAO.md](8d88420f-MANUTENCAO.md))
- [ ] `-sql "SELECT ..."` confirmando os valores gravados
- [ ] registro da tabela com pelo menos 32 bytes (4 slots de `Trec`) — abaixo
      disso a biblioteca completa com padding e avisa no log (seção 13)

---

## 13. Tamanho mínimo de registro: a free-list de deletados

Tabelas `Flat`/`Indexed` reservam, dentro de todo registro livre, 4 slots de
`Tflat_recid_size` (`sizeof(Trec)` — sempre 8 bytes, `Trec` é 64 bits) para a
lista encadeada de deletados. Isso impõe um **piso de 32 bytes** para o
registro inteiro (recid incluído; `Pt`/`Lt` não contam, pois não ocupam
espaço).

Uma tabela cujos campos somam menos que isso não é mais recusada na abertura:
a biblioteca completa o restante com padding no final do registro — bytes que
nenhum campo lê nem escreve — e grava um aviso no log (`Tdb_openfile`,
`"registro de N bytes menor que o piso de 32 ... completando com padding"`).
O banco abre normalmente, mas todo registro dessa tabela carrega bytes mortos
em disco.

Prefira dimensionar a tabela para não depender do padding: acrescente um campo
que faça sentido no domínio (um status, uma observação) ou aumente o tamanho
de um campo existente, em vez de deixar a biblioteca completar por conta
própria. É fácil esbarrar nesse piso em tabelas "finas" — poucos campos
pequenos e nenhuma string — como um detalhe de pedido ou um evento de log.

---

## Quando o layout ja divergiu

`dbschip-admin -d <banco> -o dataset -hash` regenera o dataset a partir dos metadados
em disco — o layout que a biblioteca realmente usa. Comparar o resultado com o
dataset compilado mostra em segundos se a struct e o array `Tvar` descrevem o
mesmo registro. O roteiro completo de diagnostico e reparo esta em
[MANUTENCAO.md](8d88420f-MANUTENCAO.md).

## Veja também

- [GETTING_STARTED.md](c81a0a20-GETTING_STARTED.md) — primeiro programa em C
- [API_RAPIDA.md](80831d44-API_RAPIDA.md) — referência de funções, tipos e flags
- [LINKS_E_BLOBS.md](c4dfeb21-LINKS_E_BLOBS.md) — `Pt`, `Lt`, `Tdb_forlist` e blobs
- [ARQUIVOS_E_INDICES.md](f7aa0bcb-ARQUIVOS_E_INDICES.md) — flat-file, mmap e índices

---

### Propriedade Intelectual e Contato

**libschip** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*
