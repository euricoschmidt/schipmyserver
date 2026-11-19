/*
 * include
 *
 * Copyright (c) 1988 Eurico Schmidt <euricoalvesschmidt@gmail.com>
 * All rights reserved.
 *
 * PROPRIETARY AND CONFIDENTIAL:
 * This software and associated documentation are the proprietary property of
 * Eurico Schmidt. Unauthorized copying, reverse engineering, decompilation,
 * distribution, or public display of this file or compiled binaries, via any
 * medium, is strictly prohibited without prior written permission.
 *
 * Provided under the terms of the Evaluation & Commercial License.
 * See LICENSE in the repository root for details.
 */

/*
 * dbsql.h - Declaracoes do Parser SQL para SchipDB v4.0
 *
 * Incluido automaticamente via dblib.h
 * Nao incluir diretamente - use #include <dblib.h>
 */
#include <stddef.h>

#ifndef dbsql_h
#define dbsql_h 1

/* =========================================================
 * SECAO 1 - TOKENS
 * ========================================================= */
typedef enum {
    TK_SELECT, TK_FROM,  TK_WHERE, TK_AND, TK_OR,
    TK_INSERT, TK_INTO,  TK_VALUES,
    TK_UPDATE, TK_SET,
    TK_DELETE,
    TK_GROUP,  TK_BY,    TK_HAVING,
    TK_ORDER,  TK_LIMIT,
    TK_SHOW,   TK_TABLES, TK_DESCRIBE, TK_DDL, TK_LINK,
    TK_EQ, TK_NE, TK_LT, TK_GT, TK_LE, TK_GE,
    TK_BETWEEN, TK_LIKE, TK_REGEXP, TK_IN, TK_NOT, TK_NULL, TK_IS,
    TK_ASC, TK_DESC,
    TK_PLUS, TK_MINUS, TK_MUL, TK_DIV,
    TK_COUNT, TK_SUM, TK_AVG, TK_MIN, TK_MAX,
    TK_COMMA, TK_DOT, TK_STAR, TK_LPAREN, TK_RPAREN, TK_SEMI,
    TK_IDENT, TK_STRING, TK_NUMBER,
    TK_EOF, TK_ERROR,
    /*
     * DDL — acrescentados no FIM do enum DE PROPOSITO. Inserir no meio
     * deslocaria o valor de TK_EOF/TK_ERROR e de tudo depois, e Tsql_plan.op
     * (um Tsql_token) e' visivel neste header publico: um binario ja'
     * compilado contra a versao antiga passaria a comparar valores trocados.
     * Sempre acrescente no fim.
     */
    TK_CREATE, TK_TABLE, TK_INDEX, TK_UNIQUE, TK_ALTER, TK_ADD,
    TK_CONSTRAINT, TK_FOREIGN, TK_KEY, TK_PRIMARY, TK_REFERENCES,
    TK_ON, TK_CASCADE, TK_DEFAULT, TK_ENGINE,
    TK_HEX,         /* literal 0x... — blob/binario, distinto de TK_NUMBER */
    /* JOIN — tambem no fim, pelo mesmo motivo dos tokens de DDL. */
    TK_JOIN, TK_INNER, TK_LEFT, TK_OUTER, TK_AS,
    TK_OFFSET, TK_DISTINCT, TK_UNION, TK_ALL,
    /* Acrescentado no FIM: mexer na ordem desloca valores ja' em uso. */
    TK_FOR,
    /* Expressoes -- tambem no fim, pelo mesmo motivo. */
    TK_CASE, TK_WHEN, TK_THEN, TK_ELSE, TK_END, TK_MOD,
    /* Juncoes -- idem. */
    TK_RIGHT, TK_CROSS, TK_USING,
    /* Agregado textual; sempre acrescentar tokens no fim. */
    TK_GROUP_CONCAT, TK_REPLACE, TK_DUPLICATE, TK_EXISTS,
    TK_TRUNCATE, TK_DROP, TK_COLUMN,
    /* Separador de conta SQL (`usuario`@`host`), sempre no fim. */
    TK_AT,
    /* Modificador de LIKE, sempre no fim para preservar valores publicos. */
    TK_ESCAPE,
    /* Operador bit a bit, acrescentado no fim para manter ABI dos tokens. */
    TK_BITAND,
    /* Operador MySQL de divisao inteira, sempre no fim para manter ABI. */
    TK_DIVINT,
    /* PostgreSQL DML: INSERT/UPDATE/DELETE ... RETURNING. Sempre no fim. */
    TK_RETURNING,
    /* PostgreSQL: cast explicito `expressao::tipo`; sempre no fim por ABI. */
    TK_CAST,
    /* Plano de consulta MySQL/PostgreSQL; sempre no fim por ABI. */
    TK_EXPLAIN,
    /*
     * `||` do PostgreSQL (concatenacao). NAO existe no dialeto MySQL, onde o
     * lexer devolve TK_OR para a mesma grafia -- a decisao e' do lexer, pelo
     * dialeto da conexao. Sempre no fim, por ABI.
     */
    TK_CONCAT,
    /*
     * `ILIKE` do PostgreSQL: comparacao que IGNORA CAIXA, sempre.
     *
     * Token proprio, e nao apelido de TK_LIKE, porque os dois passaram a
     * diferir: no dialeto PostgreSQL `LIKE` e' SENSIVEL a caixa e so' `ILIKE`
     * nao e'. No dialeto MySQL os dois ignoram, que e' o comportamento da
     * colacao padrao de la'. Sempre no fim, por ABI.
     */
    TK_ILIKE,
    /*
     * Operadores de expressao regular do PostgreSQL. `~` reaproveita
     * TK_REGEXP -- e' o mesmo que `REGEXP`/`RLIKE`. `~*` ignora a caixa; as
     * formas negadas viram o operador positivo com `is_not`, e por isso so'
     * existem como token, nunca como `w->op`. Sempre no fim, por ABI.
     */
    TK_IREGEXP, TK_NEGREGEXP, TK_NIREGEXP,
    /* Operadores de conjunto do padrao SQL. Sempre no fim, por ABI. */
    TK_EXCEPT, TK_INTERSECT, TK_NULLSAFE, TK_JSON_GET, TK_JSON_TEXT,
    TK_CONTAINS, TK_CONTAINED, TK_OVERLAP, TK_NATURAL, TK_FULL,
    /* `:=` do MySQL: atribuicao que TAMBEM e' expressao (`@n := @n + 1`
     * dentro de um SET/SELECT, nao so' como comando). Sempre no fim, por ABI. */
    TK_ASSIGN
} Tsql_token;

/* =========================================================
 * SECAO 2 - LIMITES
 * ========================================================= */
#define SQL_MAX_COLS   192
#define SQL_MAX_WHERE  32
#define SQL_MAX_WEXPR  96
#define SQL_MAX_VALS   1024
#define SQL_MAX_ORDER  32    /* colunas no ORDER BY */
#define SQL_MAX_JOIN   16    /* tabelas ALEM da primeira */
#define SQL_MAX_TOKLEN 256
#define SQL_MAX_ERRMSG 512
#define SQL_MAX_ROWBUF 65536
/*
 * Tamanho INICIAL do buffer de JSON, nao o maximo -- sql_append() dobra
 * quando falta.
 *
 * Comecava nos 65536 e era um calloc de 64 KB POR CONSULTA, mesmo no modo
 * callback, em que so' o cabecalho e o rodape passam por ali. Aparecia no
 * perfil como memset.
 */
#define SQL_ROWBUF_INI 1024
#define SQL_MAX_NOS    1024  /* nos por plano (todas as expressoes juntas) */
#define SQL_MAX_ARGS   32    /* argumentos de funcao */
#define SQL_MAX_TXT    256   /* texto dentro de um valor de expressao */
#define SQL_MAX_AGGN   32    /* agregacoes dentro de expressoes, por consulta */

/* =========================================================
 * SECAO 3 - ESTRUTURAS
 * ========================================================= */

/*
 * Tsql_expr - expressao aritmetica simples
 * campo [+|-|*|/] campo|numero
 * Respeita casas decimais (dec) dos campos envolvidos
 */
typedef struct Tsql_expr {
    Tchar      field[SCHIP_NAME_SIZE];    /* campo esquerdo              */
    Tvar      *v;            /* Tvar esquerdo resolvido     */
    Tsql_token op;           /* TK_PLUS/MINUS/MUL/DIV/EOF  */
    Tchar      rfield[SCHIP_NAME_SIZE];   /* campo direito               */
    Tvar      *rv;           /* Tvar direito resolvido      */
    Tchar      rval[SCHIP_NAME_SIZE];     /* valor literal direito       */
    Tbool      rval_is_num;  /* lado direito e numero?      */
} Tsql_expr;

/* =========================================================
 * EXPRESSOES
 *
 * Ate' aqui a engine so' tinha `Tsql_expr`: UM operador com a coluna a'
 * esquerda e literal ou coluna a' direita. Nao dava para `a*2+1`, funcao,
 * `CASE`, nem literal solto no SELECT.
 *
 * Agora ha' uma arvore de verdade. Os nos vivem num POOL dentro do plano e se
 * referenciam por indice, nao por ponteiro: assim o plano continua sendo uma
 * struct copiavel, sem alocacao para liberar e sem risco de vazar num caminho
 * de erro -- e o plano ja' nasce e morre na pilha de Tsql_exec.
 * ========================================================= */

/** Tipo de um valor em tempo de avaliacao. */
typedef enum {
    SQLV_NULO = 0, SQLV_INT, SQLV_UINT, SQLV_DEC, SQLV_DBL, SQLV_TXT, SQLV_LONGTXT, SQLV_TIME,
    SQLV_INTERVAL, SQLV_TIMESTAMP, SQLV_DEC128
} Tsql_vtipo;

/** Um valor calculado. */
/* SQLV_DEC128 stores the low 64 bits in i, the high 64 bits in u, and its
 * decimal scale in dec. Existing fields and enum values retain their ABI. */
typedef struct {
    Tsql_vtipo tipo;
    Tlong      i;      /* SQLV_INTERVAL: microssegundos (parte de tempo); SQLV_TIMESTAMP: microssegundos desde o epoch Unix (UTC) */
    Tulong     u;
    Tint       dec;    /* escala de SQLV_DEC: valor real = i / 10^dec; SQLV_INTERVAL: meses; SQLV_TIMESTAMP: `.f.dec` da coluna (precisao+marcador TZ, ver TVAR_TIMESTAMP_TZ) */
    Tdouble    d;       /* SQLV_INTERVAL: dias (inteiro exato em double, nunca perde precisao) */
    union {
        Tchar s[SQL_MAX_TXT];
        const Tchar *text; /* SQLV_LONGTXT: memoria da execucao SQL */
    };
} Tsql_val;

/** Especie de no' da arvore. */
typedef enum {
    SQLN_LIT = 0,   /* literal                        */
    SQLN_COL,       /* coluna                         */
    SQLN_UN,        /* operador unario (-x, NOT x)    */
    SQLN_BIN,       /* operador binario               */
    SQLN_FUNC,      /* chamada de funcao              */
    SQLN_CASE,      /* CASE WHEN ... THEN ... ELSE    */
    SQLN_AGG,       /* agregacao (COUNT/SUM/...)      */
    SQLN_SUB,       /* EXISTS (SELECT ...)            */
    /*
     * Chamada de FUNCAO DE USUARIO. No FIM do enum de proposito: os valores
     * anteriores viajam em `Tsql_no.esp`, que e' publico, e inserir no meio
     * trocaria o significado dos nos de um binario ja' compilado.
     *
     * O nome da rotina fica em `campo`, e nao um indice na tabela: o plano e'
     * CACHEADO e a rotina pode ter sido removida no meio, entao resolver pelo
     * NOME na avaliacao e' o que nunca deixa um ponteiro velho para tras.
     */
    SQLN_ROUTINE
} Tsql_nesp;

/**
 * Um no'. `arg` sao indices no pool do plano; -1 e' ausencia.
 *
 * `CASE` guarda os pares em `arg`: [0]=cond1, [1]=res1, [2]=cond2, ... e
 * `senao` o ELSE. E' o mesmo vetor das funcoes, sem struct extra.
 */
typedef struct {
    Tuchar     esp;              /* Tsql_nesp                      */
    Tsql_token op;               /* SQLN_UN/SQLN_BIN/SQLN_AGG      */
    Tsql_val   lit;              /* SQLN_LIT                       */
    Tchar      tab[SCHIP_NAME_SIZE], campo[SCHIP_NAME_SIZE];   /* SQLN_COL, antes de resolver */
    Tvar      *v;                /* SQLN_COL, depois de resolver   */
    /*
     * SQLN_FUNC: indice na tabela de funcoes.
     * SQLN_AGG:  slot no acumulador (Tsql_agg.asum e companhia).
     */
    Tshort     fn;
    Tshort     arg[SQL_MAX_ARGS];
    Tshort     nargs;
    Tshort     senao;            /* SQLN_CASE: ramo ELSE, ou -1    */
    Tchar     *sub;              /* SQLN_SUB: texto da subconsulta */
    Tchar      like_escape;      /* SQLN_BIN/TK_LIKE: ESCAPE explicito */
    Tchar      result_dec;       /* frozen scalar declaration */
    Tint       result_size;
} Tsql_no;

/*
 * Uma tabela juntada. `lv` e' a coluna do lado JA' ligado (uma tabela
 * anterior na cadeia) e `rv` a coluna desta -- e' `lv` que alimenta a busca
 * indexada em `f`.
 */
typedef struct {
    Tchar      name[SCHIP_NAME_SIZE], alias[SCHIP_NAME_SIZE];
    /* Schema/banco escrito antes da tabela (schema.tabela).  O motor tem
     * um banco por conexao; o resolvedor valida que este nome e' o corrente. */
    Tchar      schema[SCHIP_NAME_SIZE];
    Tchar      on_ltab[SCHIP_NAME_SIZE], on_lfld[SCHIP_NAME_SIZE],
               on_rtab[SCHIP_NAME_SIZE], on_rfld[SCHIP_NAME_SIZE];
    Tfile     *f;
    Tvar      *lv, *rv;
    Tbool      outer;            /* LEFT JOIN */
    Tbool      cruzada;          /* CROSS JOIN: sem condicao, produto */
    Tbool      natural, right_join, full_join;
    Tint       nusing;
    Tchar      using_fields[SQL_MAX_COLS][SCHIP_NAME_SIZE];
    /*
     * Resto do ON quando ele tem mais que a igualdade (`ON a.x=b.y AND
     * b.z>0`). A igualdade vira lv/rv e da' o acesso indexado; o resto e'
     * avaliado como filtro NESTE nivel -- em LEFT JOIN isso importa, porque
     * condicao do ON nao e' a mesma coisa que condicao do WHERE.
     */
    Tshort     cond;
    /*
     * Estrategia de acesso, decidida UMA vez por consulta.
     *
     * Ficava dentro do laco e era recalculada a cada linha da tabela externa,
     * varrendo as tabelas com Tfile_fieldbyname para achar o lado do Pt --
     * trabalho constante repetido N vezes.
     */
    Tkey      *jkey;             /* indice na coluna do ON, ou NULL */
    Tint       pt_id;            /* tabela pai do Pt/Lt, ou ERRO */
    struct Tfklink *fklink;      /* FK link encadeado .lkn, ou NULL */
    Tfile     *fk_parent;        /* tabela pai correspondente, ou NULL */
} Tsql_jtab;

/*
 * Tsql_col - coluna no SELECT ou campo no SET/INSERT
 */
typedef struct Tsql_col {
    Tchar      table[SCHIP_NAME_SIZE];    /* tabela (opcional)           */
    Tchar      field[SCHIP_NAME_SIZE];    /* nome do campo               */
    Tchar      alias[SQL_MAX_TOKLEN];     /* result label, up to 255 UTF-8 bytes */
    Tchar      value[256];   /* valor para SET col=value (curto)  */
    /*
     * Valor LONGO do SET: recorte cru do texto SQL, como o INSERT ja' fazia
     * com `valraw`/`vallen`. `value[256]` truncava em 255 caracteres, e com
     * VARCHAR de comprimento variavel isso virou perda de dado silenciosa --
     * o INSERT gravava 400 caracteres e o UPDATE do MESMO valor gravava 255.
     *
     * Ponteiro em vez de vetor maior porque sao SQL_MAX_COLS colunas por
     * plano: engordar o vetor somaria megabytes ao `Tsql_plan`, que ja' ocupa
     * 563 KB na pilha de quem executa.
     */
    const Tchar *valraw;       /* NULL = use `value` */
    Tint       vallen;
    Tvar      *v;            /* Tvar resolvido              */
    Tfile     *f;            /* Tfile resolvido             */
    Tsql_token aggr;         /* COUNT/SUM/AVG/MIN/MAX/EOF   */
    Tbool      is_star;      /* SELECT *                    */
    Tbool      has_expr;     /* tem expressao aritmetica?   */
    Tsql_expr  expr;         /* expressao aritmetica        */
    Tshort     no;           /* raiz da expressao no pool, ou -1 */
    Tbool      aggr_distinct;/* COUNT(DISTINCT campo) */
    const Tchar *aggr_separator; /* GROUP_CONCAT separator, query-owned */
    Tbool      aggr_order, aggr_order_desc; /* ORDER BY interno do GROUP_CONCAT */
    struct Tsql_concat_order *concat_order;
    Tulong concat_limit,concat_offset;
    Tbool concat_has_limit;
    Tbool      value_null;   /* literal NULL em INSERT/UPDATE/UPSERT */
} Tsql_col;

/*
 * Tsql_where - condicao WHERE ou HAVING
 *
 * Avaliacao usa Tvar_fromchar + Tvar_compare:
 *   Tvar_fromchar converte value para tipo nativo em v->tmp
 *   Tvar_compare  compara v->rec (campo corrente) vs v->tmp
 *   v->rec aponta para campo dentro de Tflat.rec (ponteiro fixo)
 */
typedef struct Tsql_where {
    Tchar      table[SCHIP_NAME_SIZE];    /* tabela (opcional)           */
    Tchar      field[SCHIP_NAME_SIZE];    /* nome do campo               */
    /* Listas IN reais (o bootstrap de settings do Zabbix tem > 1 KiB) nao
     * cabem no antigo buffer de 256 bytes. */
    Tchar      value[8192];  /* valor raw / lista IN         */
    /*
     * Lado direito era um IDENTIFICADOR SEM QUALIFICACAO. Em SQL isso e' uma
     * COLUNA -- literal exige aspas --, mas so' da' para resolver depois,
     * quando as tabelas do plano existem. Ate' la' fica guardado em `value`.
     */
    /* Extremo superior do BETWEEN e' NULL: a comparacao nunca passa. */
    /*
     * Texto CRU do argumento de um agregado no HAVING, quando ele nao e' um
     * nome simples (`SUM(valor * 2)`). O parser da condicao nao recebe o
     * plano, entao nao tem onde montar a arvore; guarda o texto e a
     * resolucao o compila. Vazio = argumento simples, pelo caminho antigo.
     */
    Tchar      aggr_arg[160];
    Tbool      value2_null;
    Tbool      rident;
    Tbool      any_vetor,   /* veio de `= ANY(...)` / `<> ALL(...)` */
               any_colchete,/* embalagem `ARRAY[...]` a fechar      */
               any_paren;   /* embalagem `ARRAY(...)` a fechar      */
    Tchar      value2[256];  /* segundo valor (BETWEEN)     */
    Tvar      *v;            /* Tvar resolvido              */
    Tfile     *f;            /* Tfile dona do campo         */
    Tsql_token op;           /* EQ/NE/LT/GT/LE/GE/...      */
    Tbool      is_or;        /* True=OR  False=AND          */
    Tbool      is_not;       /* NOT                         */
    /*
     * Lado direito que e' COLUNA, nao literal: `WHERE a.x = b.y`. E' assim
     * que se escreve join por virgula, e sem isto `b.y` era guardado como se
     * fosse a string "y". Campos no fim da struct.
     */
    Tchar      rtab[SCHIP_NAME_SIZE], rfld[SCHIP_NAME_SIZE];
    Tvar      *rv;
    Tfile     *rf;           /* tabela do lado direito, quando e' coluna */
    Tchar     *sub;          /* texto da subconsulta em `IN (SELECT ...)` */
    Tchar      like_escape;  /* ESCAPE de LIKE; 0 conserva a barra padrao */
    Tbool      value_null;   /* literal NULL no lado direito */
    Tbool      in_has_null;  /* lista IN contem NULL */
    /* Literal numerico convertido uma vez no resolve. Evita Tvar_fromchar()
     * por registro no WHERE, para os tipos nativos de largura fixa. */
    Tuchar     native1[16], native2[16];
    Tbool      native;
    Tshort     nnative_in;
    Tshort     in_node;       /* IN inteiro na arvore: indice do no + 1; 0 = compacto */
    Tuchar     native_in[SQL_MAX_VALS][16];
    /*
     * HAVING sobre agregado que NAO esta' na lista do SELECT: raiz da arvore
     * de expressao que o calcula, ou -1.
     *
     * `SELECT g FROM t GROUP BY g HAVING COUNT(*)>1` e' valido no MySQL, e
     * aqui era recusado porque a condicao so' sabia casar contra as colunas
     * do SELECT. A arvore resolve isso sem coluna oculta: ela alimenta o
     * acumulador por no' (`Tsql_agg.acnt`/`asum`, indexados por `fn`), que e'
     * independente das colunas emitidas -- o mesmo caminho que
     * `ORDER BY COUNT(*)` usa.
     *
     * Fica DENTRO da condicao, e nao num estatico do arquivo, porque uma
     * subconsulta executa no meio da consulta externa e sobrescreveria um
     * estado global.
     *
     * ATENCAO: `memset` de um Tsql_where deixa 0, que e' um indice de no'
     * VALIDO. Todo ponto que zera a struct precisa por -1 aqui.
     */
    Tshort     aggr_no;
} Tsql_where;

typedef enum {
    SQL_WCOND,
    SQL_WAND,
    SQL_WOR,
    SQL_WNOT
} Tsql_wop;

typedef struct Tsql_wexpr {
    Tsql_wop op;
    Tint     idx;
} Tsql_wexpr;

/*
 * Tsql_plan - plano de execucao
 * Produzido pelo parser, resolvido pelo resolver,
 * consumido pelo executor.
 */
typedef struct Tsql_plan {
    Tsql_token op;                        /* SELECT/INSERT/... */
    Tchar      from_name[SCHIP_NAME_SIZE];             /* nome tabela pai   */
    Tchar      from_schema[SCHIP_NAME_SIZE];           /* banco/schema da tabela pai */
    Tchar      link_name[SCHIP_NAME_SIZE];             /* nome tabela LINK  */
    Tfile     *from;                      /* Tfile* resolvido  */
    Tfile     *link;                      /* Tfile* LINK       */
    Tint       ncols;
    Tint       nwhere;
    Tsql_wexpr where_expr[SQL_MAX_WEXPR];
    Tint       nwhere_expr;
    Tint       nhaving;
    /*
     * HAVING que o analisador simples nao entende vira ARVORE, do mesmo jeito
     * que o WHERE ja' fazia: `HAVING SUM(n) + 0 <> -1` tem aritmetica sobre o
     * agregado, e o caminho simples espera o operador logo depois dele.
     * -1 = nao usa.
     */
    Tshort     having_no;
    Tsql_wexpr having_expr[SQL_MAX_WEXPR];
    Tint       nhaving_expr;
    Tint       nvals;
    Tint       limit;                     /* -1 = sem limite   */
    Tchar      groupby_field[SCHIP_NAME_SIZE];
    Tvar      *groupby_var;
    Tchar      orderby_field[SCHIP_NAME_SIZE];
    Tvar      *orderby_var;
    Tbool      order_desc;
    Tbool      has_aggr;
    Tbool      has_groupby;
    /*
     * JOIN de duas tabelas. Campos no FIM da struct: ela e' publica e um
     * binario ja' compilado nao pode ver os offsets anteriores mudarem.
     *
     * `link`/`link_name` continuam sendo o LINK explicito (travessia Pt/Lt
     * pedida na consulta). O JOIN e' outra coisa: a relacao vem da condicao
     * ON, e o executor DECIDE se da' para percorrer por Pt/Lt ou se precisa
     * sondar indice.
     */
    Tchar      from_alias[SCHIP_NAME_SIZE];
    /*
     * Tabelas juntadas ALEM da primeira. A primeira e' `from`; jt[0..njoin-1]
     * sao as seguintes, na ordem em que a consulta as escreveu.
     *
     * Uma representacao so': antes existiam `join`/`on_lv`/`on_rv` soltos, que
     * so' davam conta de duas tabelas. Manter os dois formatos em paralelo
     * seria a receita de um divergir do outro na primeira mudanca.
     */
    /* `jt[]` vive DEPOIS da marca de zeragem (fim da struct): sao 208 KB,
     * mais da metade de SQL_PLAN_ZERA, e `sql_parse_join()` ja' zera o slot
     * que usa. `njoin` continua aqui -- e' ele que limita a leitura. */
    Tint       njoin;
    Tbool      for_update;      /* SELECT ... FOR UPDATE */
    /* Pool de nos de expressao. Indices, nao ponteiros -- ver a secao. */
    Tshort     nnos, naggn;
    /*
     * WHERE como expressao, quando o parser simples nao da' conta.
     *
     * -1 = WHERE tradicional (`where[]` + `where_expr[]`), que e' o unico que
     * o planejador sabe ler. Com a arvore, as condicoes indexaveis da cadeia
     * AND de topo ainda sao COPIADAS para `where[]` -- so' para escolher a
     * varredura; quem filtra e' sempre a arvore.
     */
    Tshort     where_no;
    Tint       offset;             /* linhas a pular antes de emitir (0 = nenhuma) */
    Tchar      orderby_tab[SCHIP_NAME_SIZE], groupby_tab[SCHIP_NAME_SIZE];  /* prefixo de tabela, se houver */
    Tbool      distinct;           /* SELECT DISTINCT */
    Tbool      calc_found_rows;    /* SELECT SQL_CALC_FOUND_ROWS: FOUND_ROWS() ignora o LIMIT */
    Tbool      ignore;             /* INSERT IGNORE: chave duplicada vira 0 linhas, nao erro */
    /*
     * Cache da lista de colunas do callback.
     *
     * sql_cb_cols() devolve sempre o mesmo para uma dada consulta, mas era
     * recalculado A CADA LINHA -- com `SELECT *` isso percorria todos os
     * campos da tabela por linha emitida. Preenchido na primeira linha.
     */
    /*
     * INSERT multi-linha: o parser parou na virgula entre tuplas e o
     * EXECUTOR consome o resto direto do lexer.
     *
     * Guardar todas as tuplas no plano custaria memoria proporcional ao lote,
     * e o lote do history syncer do Zabbix e' grande. Assim o custo e'
     * constante: uma tupla por vez, reusando `vals`.
     */
    Tbool      mais_linhas;
    Tbool      implicit_insert; /* INSERT sem lista: usa a ordem da tabela */
    Tsql_token valtoken[SQL_MAX_VALS]; /* tipo original de cada literal */
    const Tchar *valraw[SQL_MAX_VALS]; /* recorte sem truncar no SQL fonte */
    Tint       vallen[SQL_MAX_VALS];
    /* INSERT ... SELECT: recorte da consulta-fonte, dentro do SQL original. */
    Tchar     *insert_select;
    /*
     * ORDER BY com varias colunas.
     *
     * A PRIMEIRA chave continua tambem em `orderby_field`/`orderby_var`/
     * `order_desc`: e' por ela que sql_choose_scan() tenta usar indice, e
     * duplicar aqui evita mexer em todo caminho que ja' a le'.
     */
    Tshort     orderby_nos[SQL_MAX_ORDER];   /* expressao, ou -1 */
    /* NULLS FIRST|LAST escrito: 0 = padrao, 1 = LAST, 2 = FIRST. */
    Tchar      orderby_nulls[SQL_MAX_ORDER];
    Tchar      orderby_fields[SQL_MAX_ORDER][SCHIP_NAME_SIZE];
    Tchar      orderby_tabs[SQL_MAX_ORDER][SCHIP_NAME_SIZE];
    Tbool      orderby_descs[SQL_MAX_ORDER];
    Tvar      *orderby_vars[SQL_MAX_ORDER];
    Tshort     orderby_aggr_cols[SQL_MAX_ORDER]; /* coluna SELECT agregada, ou -1 */
    /*
     * `ORDER BY <n>` cuja posicao cai DENTRO de um `*`.
     *
     * O parser nao pode resolver: o `*` so' vira lista de colunas depois de
     * abrir a tabela. Entao ele guarda a posicao aqui (1-based; 0 = nao usa) e
     * `sql_resolve` percorre a saida ja' expandida para achar o campo.
     */
    Tshort     orderby_pos[SQL_MAX_ORDER];
    Tint       norderby;
    /*
     * GROUP BY de varias chaves. Os campos antigos acima continuam sendo a
     * primeira chave para preservar o layout/logica que ja' usa groupby_var.
     * Estes vetores vivem no fim da struct publica para nao mover offsets.
     */
    Tchar      groupby_fields[SQL_MAX_ORDER][SCHIP_NAME_SIZE];
    Tchar      groupby_tabs[SQL_MAX_ORDER][SCHIP_NAME_SIZE];
    Tvar      *groupby_vars[SQL_MAX_ORDER];
    Tint       ngroupby;
    /* No de expressao para GROUP BY (por exemplo round(clock/60,0)).
     * -1 mantem o caminho direto por campo acima. */
    Tshort     groupby_nos[SQL_MAX_ORDER];
    Tchar     *cb_name[SQL_MAX_COLS];
    Tvar      *cb_var[SQL_MAX_COLS];
    /*
     * De qual coluna do plano veio cada posicao da saida. Nao da' para supor
     * que a posicao `i` da saida e' `cols[i]`: um `*` expande para varias
     * colunas e desloca todo o resto. Sem este mapa, `SELECT a.*, 1 AS k`
     * procurava o `1` em `cols[2]`, que nao existe, e emitia 0.
     * -1 = a posicao nao veio de uma coluna do plano.
     */
    Tint       cb_col[SQL_MAX_COLS];
    Tint       cb_n;
    Tbool      cb_ready;
    /* INSERT ... ON DUPLICATE KEY UPDATE, separado das colunas inseridas.
     * `dupcols[]` vive DEPOIS da marca de zeragem: sao 150 KB zerados em
     * TODA instrucao para um recurso que quase nenhuma usa, e cada slot ja'
     * nasce zerado por sql_col_reset(). `ndupcols` continua aqui. */
    Tint       ndupcols;
    Tbool      on_duplicate;
    /*
     * PostgreSQL `DISTINCT ON (expr, ...)`: raizes das expressoes que formam
     * a chave de deduplicacao, e quantas. Zero = `DISTINCT` comum, que usa
     * TODAS as colunas do SELECT.
     *
     * O teto e' o do ORDER BY porque as duas listas andam juntas: o
     * PostgreSQL exige que o ORDER BY comece pelas mesmas expressoes, e e'
     * dele que sai QUAL linha de cada grupo sobrevive.
     */
    Tshort     distinct_on_nos[SQL_MAX_ORDER];
    Tint       ndistinct_on;
    /*
     * PostgreSQL `ON CONFLICT ... DO NOTHING`.
     *
     * Reusa o caminho de upsert (`on_duplicate` tambem fica ligado), so' que
     * o callback nao altera nada -- e conflito sem alteracao ja' devolve zero
     * linhas afetadas, que e' exatamente a semantica do DO NOTHING.
     */
    Tbool      on_conflict_nothing;
    Tint       nconflict;
    Tchar      conflict_fields[SQL_MAX_ARGS][SCHIP_NAME_SIZE], conflict_name[SCHIP_NAME_SIZE];
    Tkey      *conflict_key;
    /* CREATE/ALTER/INDEX/TRUNCATE/DROP: recorte do comando original. */
    Tchar     *schema_ddl;
    /*
     * PostgreSQL RETURNING em DML.
     *
     * Subconjunto propositalmente simples e util: `RETURNING *` e
     * `RETURNING col[, col...]`. Expressoes no RETURNING ficam fora para nao
     * misturar a lista de escrita (`cols`) com a lista de retorno.
     */
    Tbool      returning;
    Tbool      returning_star;
    Tint       nretcols;
    /* =====================================================================
     * A PARTIR DAQUI NADA E' ZERADO no inicio da analise.
     *
     * `Tsql_plan` chegou a 201 KB, e o `memset` da struct inteira a cada
     * comando custava 21% do tempo de CPU do servidor -- era o item mais caro
     * do perfil. Estes quatro vetores nao precisam disso: cada elemento e'
     * zerado quando alocado (`sql_no_novo`, `sql_parse_col`, `sql_parse_cond`)
     * e os contadores `nnos`/`ncols`/`nwhere`/`nvals`, esses sim zerados,
     * limitam o que pode ser lido.
     *
     * Quem acrescentar campo aqui assume essa responsabilidade. Campo que
     * precise nascer zerado vai ANTES desta marca.
     * ===================================================================== */
    Tsql_col   cols[SQL_MAX_COLS];
    /* Zerados no slot, nao em massa -- ver os comentarios la' em cima. */
    Tsql_jtab  jt[SQL_MAX_JOIN];
    Tsql_col   dupcols[SQL_MAX_COLS];
    Tsql_where where[SQL_MAX_WHERE];
    Tsql_where having[SQL_MAX_WHERE];
    Tchar      vals[SQL_MAX_VALS][256];
    Tsql_col   retcols[SQL_MAX_COLS];
    Tsql_no    nos[SQL_MAX_NOS];
    /* Modificador EXPLAIN: o plano e' resolvido, mas nunca executado. */
    Tbool      explain;
} Tsql_plan;

/**
 * Contador de comandos SQL, incrementado por `Tsql_exec`.
 *
 * Os caches internos (triggers, geracao de schema, auto_increment) precisam
 * saber se outro processo mudou o arquivo, e faziam um `stat` A CADA consulta
 * ao cache -- varios por comando, cada um com resolucao de caminho no kernel.
 * Guardando a epoca em que validaram, revalidam UMA vez por comando.
 *
 * Vale 0 para quem usa a libschip sem passar por Tsql_exec; nesse caso nenhum
 * cache pula a verificacao, que e' o comportamento de antes.
 */
extern Tulong Tsql_stmt_epoch;

/** Quanto do plano precisa ser zerado a cada comando. Ver a marca acima. */
#define SQL_PLAN_ZERA  offsetof(Tsql_plan, cols)

/*
 * Tsql_agg - acumulador de agregacao por grupo
 *
 * sum/min/max/avg_sum guardam valores escalados
 * (inteiro * 10^dec - mesmo formato interno do SchipDB)
 * Tvar_tochar formata corretamente no output JSON
 */
typedef struct Tsql_agg {
    Tlong count;
    Trec first_recids[SQL_MAX_JOIN+1];
    Tlong sum[SQL_MAX_COLS];
    Tlong min[SQL_MAX_COLS];
    Tlong max[SQL_MAX_COLS];
    Tlong avg_sum[SQL_MAX_COLS];
    Tlong avg_cnt[SQL_MAX_COLS];
    Tlong nonnull[SQL_MAX_COLS];
    Tchar dec[SQL_MAX_COLS]; /* escala dos acumuladores por coluna */
    /* True: sum/min/max/avg_sum da coluna guardam os BITS de um double, e
     * nao inteiro escalado. Ver sql_agg_d() em dbsql.c. */
    Tbool dbl[SQL_MAX_COLS];
    Tbool min_init[SQL_MAX_COLS];
    Tbool max_init[SQL_MAX_COLS];
    /*
     * Agregacoes que aparecem DENTRO de expressoes (`count(*)*2`).
     *
     * Indexadas pelo no', nao pela coluna: uma expressao pode ter varias
     * (`sum(a)/count(*)`) e uma coluna pode nao ter nenhuma. Teto baixo de
     * proposito -- isto e' replicado por GRUPO, e crescer aqui multiplica por
     * o numero de grupos da consulta.
     */
    Tlong asum[SQL_MAX_AGGN], acnt[SQL_MAX_AGGN];
    Tlong amin[SQL_MAX_AGGN], amax[SQL_MAX_AGGN];
    Tchar adec[SQL_MAX_AGGN]; /* escala dos agregados dentro de expressoes */
    Tbool aini[SQL_MAX_AGGN];
    Tbool adbl[SQL_MAX_AGGN]; /* asum/amin/amax em bits de double */
    Tchar group_key[256];
    /* Imagem textual das chaves do grupo; o cursor ja' tera avancado quando
     * o grupo for emitido, portanto nao se pode reler o Tvar corrente. */
    Tchar group_vals[SQL_MAX_ORDER][SQL_MAX_TXT];
    Tbool group_null[SQL_MAX_ORDER];
    /* Conjuntos de COUNT(DISTINCT), um por coluna do SELECT. Alocados so'
     * quando a consulta pede DISTINCT, portanto nao inflam os grupos comuns. */
    Tchar **distinct[SQL_MAX_COLS];
    Tint   ndist[SQL_MAX_COLS], cdist[SQL_MAX_COLS];
    /* Os slots apontam para ndist+1. Tshort estourava apos 32.767 valores
     * distintos e COUNT(DISTINCT) podia indexar antes do vetor e derrubar o
     * worker; Tint acompanha o limite natural do acumulador. */
    Tint   *distinct_hash[SQL_MAX_COLS];
    Tint   distinct_hcap[SQL_MAX_COLS];
    /*
     * MIN()/MAX() sobre coluna de TEXTO.
     *
     * Os acumuladores numericos acima nao servem: `sql_tval` de um texto da'
     * zero, e o emissor devolvia `0` para `MIN(hostname)` -- valor plausivel
     * e errado, do tipo que nenhum cliente questiona. O MySQL compara texto
     * lexicograficamente, entao aqui vale o menor/maior por `strcmp`.
     *
     * Ponteiro, e nao vetor, pela mesma razao de `concat[]`: isto e'
     * replicado POR GRUPO, e um vetor de texto por coluna multiplicaria o
     * acumulador pelo numero de grupos. So' consultas que agregam texto
     * pagam alocacao.
     */
    Tchar *mintxt[SQL_MAX_COLS], *maxtxt[SQL_MAX_COLS];
    Tchar *concat[SQL_MAX_COLS];
    Tint   concat_len[SQL_MAX_COLS], concat_cap[SQL_MAX_COLS];
    struct Tsql_concat_part **concat_part[SQL_MAX_COLS];
    Tint   nconcat_part[SQL_MAX_COLS];
    size_t cconcat_part[SQL_MAX_COLS];
    Tbool  concat_ready[SQL_MAX_COLS];
} Tsql_agg;

/*
 * Tsql_result - resultado de uma execucao SQL
 *
 * Uso:
 *   Tsql_result *r = Tsql_exec(db, sql);
 *   if(r->ok) printf("%s\n", Tsql_json(r));
 *   else      printf("erro: %s\n", r->error);
 *   Tsql_free(r);
 */
typedef struct Tsql_warning {
    struct Tsql_warning *next;
    Tint code;
    Tbool note;
    Tchar message[SQL_MAX_ERRMSG];
} Tsql_warning;
Tvoid Tsql_warnings_free(Tsql_warning *warnings);

typedef struct Tsql_result {
    Tchar *data;                   /* buffer JSON             */
    Tint   datalen, datapos;
    Tlong  nrows;                  /* linhas retornadas       */
    Tlong  affected;               /* linhas ALTERADAS (semantica do MySQL) */
    /*
     * Linhas que casaram o WHERE, tenham mudado ou nao.
     *
     * O MySQL reporta ALTERADAS por padrao e CASADAS quando o cliente pede
     * CLIENT_FOUND_ROWS. Sao numeros diferentes: `UPDATE t SET x=1 WHERE x=1`
     * casa mas nao altera. Guardar so' um deles obrigaria a mentir para
     * metade dos clientes.
     */
    Tlong  matched;
    Tchar  error[SQL_MAX_ERRMSG];
    Tbool  ok;
    Tbool  data_charged;           /* buffer JSON contabilizado na consulta ativa */
    /*
     * Modo streaming: com `row` preenchido, a engine NAO monta o JSON --
     * chama o callback a cada linha. Evita materializar o resultado inteiro
     * em memoria e, para quem fala outro protocolo (o servidor MySQL),
     * evita montar JSON so' para reparsear em seguida. Campos no FIM da
     * struct: ela e' publica e datasets/apps ja' compilados nao mudam.
     */
    Tvoid *ctx;
    Tint  (*row)(Tvoid *, Tint, Tchar **, Tvar **, Tchar **);
    Tchar *cbval, **cbptr;
    Tint   skipped;                /* linhas ja' puladas pelo OFFSET */
    Tchar *seen; Tint nseen; Tint seen_cap, seen_hash_cap;       /* chaves ja' emitidas (DISTINCT) */
    Tint *seen_hash;             /* indice hash de DISTINCT (indice+1) */
    /*
     * Classificacao do erro (`Tdb_err_*` de dberro.h), 0 quando o erro so'
     * tem mensagem.
     *
     * A MENSAGEM nao serve para decidir: quem fala um protocolo precisa
     * devolver o numero certo -- 1062 no MySQL, SQLSTATE 23505 no
     * PostgreSQL -- e casar texto para descobrir que foi chave duplicada
     * quebraria na primeira traducao. Campo no FIM da struct pela mesma
     * razao dos anteriores: ela e' publica.
     */
    Tint   errcod;
    /* Primeiro valor gerado por AUTO_INCREMENT no INSERT.  Fica no fim da
     * ABI publica para que o adaptador de protocolo possa manter o estado de
     * sessao LAST_INSERT_ID() sem inferir recid fisico. */
    Tulong insert_id;
    Tsql_warning *warnings;
    Tulong warning_count;
    /* SQL_CALC_FOUND_ROWS: total de linhas que o SELECT teria casado sem o
     * LIMIT, para o proximo FOUND_ROWS() na mesma conexao. So' preenchido
     * quando `Tsql_plan.calc_found_rows` estava ligado. */
    Tulong found_rows;
} Tsql_result;

/*
 * Tsql_lex - estado interno do lexer (uso interno)
 */
typedef struct Tsql_lex {
    Tchar     *src; Tint pos, len;
    Tsql_token cur;
    Tchar      val[SQL_MAX_TOKLEN];
    Tchar      error[SQL_MAX_ERRMSG];
    /*
     * Recorte do token na origem: `src + tokpos`, `toklen` bytes.
     *
     * `val` trunca em SQL_MAX_TOKLEN e nao serve para literais grandes — um
     * blob 0x... de um dump MySQL tem dezenas de milhares de caracteres. Para
     * TK_HEX e TK_STRING o consumidor deve ler daqui, sem copia. Campos no
     * FIM da struct de proposito, para nao mover os que ja' existiam.
     */
    Tint       tokpos, toklen;
    Tint       flags;          /* Tsql_lex_flg_* */
} Tsql_lex;

/*
 * Dialeto MySQL: barra invertida escapa dentro de string ('\n', '\'', '\\').
 *
 * Desligado por padrao DE PROPOSITO. No SQL padrao a barra invertida e' um
 * caractere comum, e um app que ja' grava 'C:\dir' pelo Tsql_exec passaria a
 * perder a barra se isto virasse o default. Quem le' dump MySQL liga a flag.
 */
#define	Tsql_lex_flg_mysql	0x01

/*
 * Aspas duplas delimitam IDENTIFICADOR, nao string (SQL padrao, PostgreSQL).
 *
 * Desligado por padrao porque e' incompativel com o dialeto MySQL, onde
 * "texto" e' uma string. Quem fala o protocolo PostgreSQL liga a flag --
 * sem ela nenhum cliente de verdade funciona, porque todos citam
 * identificador assim.
 */
#define	Tsql_lex_flg_ansi_quotes	0x02
#define Tsql_lex_flg_pipes_concat 0x04
#define Tsql_lex_flg_strict       0x08
#define Tsql_lex_flg_full_group   0x10
#define Tsql_lex_flg_error_divzero 0x20
#define Tsql_lex_flg_no_auto_zero  0x40
#define Tsql_lex_flg_no_backslash  0x80
#define Tsql_lex_flg_time_round    0x100
/*
 * T-SQL: `+` entre textos CONCATENA.
 *
 * No dialeto do SQL Server o `+` e' o UNICO operador de concatenacao --
 * `||` nao existe la'. Sem esta marca o `+` caia na aritmetica e
 * `'5'+'5'` devolvia 10 em vez de `55`: numero plausivel, errado, e sem
 * erro nenhum. Ligada por tdswire.c; as portas MySQL e PostgreSQL nao a
 * usam, onde `+` e' soma e a concatenacao tem operador proprio.
 */
#define Tsql_lex_flg_plus_concat   0x200
/*
 * Dialeto T-SQL (SQL Server), ligado por tdswire.c.
 *
 * Marca as formas de chamada que so' existem la' e que COLIDEM com as do
 * MySQL na ordem dos argumentos: `DATEADD(parte, n, data)` contra
 * `DATE_ADD(data, n, parte)` e `DATEDIFF(parte, d1, d2)` contra o de dois
 * argumentos. Sem a marca, aceitar as duas formas no mesmo parser tornaria
 * ambiguo o que hoje e' decidido pelo dialeto da conexao.
 */
#define Tsql_lex_flg_tsql          0x400

/*
 * Tsql_scan - estrategia de varredura escolhida pelo plano
 *
 * Usa Tkey_for com o indice mais adequado:
 *   FLAT        Tkey_for(flat, Tflat_flg_flat, NULL, kinc)
 *   PKEY        Tkey_for(flat, Tflat_flg_pkey, NULL, kinc)
 *   INDEX_EQ    Tkey_for(flat, key, val, kinc) + break quando muda
 *   INDEX_GT/GE Tkey_for(flat, key, val, kinc) sem limite superior
 *   INDEX_LT/LE Tkey_for(flat, key, val, kdec) + break quando passa
 *   INDEX_RANGE Tkey_for(flat, key, low, kinc) + break quando > high
 *   INDEX_IN    uma varredura INDEX_EQ para cada valor da lista IN
 *   INDEX_ORDER Tkey_for(flat, key, NULL, kinc|kdec)
 */
typedef enum {
    SCAN_FLAT, SCAN_PKEY,
    SCAN_INDEX_EQ,
    SCAN_INDEX_GT,
    SCAN_INDEX_LT,
    SCAN_INDEX_RANGE,
    SCAN_INDEX_IN,
    SCAN_INDEX_ORDER
} Tsql_scan;

typedef struct Tsql_scan_plan {
    Tsql_scan   type;
    Tkey       *key;       /* indice a usar (NULL = sem indice) */
    Tsql_where *w;         /* condicao que originou o plano     */
    Tint        flg;       /* Tflat_flg_next ou kdec            */
    const Tlong *in_values; /* vetor ordenado emprestado do plano, sem copia */
    Tint        in_count;
} Tsql_scan_plan;

/* =========================================================
 * SECAO 4 - API PUBLICA
 * ========================================================= */

/*
 * Tsql_exec - executa SQL em qualquer banco SchipDB
 *
 * db  -> Tdb* de qualquer banco aberto com Tdb_open()
 * sql -> string SQL terminada em '\0'
 *
 * Retorna Tsql_result* - nunca NULL
 * Verificar r->ok para sucesso/falha
 * Chamar Tsql_free(r) apos uso
 *
 * Comandos suportados:
 *   SHOW TABLES
 *   DESCRIBE tabela
 *   DDL tabela|*
 *   SELECT [cols|*|agr] FROM tabela
 *          [LINK tabela]        -- navegacao nativa Lt/Pt O(1)
 *          [WHERE cond ...]
 *          [GROUP BY campo]
 *          [HAVING cond ...]
 *          [ORDER BY campo [ASC|DESC]]
 *          [LIMIT n]
 *   INSERT INTO tabela (cols) VALUES (vals)
 *   UPDATE tabela SET col=val,... [WHERE ...]
 *   DELETE FROM tabela WHERE ...
 *
 * Agregacoes: COUNT(*) SUM(x) AVG(x) MIN(x) MAX(x)
 * Expressoes: campo+campo  campo-campo
 *             campo*campo  campo/campo
 *             campo*numero campo/numero (com casas decimais)
 *
 * Otimizacoes automaticas via Tkey_for:
 *   WHERE campo_indexado = x      busca exata no indice
 *   WHERE campo_indexado > x      range scan crescente
 *   WHERE campo_indexado < x      range scan decrescente
 *   WHERE campo_indexado BETWEEN  range scan com limite
 *   ORDER BY campo_indexado       usa indice sem sort externo
 *
 * Exemplos:
 *   Tsql_exec(db, "SHOW TABLES")
 *   Tsql_exec(db, "DESCRIBE cliente")
 *   Tsql_exec(db, "DDL *")
 *   Tsql_exec(db, "SELECT * FROM cliente LIMIT 10")
 *   Tsql_exec(db, "SELECT rsoc FROM cliente WHERE cnpj = 12345678000190")
 *   Tsql_exec(db, "SELECT * FROM nf WHERE val > 1000")
 *   Tsql_exec(db, "SELECT * FROM nf WHERE val BETWEEN 1000 AND 9999")
 *   Tsql_exec(db, "SELECT * FROM cliente ORDER BY cnpj DESC LIMIT 5")
 *   Tsql_exec(db, "SELECT COUNT(*) FROM cliente")
 *   Tsql_exec(db, "SELECT SUM(val), AVG(val), MAX(val) FROM nf")
 *   Tsql_exec(db, "SELECT vendedorid, SUM(val) FROM nf GROUP BY vendedorid")
 *   Tsql_exec(db, "SELECT vendedorid, SUM(val) FROM nf GROUP BY vendedorid HAVING SUM(val) > 10000")
 *   Tsql_exec(db, "SELECT rsoc, val * 1.10 AS reajuste FROM nf LIMIT 5")
 *   Tsql_exec(db, "SELECT cliente.rsoc FROM cliente LINK pedido")
 *   Tsql_exec(db, "SELECT cliente.rsoc, pedido.val FROM cliente LINK pedido WHERE pedido.val > 500")
 *   Tsql_exec(db, "INSERT INTO historico (hist) VALUES ('Novo')")
 *   Tsql_exec(db, "UPDATE cliente SET flagcap = 1 WHERE vendedorid = 1")
 *   Tsql_exec(db, "DELETE FROM cliente WHERE recid = 42")
 */
Tsql_result *Tsql_exec(Tdb *db, Tchar *sql);

/** Tamanho maximo do valor entregue ao callback de linha. */
/* TEXT do dialeto SQL reserva ate' 32 KiB por valor. O callback precisa
 * preservar esse mesmo limite; menor que isso truncava a resposta depois de
 * um COPY bem-sucedido. */
#define SQL_MAX_CBVAL   32768
/**
 * Callback de linha do modo streaming.
 *
 * Chamado UMA vez com `vals == NULL` (cabecalho: so' nomes e Tvar), depois
 * uma vez por linha com os valores ja' formatados. `var[i]` e' NULL quando a
 * coluna nao e' um campo -- expressao aritmetica ou agregacao -- e nesse caso
 * so' resta o texto. Devolver ERRO interrompe a varredura.
 */
typedef Tint (*Tsql_rowfn)(Tvoid *ctx, Tint ncols, Tchar **name, Tvar **var, Tchar **vals);
/* Read-only system catalogs supplied by the embedding server. The provider
 * emits a header (vals=NULL) then rows, and applies visibility permissions. */
typedef Tint (*Tsql_catalogfn)(Tvoid *ctx,Tdb *db,const Tchar *schema,const Tchar *table,
    Tsql_rowfn emit,Tvoid *output,Tchar *error,Tint error_size);
Tvoid Tsql_catalog_set(Tsql_catalogfn provider,Tvoid *ctx);

/**
 * Tsql_exec com entrega por callback em vez de JSON acumulado.
 * `row` NULL equivale a Tsql_exec().
 */
Tsql_result *Tsql_exec_cb(Tdb *db, Tchar *sql, Tvoid *ctx, Tsql_rowfn row);

/**
 * Igual a Tsql_exec_cb(), mas recebe o comprimento de `sql` explicitamente
 * em vez de calcular via strlen(). Necessario quando `sql` pode conter um
 * byte 0x00 embutido (ex.: SQL montado por substituicao de parametro de
 * prepared statement a partir de um valor binario) -- Tsql_exec_cb() chama
 * esta com strlen(sql) e continua correta para qualquer SQL que nao tenha
 * NUL embutido de verdade.
 */
Tsql_result *Tsql_exec_cb_len(Tdb *db, Tchar *sql, Tint len, Tvoid *ctx, Tsql_rowfn row);

/** Descarta, na thread atual, planos resolvidos que apontam para `db`.
 * Tdb_close chama esta funcao antes de liberar Tfile/Tvar. */
Tvoid Tsql_plan_cache_clear(Tdb *db);

/** Cancelamento cooperativo, consultado durante scans e joins longos. */
typedef Tbool (*Tsql_cancelfn)(Tvoid *ctx);
Tvoid Tsql_cancel_set(Tsql_cancelfn fn, Tvoid *ctx);
/* Leitura sem espera (ver sql_exec_select): `fn` diz se a tabela tem transacao
 * alheia aberta; acesso que nao garante o confirmado vira conflito, sem saida. */
Tvoid Tsql_vigia_set(Tbool (*fn)(Tdb *, const Tchar *));
#define Tsql_vigia_plano	1	/* o acesso nao serve: o mesmo texto conflita sempre */
#define Tsql_vigia_linha	2	/* linha com trava alheia ou chave nao achada */
Tint Tsql_vigia_conflito(Tvoid);
Tvoid Tsql_cancel_motivo(const Tchar *txt);

/*
 * Autorizacao por tabela depois que o parser resolveu o plano. Isso evita
 * que consumidores tenham de redescobrir JOINs e subconsultas pelo texto.
 * `operation` e' TK_SELECT/TK_INSERT/TK_REPLACE/TK_UPDATE/TK_DELETE.
 */
typedef Tint (*Tsql_accessfn)(Tvoid *ctx, Tint operation,
    const Tchar *table, const Tchar *column, Tchar *error, Tint nerror);
Tvoid Tsql_access_set(Tsql_accessfn fn, Tvoid *ctx);

/** Eventos e momentos usados pelo executor persistente de CREATE TRIGGER. */
#define Tsql_trg_insert 1
#define Tsql_trg_update 2
#define Tsql_trg_delete 3
#define Tsql_trg_before 1
#define Tsql_trg_after  2

/** Persiste/remove uma trigger SQL no banco aberto. */
/* ------------------------------------------------------------------ */
/* Rotinas armazenadas                                                 */
/* ------------------------------------------------------------------ */

/** Tipo da rotina. */
#define	Tsql_rt_procedure	0
#define	Tsql_rt_function	1

/** Modo do parametro. OUT/INOUT sao recusados na Fase 1 (ver dbroutine.c). */
#define	Tsql_rt_in		0
#define	Tsql_rt_out		1
#define	Tsql_rt_inout		2

/** Corpo expandido: o do catalogo (4096) mais folga para os argumentos. */
#define	SQL_MAX_ROUTINE_BODY	8192

/** `Tsql_routine_expand` devolve isto quando o comando NAO e' um CALL. */
#define	Tsql_rt_nao_e_call	1

/** Parametros por rotina; o catalogo guarda ate' este numero. */
#define	Tsql_rt_max_param	16

typedef struct Tsql_routine_info {
	Tchar	name[SCHIP_NAME_SIZE], definer[128], body[4096];
	Tshort	kind;
	Tint	nparam;
	/*
	 * Assinatura, para o catalogo (`pg_proc` do pg_dump, `\df`). Sem ela o
	 * pg_dump nao conseguia escrever a funcao, e o backup PG perdia toda
	 * rotina -- e os gatilhos do PostgreSQL que dependem delas.
	 */
	Tchar	returns[32];				/* so' FUNCTION */
	Tchar	pname[Tsql_rt_max_param][64];
	Tchar	ptype[Tsql_rt_max_param][32];
	Tshort	pmode[Tsql_rt_max_param];		/* Tsql_rt_in/out/inout */
} Tsql_routine_info;

/** Corpo de `LANGUAGE sql` sem a marca interna; NULL se nao for dessa linguagem. */
const Tchar *Tsql_routine_sql_body(const Tchar *body);

Tint Tsql_routine_create(Tdb *db, const Tchar *sql, Tchar *erro, Tint nerro);
Tint Tsql_routine_drop(Tdb *db, const Tchar *name, Tchar *erro, Tint nerro);
Tint Tsql_routine_drop_if_exists(Tdb *db, const Tchar *name,
	Tchar *erro, Tint nerro);
Tint Tsql_routine_list(Tdb *db, Tsql_routine_info *out, Tint max);
/** Corpo de UMA rotina pelo nome; para o gatilho com `EXECUTE FUNCTION`. */
Tint Tsql_routine_body(Tdb *db, const Tchar *name, Tchar *out, Tint nout);
Tbool Tsql_schema_type(Tsql_lex *l, Tvar *v, Tchar *erro);
Tint Tsql_routine_expand(Tdb *db, const Tchar *sql, Tchar *out, Tint nout,
	Tchar *erro, Tint nerro);
/**
 * Executa `CALL nome(args)`. As linhas do corpo saem pelo callback `row`.
 * @return NULL quando o comando nao e' um CALL.
 */
struct Tsql_result *Tsql_routine_call(Tdb *db, const Tchar *sql, Tvoid *ctx,
	Tsql_rowfn row, Tchar *erro, Tint nerro);
/**
 * Bloco anonimo do MariaDB, `BEGIN NOT ATOMIC <corpo> END`, executado pelo
 * mesmo interpretador das rotinas, sem parametros.
 * @return NULL quando o comando nao e' um bloco anonimo.
 */
struct Tsql_result *Tsql_routine_anon(Tdb *db, const Tchar *sql, Tvoid *ctx,
	Tsql_rowfn row, Tchar *erro, Tint nerro);
Tint Tsql_routine_enter(Tchar *erro, Tint nerro);
Tvoid Tsql_routine_leave(Tvoid);
Tvoid Tsql_routine_set_user(const Tchar *account);

/**
 * Gancho para as variaveis de usuario da sessao (`@x`).
 *
 * O motor nao conhece conexao, e `@x` e' estado de SESSAO -- entao quem chama
 * arma o acesso antes de cada instrucao, do mesmo jeito que ja' faz com
 * `Tsql_cancel_set` e `Tsql_access_set`. E' o que permite `CALL p(@saida)`
 * com parametro OUT escrever de volta no lugar certo.
 *
 * `get` devolve NULL quando a variavel nao existe; `*nulo` distingue "existe
 * e vale NULL" de "nao existe".
 */
typedef const Tchar *(*Tsql_uvar_getfn)(Tvoid *ctx, const Tchar *nome, Tbool *nulo);
typedef Tint (*Tsql_uvar_setfn)(Tvoid *ctx, const Tchar *nome, const Tchar *valor);
Tvoid Tsql_uvar_hook(Tsql_uvar_getfn get, Tsql_uvar_setfn set, Tvoid *ctx);

/**
 * Le' uma variavel de sessao pelo gancho armado acima.
 *
 * Existe porque `PREPARE ... FROM @s` e `EXECUTE ... USING @a` vivem no motor
 * (dbsql.c) e o gancho e' guardado em dbroutine.c. Devolve NULL quando a
 * variavel nao existe; `*nulo` distingue "existe e vale NULL" de "nao existe".
 */
const Tchar *Tsql_uvar_read(const Tchar *nome, Tbool *nulo);

/**
 * Escreve uma variavel de sessao pelo gancho armado acima -- contraparte de
 * `Tsql_uvar_read`, usada pelo operador `:=` dentro de uma expressao
 * (`UPDATE t SET col = @n := @n + 1`). Devolve ERRO se nenhum gancho estiver
 * armado (fora de uma conexao) ou se o `set` do gancho recusar.
 */
Tint Tsql_uvar_write(const Tchar *nome, const Tchar *valor);

/**
 * `LAST_INSERT_ID()` como funcao do motor. O valor mora na conexao do
 * protocolo (nao no motor); mesmo desenho do gancho de variavel de sessao
 * acima, so' que so' leitura e sem nome (um unico valor por conexao).
 */
typedef Tulong (*Tsql_lastid_getfn)(Tvoid *ctx);
Tvoid Tsql_lastid_hook(Tsql_lastid_getfn get, Tvoid *ctx);
Tulong Tsql_lastid_read(Tvoid);

/**
 * Registro de statements preparados por SQL (`PREPARE`/`EXECUTE`/`DEALLOCATE`).
 *
 * O comando e' tratado DENTRO do motor, como o `CALL`, para que as duas portas
 * ganhem de uma vez e para que o SQL dinamico funcione dentro de rotina
 * armazenada. Mas o REGISTRO e' estado de SESSAO: conexoes do mesmo worker
 * compartilham o `Tdb`, entao guarda-lo aqui faria o `PREPARE` de uma aparecer
 * no `EXECUTE` da outra. Quem chama arma o acesso, como em `Tsql_uvar_hook`.
 *
 * `set` devolve ERRO quando nao ha' espaco, `Tsql_prep_dup` quando o dialeto
 * recusa nome repetido; `get` devolve NULL quando o nome nao existe e preenche
 * `*nparams`; `del` com `nome == NULL` apaga TODOS (`DEALLOCATE ALL`) e
 * devolve ERRO quando o nome dado nao existia.
 *
 * `tipos` e' o texto CRU da lista declarada do PostgreSQL
 * (`PREPARE p (int, text) AS ...` da' "int, text"), ou NULL. So' serve a
 * coluna `parameter_types` de `pg_prepared_statements`: nao ha' planejador
 * aqui para os tipos dirigirem. O MySQL nao declara tipos e passa NULL.
 */
typedef Tint (*Tsql_prep_setfn)(Tvoid *ctx, const Tchar *nome,
	const Tchar *sql, Tint nparams, const Tchar *tipos);
#define Tsql_prep_dup		(-2)
typedef const Tchar *(*Tsql_prep_getfn)(Tvoid *ctx, const Tchar *nome,
	Tint *nparams);
typedef Tint (*Tsql_prep_delfn)(Tvoid *ctx, const Tchar *nome);
Tvoid Tsql_prep_hook(Tsql_prep_setfn set, Tsql_prep_getfn get,
	Tsql_prep_delfn del, Tvoid *ctx);

/**
 * Expande um `EXECUTE` no SQL que ele representa, sem executar.
 *
 * Existe para a camada de PROTOCOLO: `SET`, `SHOW`, `COMMIT` e
 * `information_schema` sao respondidos antes do motor, entao um `EXECUTE`
 * resolvido dentro do motor nunca os alcancaria -- e o caminho binario
 * (`COM_STMT_EXECUTE`) ja' os alcanca, porque reapresenta o texto ao
 * despachante. Quem chama roda `*out` como se fosse um comando novo.
 *
 * O `EXECUTE` que aparece DENTRO de rotina armazenada continua resolvido no
 * motor, onde nao ha' despachante -- a expansao e' a mesma funcao nos dois.
 *
 * @return 1 quando expandiu -- `*out` e' do chamador, `*outlen` preenchido;
 *         0 quando `sql` nao e' um `EXECUTE`; ERRO com `erro` escrito.
 *         NAO devolve `Ok`: ele vale zero, o mesmo que "nao era um EXECUTE",
 *         e confundir os dois executa o comando duas vezes.
 */
Tint Tsql_prep_expand(Tdb *db, const Tchar *sql, Tint len, Tchar **out,
	Tint *outlen, Tchar *erro, Tint nerro);

/**
 * Estado do executor que NAO e' reentrante, para salvar em volta de uma
 * chamada aninhada (rotina, cursor, funcao de usuario). Ver Tsql_reent_save.
 *
 * Os campos sao opacos para quem usa: o contrato e' salvar antes e restaurar
 * depois, sempre em par.
 */
typedef struct {
	Tvoid	*cb_ctx;
	Tint	(*cb_row)(Tvoid *, Tint, Tchar **, Tvar **, Tchar **);
	Tint	dialect;
	Tint	nkeys;
	Tbool	desc[SQL_MAX_ORDER], num[SQL_MAX_ORDER], expr_txt[SQL_MAX_ORDER];
	Tint	kind[SQL_MAX_ORDER];
} Tsql_reent;

/** A rotina existe e e' uma FUNCTION? Usado pelo parser de expressao. */
Tbool Tsql_routine_is_function(Tdb *db, const Tchar *nome);
/** Numero de parametros da FUNCTION; -1 se nao existe. Confere aridade no parse. */
Tint Tsql_routine_nparam(Tdb *db, const Tchar *nome);
Tulong Tsql_routine_generation(Tdb *db);	/* 0: indisponivel */
Tbool Tsql_routine_return_decl(Tdb *db,const Tchar *name,Tchar *out,Tint size);
/**
 * Avalia `nome(args)` e devolve o valor do RETURN em `out`.
 * `args[i] == NULL` e' NULL do SQL; `*nulo` diz se o retorno foi NULL.
 */
Tint Tsql_routine_func(Tdb *db, const Tchar *nome, const Tchar **args,
	Tint nargs, Tchar *out, Tint nout, Tbool *nulo, Tchar *erro, Tint nerro);
/* The caller owns *out and frees it, including after errors. */
Tint Tsql_routine_func_alloc(Tdb *db,const Tchar *name,const Tchar **args,
    Tint nargs,Tchar **out,Tbool *isnull,Tchar *error,Tint error_size);

Tvoid Tsql_reent_save(Tsql_reent *r);
Tvoid Tsql_reent_load(const Tsql_reent *r);

Tint Tsql_trigger_create(Tdb *db, const Tchar *sql, Tchar *erro, Tint nerro);
typedef struct {Tchar name[64],expression[4096];Tint dialect;} Tsql_check_info;
/* Persisted in dialect's unused high bits; preserves SCHCK001 record ABI. */
#define Tsql_check_not_valid 0x40000000
Tint Tsql_check_list(Tfile *table,Tsql_check_info *out,Tint max);
Tint Tsql_check_clauses(Tfile *table,Tchar *out,Tint size,Tbool mysql);
Tint Tsql_check_validate(Tfile *table,Tchar *error,Tint size);

/*
 * Metadado decorativo de coluna: largura de exibicao declarada (`int(11)`),
 * COLLATE explicito e COMMENT. Nao afeta dado nem consulta -- so' existe
 * para SHOW CREATE TABLE/mysqldump devolverem o que o cliente declarou.
 * Mesmo arquivo lateral por tabela que CHECK usa (dbsql_check.inc), pelo
 * mesmo motivo: acrescentar isto nao muda o layout de s_table/s_field.
 * Sem trava/transacao/cache proprios -- nada aqui e' avaliado linha a
 * linha, e quem chama ja' roda dentro do caminho de DDL, que serializa
 * mudanca de esquema por conta propria.
 *
 * `decl` guarda o TEXTO do tipo como o cliente escreveu (`enum('a','b')`,
 * `mediumint(7)`, `varchar(100)`), recortado da origem pelo lexer. E' o que
 * resolve os tipos cujo NOME o motor nao preserva: ENUM/SET viram `char(N)`
 * internamente e MEDIUMINT vira `int`, entao sem guardar a declaracao o
 * SHOW CREATE TABLE nunca conseguia devolver o que entrou. Quem emite
 * prefere `decl` quando ele existe, e cai no tipo reconstruido quando nao.
 */
typedef struct {
	Tchar field[SCHIP_NAME_SIZE];
	Tint  width;
	Tchar collate[32], comment[256];
	Tchar charset[32], decl[256];
} Tsql_colmeta_info;
Tint  Tsql_colmeta_set(Tfile *table,const Tchar *field,Tint width,const Tchar *collate,
	const Tchar *comment,const Tchar *charset,const Tchar *decl);
Tint  Tsql_colmeta_drop(Tfile *table,const Tchar *field);
Tbool Tsql_colmeta_get(Tfile *table,const Tchar *field,Tsql_colmeta_info *out);
/* Generated expressions are enforced by native writes as well as SQL.
 * get: 1 = STORED, 2 = VIRTUAL, 0 = ordinary, ERRO = invalid catalog. */
Tint Tsql_generated_get(Tfile *table,const Tchar *field,Tchar *expression,Tint size);
Tint Tsql_generated_apply(Tfile *table,Tchar *error,Tint size);
Tint Tsql_generated_virtual(Tvar *field);
Tint Tsql_generated_read(Tfile *table,Tvoid *image,Tchar *error,Tint size);
Tint Tsql_generated_flat_read(Tflat *flat);
Tvoid *Tsql_generated_disk_image(Tflat *flat,Tvoid *image,Tbool *allocated);
Tint Tsql_generated_rebuild(Tfile *source,Tfile *target,const Tchar *oldname,const Tchar *newname);
Tvoid Tsql_generated_cache_close(Tfile *table);
Tint Tsql_generated_row_equal(Tfile *table,const Tvoid *a,const Tvoid *b);
Tulong Tsql_generated_value_store(Tvar *field,const Tchar *data,Tint length,Tulong previous);
const Tchar *Tsql_generated_value_view(Tulong token,Tuint length);
Tvoid Tsql_generated_db_close(Tdb *db);
Tint Tsql_generated_key(Tkey *key,const Tvoid *image,Tvoid *output);
Tint Tsql_generated_bind(Tfile *table);
Tvoid Tsql_generated_trans_close(Tvoid *transaction);
Tint Tsql_trigger_drop(Tdb *db, const Tchar *name, Tchar *erro, Tint nerro);
Tint Tsql_trigger_drop_table(Tdb *db,const Tchar *table,Tchar *error,Tint size);
Tint Tsql_trigger_drop_if_exists(Tdb *db, const Tchar *name,
                                Tchar *erro, Tint nerro);

/** Metadado persistido de uma trigger, para SHOW/information_schema. */
typedef struct Tsql_trigger_info {
    Tchar name[SCHIP_NAME_SIZE], table[SCHIP_NAME_SIZE], definer[128], body[4096];
    Tint event, timing, order;
} Tsql_trigger_info;

/** Lista triggers na ordem em que sao executadas. */
Tint Tsql_trigger_list(Tdb *db, Tsql_trigger_info *out, Tint max);
/**
 * `UPDATE OF col[, col]` guardado como marca no inicio do corpo.
 *
 * Devolve o corpo SEM a marca e escreve as colunas em `cols` (vazio quando
 * nao ha' clausula). Quem monta `CREATE TRIGGER` para fora precisa dos dois:
 * a marca e' interna e nao e' SQL.
 */
const Tchar *Tsql_trigger_update_of(const Tchar *body, Tchar *cols, size_t ncols);
Tvoid Tsql_trigger_cache_close(Tdb *db);
Tbool Tsql_trigger_has(Tfile *table, Tint event);
/** Define a conta efetiva usada como DEFINER quando a clausula for omitida. */
Tvoid Tsql_trigger_set_user(const Tchar *account);
typedef Tint (*Tsql_trigger_authfn)(Tvoid *ctx, const Tchar *definer,
    const Tchar *database, const Tchar *table, Tint operation,
    Tchar *erro, Tint nerro);
/** Instala a verificacao de privilegios usada por comandos dentro da trigger. */
Tvoid Tsql_trigger_set_auth(Tsql_trigger_authfn fn, Tvoid *ctx);

/** Executa triggers que casam com tabela, evento e momento. */
Tint Tsql_trigger_fire(Tfile *p, Tint event, Tint timing,
                       const Tvoid *oldrec, Tvoid *newrec,
                       Tchar *erro, Tint nerro);

/** Preenche/avanca campos AUTO_INCREMENT antes de uma insercao. */
Tint Tsql_auto_increment(Tfile *p, Tchar *erro, Tint nerro);
/* auto_increment_increment/offset do MySQL, por processo. Em cluster
 * multi-mestre cada no' gera so' a sua classe (passo = nos, deslocamento =
 * no'+1) e INSERTs simultaneos em nos diferentes nao disputam o mesmo id.
 * Padrao 1/1. */
extern Tulong Tsql_auto_passo, Tsql_auto_desloc;
/** Persiste que uma coluna declarada por DDL usa AUTO_INCREMENT. */
Tint Tsql_auto_define(Tdb *db, const Tchar *table, const Tchar *field,
                      Tchar *erro, Tint nerro);
/** Remove a definicao AUTO_INCREMENT e a sequencia lateral da coluna. */
Tint Tsql_auto_undef(Tdb *db, const Tchar *table, const Tchar *field,
                     Tchar *erro, Tint nerro);

/**
 * Metadado persistido de uma coluna AUTO_INCREMENT.
 *
 * `last_value` e' o ultimo valor confirmado na sequencia lateral
 * `<tabela>.<campo>.seq`. Quando ela ainda nao existe (bases antigas ou
 * tabela criada sem insercoes), a biblioteca usa o ultimo recid fisico como
 * estimativa conservadora; `sequence_value` deixa claro para o consumidor se
 * o valor veio da sequencia real.
 */
typedef struct Tsql_auto_info {
	Tchar	table[SCHIP_NAME_SIZE], field[SCHIP_NAME_SIZE];
	Tulong	last_value;
	Tbool	sequence_value;
} Tsql_auto_info;

/** Lista as colunas AUTO_INCREMENT e o ultimo valor confirmado de cada uma. */
Tint Tsql_auto_list(Tdb *db, Tsql_auto_info *out, Tint max);
/**
 * Coluna AUTO_INCREMENT de UMA tabela, sem ler a sequencia do disco.
 *
 * Para o caminho quente do INSERT, que so' precisa saber se a tabela tem
 * gerador. 1 = tem (nome em `field`), 0 = nao tem, ERRO = falha no catalogo.
 */
Tint Tsql_auto_field(Tdb *db, const Tchar *table, Tchar *field, Tint nfield);

/*
 * Metadado de FOREIGN KEY, guardado em `<banco>/sets/fkey`.
 *
 * NAO impoe a restricao -- resolve a perda silenciosa do esquema, para que
 * `SHOW CREATE TABLE` e o mysqldump parem de devolver um esquema sem as
 * constraints que o usuario declarou. Arquivo proprio, e nao uma quarta tabela
 * de catalogo: `f_nsysfiles` esta' gravado no significado dos tableid em
 * disco, e mexer nele reinterpretaria todo banco existente.
 */
Tbool Tsql_fk_record(Tdb *db, const Tchar *tabela, const Tchar *nome,
                     const Tchar *cols, const Tchar *reftab, const Tchar *refcols,
                     const Tchar *ondel, const Tchar *onupd);
Tint  Tsql_fk_clauses(Tdb *db, const Tchar *tabela, Tchar *out, Tint nout);
Tvoid Tsql_fk_drop_table(Tdb *db, const Tchar *tabela);
/* Liga/desliga a imposicao na conexao corrente (SET FOREIGN_KEY_CHECKS). */
Tvoid Tsql_fk_checks(Tbool ligado);
Tbool Tsql_fk_deleting(Tfile *file, Trec recid); /* Linha pendente na cascata SQL corrente. */
/** Ajusta a sequencia persistida, usado pelo `setval()` de um dump PostgreSQL. */
Tint Tsql_auto_set(Tdb *db, const Tchar *table, const Tchar *field, Tulong value,
	Tchar *erro, Tint nerro);

/*
 * Tsql_lex_init / Tsql_lex_next - lexer SQL exposto
 *
 * Permite reaproveitar a tokenizacao da engine em quem precisa ler SQL sem
 * executa-lo (importador de DDL, tradutor de dialeto), em vez de manter um
 * segundo lexer em paralelo.
 *
 * `flags` aceita Tsql_lex_flg_mysql. Depois de cada Tsql_lex_next():
 *   l->cur     tipo do token
 *   l->val     texto do token, truncado em SQL_MAX_TOKLEN
 *   l->tokpos  recorte cru na origem (`l->src + l->tokpos`)
 *   l->toklen  tamanho do recorte -- use para TK_STRING/TK_HEX grandes
 */
Tvoid      Tsql_lex_init(Tsql_lex *l, Tchar *sql, Tint flags);

/*
 * Tsql_dialect_set / Tsql_dialect_get - dialeto das proximas instrucoes
 *
 * Armado por quem chama, antes de Tsql_exec*, do mesmo jeito que
 * Tsql_cancel_set e Tsql_access_set. Aceita Tsql_lex_flg_*. O default e'
 * Tsql_lex_flg_mysql: quem nunca chamar isto nao percebe diferenca.
 */
Tvoid      Tsql_dialect_set(Tint flags);
Tint       Tsql_dialect_get(Tvoid);
Tvoid      Tsql_group_concat_limit(Tulong bytes);
Tvoid      Tsql_select_limit(Tulong rows);
Tvoid      Tsql_auto_cache_close(Tdb *db);
Tsql_token Tsql_lex_next(Tsql_lex *l);

/*
 * Tsql_free - libera resultado apos uso
 */
Tvoid Tsql_free(Tsql_result *r);

/*
 * Tsql_json - retorna buffer JSON do resultado
 * Retorna "{}" em caso de erro
 * NAO liberar - pertence ao resultado, use antes de Tsql_free
 */
Tchar *Tsql_json(Tsql_result *r);

/*
 * Tsql_print - imprime resultado no stdout (debug/CLI)
 */
Tvoid Tsql_print(Tsql_result *r);

#endif /* dbsql_h */
