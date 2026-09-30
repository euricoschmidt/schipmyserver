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

/**
 * @file dbtypes.h
 * @brief Tipos fundamentais e aliases semânticos da SchipDB.
 * @ingroup types
 *
 * Este header define todos os tipos primitivos usados pela biblioteca.
 * O sistema de aliases serve a dois propósitos:
 * 1. Semântica de domínio — `Tcnpj` deixa claro que o campo armazena um CNPJ.
 * 2. Portabilidade — um alias central (`Trec`) em vez do tipo cru espalhado
 *    pelo código.
 */
#ifndef	dbtypes_h
#define	dbtypes_h		1

#include<stdio.h>
#include<stdlib.h>
#include<stdarg.h>
#include<unistd.h>
#include<time.h>
#include<sys/types.h>
#include<stdint.h>

#include<schipbase.h>	/* Tstr, Tbuf, Tchar_*, movestr, Tmem_*, log */

/** @addtogroup types
 *  @{
 */

/** @name Tipos C primitivos com aliases SchipDB */
/** @{ */
typedef	char		Tchar;   /**< Caractere / string de comprimento fixo. */
typedef	short		Tshort;  /**< Inteiro curto com sinal (16 bits). */
typedef	int		Tint;    /**< Inteiro com sinal (32 bits). */
typedef	int		Tmat;    /**< Posição em array/matrix (índice de campo). */

typedef	unsigned char	Tuchar;  /**< Byte sem sinal. */
typedef	unsigned short	Tushort; /**< Inteiro curto sem sinal (16 bits). */
typedef	unsigned int	Tuint;   /**< Inteiro sem sinal (32 bits). */
typedef	long int	Tlong;   /**< Inteiro longo com sinal (64 bits em LP64). */
typedef	unsigned long int Tulong; /**< Inteiro longo sem sinal (64 bits em LP64). */
typedef	__int128	Ti128;   /**< Inteiro de 128 bits com sinal (GCC/Clang). */
typedef	unsigned __int128 Tui128; /**< Inteiro de 128 bits sem sinal (GCC/Clang). */
typedef	pid_t		Tpid;    /**< Identificador de processo. */
/** @} */

/**
 * @name Tipo de chave de registro (Trec)
 *
 * `Trec` é o tipo da chave flat-file: o número sequencial do registro
 * no arquivo de dados. É sempre 64 bits — suporta até ~9 quintilhões de
 * registros — e coincide com o `Trec` de `schiptree.h`, que também é
 * fixo em 64 bits. Todo campo `recid` de dataset deve ser declarado como
 * `Trec`, nunca `Tint`: a biblioteca sempre trata o recid como
 * `Tflat_recid_size` bytes (`sizeof(Trec)`), independente do tipo
 * declarado na struct — um `Tint recid` desalinha silenciosamente todos
 * os campos seguintes (ver `manual/DATASET.md`, seção 1).
 */
/** @{ */
typedef	Tlong	Trec;   /**< Chave de registro (64 bits). */
typedef	Tulong	Turec;  /**< Chave de registro sem sinal (64 bits). */

typedef	Trec	Tlist; /**< Alias para `Trec` em contexto de lista encadeada. */
typedef	Trec	Tpnt;  /**< Alias para `Trec` em contexto de ponteiro de link. */
/** @} */

/** @name Tipos de domínio */
/** @{ */
typedef	void	Tvoid;   /**< Equivalente a `void` — melhora legibilidade em ponteiros de função. */
typedef	Tlong	Tfone;   /**< Número de telefone (armazenado como inteiro sem pontuação). */
typedef	Tlong	Tcnpj;   /**< CNPJ (14 dígitos), CPF (11 dígitos) ou PIS (11 dígitos). */
typedef	size_t	Toffset; /**< Offset em bytes dentro de um arquivo ou buffer. */
typedef	intptr_t  Tptr;  /**< Ponteiro como inteiro com sinal (para aritmética). */
typedef	uintptr_t Tuptr; /**< Ponteiro como inteiro sem sinal. */
typedef	unsigned char Tbyte; /**< Byte bruto (octeto). */

typedef	Tint	Tdate;   /**< Data no formato `YYYYMMDD` (ex.: 20260505 = 05/05/2026). */
typedef	Tuint	Tserial; /**< Número serial / sequência. */

typedef	float		Tfloat;  /**< Ponto flutuante de precisão simples. */
typedef	double		Tdouble; /**< Ponto flutuante de dupla precisão (8 bytes) — o tipo de `Type_double`. */
typedef	double		Tfloatd; /**< Ponto flutuante de precisão dupla. */
typedef	long double	Tfloatl; /**< Ponto flutuante de precisão estendida. */

typedef	Tuchar	Tmemo;   /**< Byte de controle de campo memo (comprimento variável). */
typedef	Tuchar	Tbit;    /**< Campo de bit (0 ou 1). */
typedef	Tshort	Type;    /**< Código numérico de tipo de dado (constante `Type_*`). */

typedef	Tchar	Tstring; /**< String de comprimento variável (terminada em NUL). */
typedef	Tchar	Temail;  /**< String de e-mail (validação automática pelo tipo). */
typedef	Tchar	Tpwd;    /**< String de senha (armazenada como hash, nunca em claro). */
typedef	Tlong	Ttime;   /**< Timestamp Unix em segundos desde 1970-01-01 00:00:00 UTC. */
typedef	Tlong	Ttimes;  /**< Timestamp com resolução de microssegundo. */

typedef	Tuchar	Tnum;    /**< Número decimal compactado sem sinal (COBOL-compatible). */
typedef	Tuchar	Tunum;   /**< Alias de `Tnum`. */
typedef	Tuint	Tip;     /**< Endereço IPv4 (32 bits, network order). */

typedef	Tuchar	Topt;    /**< Opção de enumeração (índice em array `Toptm`). */
typedef	Tuchar	Tbool;   /**< Booleano: `0` = falso, `!= 0` = verdadeiro. */
typedef	Tuchar	Tuf;     /**< Código de Unidade Federativa (UF) brasileira. */
typedef	Tuchar	Tsexo;   /**< Sexo: `Top_sexo_fem` ou `Top_sexo_masc`. */
/** @} */

/** @name Tipos de valor inteiro de largura variável */
/** @{ */
typedef	Tuchar	Tuval1;  /**< Valor sem sinal de 1 byte. */
typedef	Tushort	Tuval2;  /**< Valor sem sinal de 2 bytes. */
typedef	Tuint	Tuval4;  /**< Valor sem sinal de 4 bytes. */
typedef	Tulong	Tuval8;  /**< Valor sem sinal de 8 bytes. */
typedef	Tui128	Tuval16; /**< Valor sem sinal de 16 bytes. */

typedef	Tchar	Tval1;   /**< Valor com sinal de 1 byte. */
typedef	Tshort	Tval2;   /**< Valor com sinal de 2 bytes. */
typedef	Tint	Tval4;   /**< Valor com sinal de 4 bytes. */
typedef	Tlong	Tval8;   /**< Valor com sinal de 8 bytes. */
typedef	Ti128	Tval16;  /**< Valor com sinal de 16 bytes. */
/** @} */

/** @brief Coordenada geográfica (latitude/longitude × 1e6). @ingroup types */
typedef	struct {
	Tint	lat; /**< Latitude em microdegraus (ex.: -23556000 = -23,556°). */
	Tint	lng; /**< Longitude em microdegraus. */
} Tgeo;

/**
 * @brief Opção de menu ou enumeração com label e código.
 * @ingroup types
 *
 * Arrays de `Toptm` são usados para tabelas de opções como
 * logradouros (`Mlogrtp`), estados (`Muf`) e estado civil (`Mec`).
 * O array deve ser terminado por `{ NULL }`.
 */
/* Toptm declarado em schipbase.h (mesmo layout, tipos nativos). */

/**
 * @brief Estatísticas de desempenho de uma operação de banco de dados.
 * @ingroup core
 */
/* Tstats declarado em schiphttp.h (mesmo layout, tipos nativos). */

/** @} */ /* addtogroup types */

#define	Tstats_flg_init		0x01
#define	Tstats_flg_end		0x02
#define	Tstats_flg_json_out	0x04

/**
 * @brief Códigos de tipo de dado para campos (`s_field.type`).
 * @ingroup types
 *
 * Cada constante `Type_*` é um índice na tabela global `Types[]`,
 * que define nome, tamanho padrão, tipo SQL equivalente e
 * comportamento numérico do tipo.
 */
/*
 * VALORES EXPLICITOS, em sequencia de 0 a `Type_max`.
 *
 * `s_field.type` e' GRAVADO EM DISCO no catalogo de cada banco. O numero, e
 * nao o nome, e' o que sobrevive -- entao inserir ou REMOVER uma entrada no
 * meio renumera todas as seguintes e faz todo banco existente ser lido
 * errado: um `Type_char` voltaria como `Type_rec`, em silencio.
 *
 * Estao escritos um a um por isso: para que a renumeracao seja uma decisao
 * VISIVEL no diff, e nao um efeito colateral de mexer na lista.
 *
 * Enquanto nao houver banco em producao, remover um tipo e renumerar e'
 * livre -- foi o que se fez ao trocar o formato de armazenamento. A partir
 * do momento em que houver, a regra passa a ser: some o nome, o numero fica
 * VAGO, e nenhum outro se desloca.
 */
enum {
	Type_void=0, /**< Sem tipo / sentinela de fim de array. */
	Type_double=1, /**< Ponto flutuante de dupla precisão. */
	Type_unum=2,   /**< Numérico sem sinal compactado (COBOL PIC 9 COMP). */
	Type_num=3,    /**< Numérico com sinal compactado. */
	Type_uval=4,   /**< Inteiro sem sinal (1, 2, 4 ou 8 bytes conforme `size`). */
	Type_val=5,    /**< Inteiro com sinal (1, 2, 4 ou 8 bytes conforme `size`). */
	Type_ubyte=6,  /**< Byte sem sinal. */
	Type_byte=7,   /**< Byte com sinal. */
	Type_ushort=8, /**< Inteiro curto sem sinal (16 bits). */
	Type_short=9,  /**< Inteiro curto com sinal (16 bits). */
	Type_uint=10,   /**< Inteiro sem sinal (32 bits). */
	Type_int=11,    /**< Inteiro com sinal (32 bits). */
	Type_ulong=12,  /**< Inteiro longo sem sinal (64 bits). */
	Type_long=13,   /**< Inteiro longo com sinal (64 bits). */
	Type_ui128=14,  /**< Inteiro de 128 bits sem sinal. */
	Type_i128=15,   /**< Inteiro de 128 bits com sinal. */
	Type_date=16,   /**< Data no formato `YYYYMMDD`. */
	Type_time=17,   /**< Data e hora empacotadas: `YYYYMMDD * 1000000 +
	                     HHMMSS` (ver `TTIME_MAKE` em dbtime.h).
	                     *
	                     * **NAO e' epoch Unix.** O comentario anterior dizia
	                     * "segundos desde 1970-01-01", que convida a gravar
	                     * `time(0)` no campo -- e o valor entra sem erro,
	                     * porque e' um inteiro valido, so' que representando
	                     * uma data absurda. Use `Ttime_now()`, nunca `time(0)`. */
	Type_times=18,  /**< Mesma representacao de #Type_time; difere so' na
	                     apresentacao (a TUI o mostra por extenso). */
	Type_rec=19,    /**< Chave de registro (@ref Trec). */
	Type_char=20,   /**< String de comprimento fixo (padding com espaços). */
	Type_string=21, /**< Campo de N bytes CRUS, sem terminador -- o `PIC X(n)`
	                     do COBOL.
	                     *
	                     * NAO confundir com #Type_char, que tambem e' fixo mas
	                     * e' tratado como STRING C: preenchido com espacos,
	                     * comparado por `strcmp`, e reconhecido por
	                     * `Tchar_like()`. `Type_string` nao entra ali -- ele le'
	                     * e escreve exatamente `f.size` bytes, seja qual for o
	                     * conteudo, inclusive 0x00.
	                     *
	                     * O comentario anterior dizia "comprimento variável
	                     * (terminada em NUL)", que esta' errado nos dois pontos
	                     * e convidava a remove-lo como redundante com o
	                     * #Type_varchar. E' o unico tipo que representa um
	                     * campo COBOL de largura fixa. */
	Type_memo=22,   /**< Texto longo armazenado em arquivo separado. */
	Type_bit=23,    /**< Campo de bit (booleano 0/1). */
	Type_opt=24,    /**< Enumeração (índice em array `Toptm`). */
	Type_bool=25,   /**< Booleano S/N. */
	Type_comp=26,   /**< COBOL COMP/COMP-4: binário big-endian com sinal, `size` = bytes. */
	/*
	 * FAMILIA DE COMPRIMENTO VARIAVEL (ocupa vagas liberadas acima).
	 *
	 * O registro guarda um cabecalho fixo e pequeno -- deslocamento no
	 * arquivo `<tabela>.<campo>.var`, comprimento total, e um PREFIXO
	 * INLINE. Valor que cabe no prefixo nunca toca o arquivo externo, que e'
	 * o caso da esmagadora maioria (medido no Zabbix: `key_` declarado
	 * 2048 tem MAXIMO 190 em todo o banco, e 93% cabem em 64 bytes).
	 *
	 * Um tipo por familia em vez de um so' com flag: o avaliador ja' desvia
	 * por `f.type` em toda parte, entao separar sai de graca no despacho e
	 * evita um teste extra no caminho quente.
	 *
	 * `Type_char` NAO e' legado: continua sendo o `CHAR(n)` do SQL, que e'
	 * fixo por definicao. Quem vira variavel e' VARCHAR, TEXT, BLOB e JSON.
	 */
	Type_varchar=27,  /**< Texto de comprimento variavel (VARCHAR, TEXT). */
	Type_varbin=28,   /**< Binario de comprimento variavel (BLOB). */
	Type_varjson=29,  /**< JSON validado/canonicalizado, comprimento variavel. */
	/*
	 * Tipo acrescentado com banco em producao (subspace/observium, 0.3.89):
	 * a regra e' NUNCA renumerar os anteriores, so' somar o proximo numero
	 * livre. `Tinterval` (dbtypes.h) e' fixo, 16 bytes -- meses/dias/
	 * microssegundos --, entao nao precisa da familia de comprimento
	 * variavel de cima.
	 */
	Type_interval=30, /**< INTERVAL do PostgreSQL: meses+dias+microssegundos (`Tinterval`). */
	Type_timetz=31,   /**< TIME WITH TIME ZONE do PostgreSQL (`Ttimetz`). */
	/*
	 * TIMESTAMP/DATETIME com fracao de segundo real e TIMESTAMPTZ, aditivo
	 * na mesma regra do bloco acima. NAO reaproveita Type_time/Type_times
	 * (17/18, que continuam servindo todo dado ja gravado em producao,
	 * sem fracao e sem fuso) nem o truque de Type_long+marcador que TIME
	 * usa -- e' um Ttype proprio porque precisa ser distinguivel em
	 * CAST/information_schema/OID sem ambiguidade. Fisicamente um Tlong
	 * puro (microssegundos desde o epoch Unix, UTC), sem struct nova.
	 */
	Type_timestamp=32, /**< TIMESTAMP/DATETIME com fracao (0-6) e TIMESTAMPTZ opcional (`f.dec`, ver TVAR_TIMESTAMP_TZ em dbvar.h). */

	Type_max = 33  /**< Sentinela: total de tipos, e tamanho de `Types[]`. */
};

enum {
	f_table,
	f_field,
	f_index
};

enum {
	f_table_recid,
	f_table_lkm,
	f_table_type,
	f_table_nf,
	f_table_id,
	f_table_rel,
	f_table_Ltfield
};

enum {
	f_field_recid,
	f_field_cdfile,
	f_field_index,
	f_field_type,
	f_field_size,
	f_field_dec,
	f_field_name,
	f_field_rel,
	f_field_mat,
	f_field_tableid
};

#pragma pack(1)

/** @brief Tipos de Tabela: flags de armazenamento (combine com OR). @ingroup core */
#define	Report	0x0001 /**< Tabela de relatório (somente leitura estruturada). */
#define	Binary	0x0002 /**< Arquivo binário de chave numérica sequencial. */
#define	Flat	0x0004 /**< Flat-file simples sem índice de chave. */
#define	Indexed	0x0008 /**< Flat-file com índice de árvore de chaves. */
#define Blob	0x0010 /**< Armazenamento de objetos binários encadeados. */
#define	Auto	0x0020 /**< Criação automática de registro pai no link. */
#define	Ls	0x0040 /**< Sistema: tabela de metadados (schema). */
#define	Ld	0x0080 /**< Sistema: tabela de dados de link. */
#define	Lu	0x0100 /**< Sistema: tabela de usuários. */
#define	Raw	0x0200 /**< Modificador de #Binary: arquivo EXTERNO, cru — sem header no
                        arquivo de dados (offset 0), sem recid no registro e sem lista
                        encadeada. Serve para ler/gravar in-place um flat-file de outra
                        arquitetura (COBOL RECFM=F, por exemplo). A contagem de registros
                        vem de `st_size / recsize`; os índices continuam em `.idx` proprio,
                        entao da para indexar sem tocar no arquivo de origem. */
#define Nullmap 0x0400 /**< Registro possui bitmap SQL NULL no final. Os offsets dos campos nao mudam. */
#define CompactVarchar 0x0800 /**< Varchar compacto: colunas sem indice tem inl=0 (12 bytes); colunas com indice tem inl=16 (28 bytes). */

/**
 * @brief Metadados de uma tabela armazenados no schema do banco.
 * @ingroup core
 *
 * Esta estrutura espelha o layout físico da tabela de schema `table`
 * em disco. Cada tabela do banco possui um registro `s_table` correspondente.
 */
#define SCHIP_NAME_BYTES 64
#define SCHIP_NAME_SIZE (SCHIP_NAME_BYTES + 1)
typedef	struct {
	Trec	recid;      /**< Chave primária do registro de schema. */
	Tshort	lkm;        /**< Número de dígitos de exibição da chave primária. */
	Tshort	type;       /**< Flags de tipo de armazenamento (ver `Report`, `Flat`, `Indexed`, etc.). */
	Tshort	nf;         /**< Número de campos da tabela. */
	Tchar	id[SCHIP_NAME_SIZE]; /**< Nome completo; catalogo v2 (conversao offline). */
	Tchar	rel[64];    /**< Descrição legível (exibida em relatórios e formulários). */
	Tlist	ptfield[2]; /**< Ponteiros de lista encadeada para os campos no schema. */
} s_table;

/**
 * @brief Metadados de um campo armazenados no schema do banco.
 * @ingroup fields
 *
 * Esta estrutura espelha o layout físico da tabela de schema `field`
 * em disco. Cada campo de cada tabela possui um registro `s_field`.
 */
typedef	struct {
	Trec	recid;       /**< Chave primária do registro de schema. */
	Tshort	cdfile;      /**< Código da tabela relacionada (para campos `Pt` e `Lt`). */
	Tshort	index;       /**< Flags de atributo do campo (ver `Ix`, `Pt`, `Lt`, `Nn`, etc.). */
	Type	type;        /**< Tipo de dado (constante `Type_*`). */
	Tint	size;         /**< Tamanho em unidades do tipo (bytes para `Type_char`, dígitos para `Type_val`).
	                      *
	                      * `Tint` e nao `Tshort`: com 16 bits o teto era 32767
	                      * (ou 65535 sem sinal), e isso nao expressa
	                      * `MEDIUMBLOB` (16 MB) nem `LONGBLOB`/`LONGTEXT`
	                      * (4 GB) do MySQL -- um BLOB grande virava largura
	                      * negativa no catalogo.
	                      *
	                      * MUDA O LAYOUT DE `s_field`, que e' gravado em
	                      * disco: tudo que vem depois (`dec`, `name`, `rel`,
	                      * `mat`, `tableid`, `pttable`) desloca. Banco criado
	                      * antes disto NAO e' legivel -- decisao deliberada,
	                      * tomada junto com a troca para o formato de
	                      * comprimento variavel, para quebrar o formato UMA
	                      * vez so'. */
	Tchar	dec;         /**< Número de casas decimais (para `Type_val`, `Type_double`). */
	Tchar	name[SCHIP_NAME_SIZE]; /**< Nome completo; catalogo v2. */
	Tchar	rel[64];     /**< Descrição legível (cabeçalho de coluna em relatórios). */
	Tmat	mat;         /**< Número de elementos se campo array (1 = escalar). */
	Tshort	tableid;     /**< Índice da tabela proprietária em `db->i`. */
	Tpnt	pttable[2];  /**< Ponteiros de lista encadeada no schema. */
} s_field;
#define SCHIP_INDEX_MAX_FIELDS 32
typedef struct {
	Trec recid;
	Tshort tableid;
	Tchar unique, nfields; /* bit 0 = UNIQUE; bit 1 = explicit varlen prefix; bits 5/6 = index width. */
	Tshort field[SCHIP_INDEX_MAX_FIELDS], prefix[SCHIP_INDEX_MAX_FIELDS];
	Tchar name[SCHIP_NAME_SIZE];
} s_index;
/* Catalog v3: 205 bytes (v2: 93). Requires offline index32 conversion.
 * The recid/tableid/flags offsets and physical index models are unchanged. */
#define Tindex_model32 0x20
#define Tindex_model64 0x40
#define Tindex_model_mask 0x60
#define Tindex_explicit_prefix 0x02
#define Tindex_unique(d) (((d)->unique & 1) != 0)
#define Tindex_widefield(d,i) (Tindex_unique(d)||(((d)->unique&Tindex_explicit_prefix)&&(d)->prefix[i]>0))
#define Tindex_model(d) ((d)->unique & Tindex_model_mask)
typedef	struct {
	Trec	bsize,
		first,
		last;
	Tchar	buf[0];
	} s_blob;
/*
 * Cabecalho, DENTRO do registro, de um campo de comprimento variavel.
 *
 * Vem seguido de `inl[]` -- o prefixo inline, cujo tamanho sai de
 * `Tvarlen_inline(f.size)`. O conteudo so' vai para o arquivo externo
 * `<tabela>.<campo>.var` quando NAO cabe no prefixo; nesse caso `off` aponta
 * para la' e o prefixo guarda os primeiros bytes assim mesmo, para que
 * comparacao, ordenacao e indice de prefixo resolvam sem I/O.
 *
 * `len` e' sempre o comprimento TOTAL, esteja o valor inline ou nao -- e' o
 * que torna `LENGTH()` gratuito (o BLOB antigo erra justamente isso: devolve
 * o tamanho da struct, nao do conteudo).
 */
#pragma pack(1)
typedef struct {
	Tulong	off;    /**< Deslocamento no arquivo externo; 0 = cabe inline. */
	Tuint	len;    /**< Comprimento total do conteudo, em bytes. */
	Tchar	inl[0]; /**< Prefixo inline. */
	} Tvarlen;
#pragma pack()

/** Bytes de prefixo inline de um campo variavel de largura declarada `n`. */
/*
 * `n` negativo nao pode virar prefixo negativo: `s_field.size` e' Tshort COM
 * SINAL, entao uma largura acima de 32767 chega aqui como numero negativo, e
 * sem o piso o campo teria tamanho fisico menor que o proprio cabecalho.
 */
#define	Tvarlen_inline(n)	((n) <= 0 ? Tvarlen_inline_max : \
				 ((n) < Tvarlen_inline_max ? (Tint)(n) : Tvarlen_inline_max))
/*
 * 64 bytes: medido no Zabbix real, cobre 93% de `key_`, 98,5% de `name` e de
 * `url`. Subir isto engorda TODA linha; descer manda mais valores para o
 * arquivo externo. E' o unico parametro de ajuste do formato.
 */
#define	Tvarlen_inline_max	64
/** Tamanho FISICO do campo no registro. */
#define	Tvarlen_size(n)		((Tint)sizeof(Tvarlen) + Tvarlen_inline(n))
/** Bytes de prefixo inline respeitando CompactVarchar na tabela do campo. */
#define	Tvarlen_field_inline(v)	((v) && (v)->owner && ((v)->owner->t.type & CompactVarchar) ? \
				 (((v)->f.index & Ix) ? ((v)->f.size < 16 ? (Tint)(v)->f.size : 16) : 0) : \
				 Tvarlen_inline((v)->f.size))
/** Tamanho FISICO do campo no registro considerando a tabela proprietaria. */
#define	Tvarlen_size_field(v)	((Tint)sizeof(Tvarlen) + Tvarlen_field_inline(v))

/**
 * Declaracao de um campo variavel numa struct de dataset.
 *
 * Existe para o `dbschip-admin -o dataset` emitir algo que COMPILE e cujo
 * `sizeof` bata com o registro. Sem isto o gerador escrevia o nome do tipo da
 * engine ("varchar") como se fosse tipo C, e o arquivo nem compilava.
 *
 *     Tvarlen_field(2048)	s;	// varchar(2048)
 */
/*
 * Teto do que `Tvar_tochar` materializa de um campo variavel.
 *
 * O contrato do `Tvar_tochar` e' escrever num buffer que o chamador
 * dimensionou por `inputsize`, e num LONGBLOB isso seria gigabytes -- copiar
 * o valor inteiro estourava o buffer de 32 KB do callback de linha e
 * derrubava o worker. Quem precisa do conteudo COMPLETO usa `Tvarlen_read`,
 * que cresce um Tbuf: e' o que o servidor faz para mandar ao cliente.
 */
#define	Tvarlen_tochar_max	32767

/*
 * Teto da chave de um indice UNICO sobre campo de comprimento variavel.
 *
 * A chave e' buffer de tamanho FIXO em cada no' da arvore, entao um UNIQUE
 * sobre LONGTEXT nao cabe. Ate' aqui a unicidade e' exata; acima o DDL
 * recusa em vez de prometer o que nao cumpre.
 */
#define	Tkey_varlen_max		1024

#define	Tvarlen_field(n)	struct { Tvarlen h; Tchar inl[Tvarlen_inline(n)]; }

#pragma pack()
#define	Type_addr_size		100
#define	f_nsysfiles		3

#define	ESC		27
#define	LF		10
#define	CR		13
#define	BS		8

#define	ERRO		(-1)
#define	MAX_SIZE_ARG	1024

#define	MAX_NAME_DB	32
#define	MAX_NAME_TBL	SCHIP_NAME_SIZE
#define	MAX_NAME_FIELD	SCHIP_NAME_SIZE
#define	MAX_NAME_FILE	32
#define	MAX_PATH_DBNAME	256
#define	MAX_NAME_DESC	64
#define	MAXGD		9
#define	TOT_UFS		28

typedef	struct {
	Tuchar	b0	:1;
	Tuchar	b1	:1;
	Tuchar	b2	:1;
	Tuchar	b3	:1;
	Tuchar	b4	:1;
	Tuchar	b5	:1;
	Tuchar	b6	:1;
	Tuchar	b7	:1;
	} Tbit1;

typedef	struct {
	Tuchar	b0	:2;
	Tuchar	b1	:2;
	Tuchar	b2	:2;
	Tuchar	b3	:2;
	} Tbit2;

typedef	struct {
	Tuchar	b0	:4;
	Tuchar	b1	:4;
	} Tbit4;
	
typedef	union {
	Tuchar	a;
	Tbit1	d;
	Tbit2	c;
	Tbit4	b;
	} Tbits;

typedef	union {
	Tchar	s1[2];
	Tshort	s2;
	Tuchar	u1[2];
	Tushort	u2;
	} Tunion2;

typedef	union {
	Tchar	s1[4];
	Tshort	s2[2];
	Tint	s4;
	Tuchar	u1[4];
	Tushort	u2[2];
	Tuint	u4;
	} Tunion4;

typedef	union {
	Tchar	s1[8];
	Tshort	s2[4];
	Tint	s4[2];
	Tlong	s8;
	Tuchar	u1[8];
	Tushort	u2[4];
	Tuint	u4[2];
	Tulong	u8;
	} Tunion8;
typedef union {
	Tchar	s1[16];
	Tshort	s2[8];
	Tint	s4[4];
	Tlong	s8[2];
	Ti128	s16;
	Tuchar	u1[16];
	Tushort	u2[8];
	Tuint	u4[4];
	Tulong	u8[2];
	Tui128	u16;
	} Tunion16;

/* Tstr e Tbuf agora vivem na libschipbase (schipbase.h, incluido no topo
   deste header). Os campos e o layout sao identicos; a diferenca e' que la
   estao declarados com tipos nativos do C, sem depender destes aliases. */

typedef	struct {
	Tshort	flg;
	Tchar	*str;
	} Tflg;

typedef	struct {
	Tchar	*uf;
	Tint	cep1,
		cep2;
	Tchar	cod,
		*desc;
	} Tsuf;

#pragma	pack(1)

typedef	struct {
	Trec	bsize,
		first,
		last;
	Tchar	buf[0];
	} Tblob;
	
typedef	struct {
	Tint	cepid;
	Topt	logrtp;
	Tchar	logr[40];
	Tushort	num,
		cmpl;
	Tchar	bairro[20];
	Tlong	tel;
	} Taddr2;
	
typedef	struct {
	Tint	cepid;
	Tushort	num;
	Topt	cmpltp;
	Tushort	cmpl;
	} Taddr;

typedef	struct	{
	Tshort	grd[MAXGD];
	Tint	qtd;
	} Tgrd;

typedef	struct	{
	Tshort	grd[MAXGD];
	Tlong	qtd;
	} Tgrdl;

typedef	struct {
	Tint	grd[MAXGD];
	Tlong	qtd,
		val;
	} Tgrdt;

/**
 * @brief Duração de INTERVAL do PostgreSQL: meses, dias e microssegundos
 * separados, na mesma partição de 3 campos que o PostgreSQL real usa.
 *
 * Meses ficam fora de dias/microssegundos de propósito: "1 month" não tem
 * tamanho fixo (28 a 31 dias), e converter para um número fixo de dias já
 * na entrada dá resultado errado em fevereiro. `days` também fica separado
 * de `micros` pelo mesmo motivo do PostgreSQL real: seriam equivalentes
 * SE todo dia tivesse exatamente 86400 segundos, o que não é diferença que
 * este servidor calcula (não há fuso horário com horário de verão aqui),
 * mas mantém os componentes fiéis ao que o cliente declarou -- "1 day" e
 * "24:00:00" não são a mesma coisa para EXTRACT nem para o dump/restauração.
 * 16 bytes, sem padding (Tint 4 + Tint 4 + Tlong 8).
 */
typedef struct {
	Tint	months,
		days;
	Tlong	micros;
	} Tinterval;

/**
 * @brief `TIME WITH TIME ZONE` do PostgreSQL: hora local mais o deslocamento
 * declarado, em segundos a leste de UTC (negativo a oeste).
 *
 * NÃO é o mesmo campo de `TIMESTAMP WITH/WITHOUT TIME ZONE` -- esse fuso é
 * absorvido e descartado no DDL (o servidor não guarda fuso por linha para
 * TIMESTAMP, e o pg_dump já grava no fuso da sessão). `TIME WITH TIME ZONE`
 * é o caso em que faltaria uma DATA para converter para UTC, então o
 * deslocamento tem de viver COM o valor. 16 bytes por alinhamento de
 * `Tlong` dentro do struct (Tlong 8 + Tint 4, arredondado para múltiplo de
 * 8); os 4 bytes finais não são usados.
 */
typedef struct {
	Tlong	micros;
	Tint	zone;
	} Ttimetz;

typedef	struct {
	Tchar	flg,
		cor;
	Trec	key;
	Tuchar	rec[0];
	} Titens;
typedef	struct {
	Tchar	flg,
		cor;
	Tlong	key;
	Tuchar	rec[0];
	} Titensl;
	
typedef	struct {
	Tbool	flg;
	Tshort	h[2];
	Tshort	p[3][2];
} Thor;
#pragma	pack()

typedef	struct	Tdb	Tdb;
typedef	struct	Treport	Treport;
typedef	struct	Tvar	Tvar;
typedef	struct	Tfile	Tfile;
typedef	struct	Tflat	Tflat;
typedef	struct	Tkey	Tkey;
typedef	struct	Tflow	Tflow;

typedef union {
	Tvoid	*v;
	Tfile	*p;
	Tdate	*d;
	Ttimes	*ts;
	Ttime	*tm;
	Tchar	*c;
	Tuchar	*uc;
	Tshort	*s;
	Tushort	*us;
	Trec	*r;
	Tint	*i;
	Tuint	*ui;
	Tlong	*l;
	Tulong	*ul;
	Tfloat	*f;
	Tfloatl *fl;
	/*
	 * `Type_double` ocupa 8 bytes (Types[].size = 8), que e' `double`. Nao
	 * havia membro para ele: `f` e' `float` (4) e `fl` e' `long double`
	 * (16 no x86-64). Ler o campo por `fl` invade 8 bytes alem do registro.
	 */
	Tdouble	*dbl;
	Tbits	*b;
	Tblob	*blob;
	Tgrd	*g;
	Tgrdl	*gl;
	Tgrdt	*gt;
	Taddr2	*a2;
	Taddr	*a;
	Titens	*it;
	Tvar	*t;
	Ti128	*i128;
	Tui128	*ui128;
	Tinterval *iv;
	Ttimetz	*tz;
	Tptr	cd;
	} Ttype;
/**
 * @brief Uma FOREIGN KEY declarada, como o dataset a descreve.
 *
 * Espelha uma linha do catalogo `<banco>/sets/fkey`, que e' onde a restricao
 * vive -- ela NAO cabe em `s_field`/`s_index`, e por isso nao viajava no
 * dataset. Vetor terminado por `tabela == NULL`. `cols`/`refcols` vao como o
 * catalogo os guarda (com crase); `ondel`/`onupd` sao a acao sem o `ON
 * DELETE`/`ON UPDATE`, ou NULL/"" quando nao ha'.
 */
typedef	struct {
	Tchar	*tabela,
		*nome,
		*cols,
		*reftab,
		*refcols,
		*ondel,
		*onupd;
	} s_fkey;
typedef	struct {
	Tfile	**p;
	Tvoid	**r,
		**d,
		**o,
		**t;
	Tchar	*m;
	/* Vem depois de `m` de proposito: dataset antigo, gerado sem este campo,
	 * continua compilando e deixa `fk` em NULL -- nenhuma FK a aplicar, que
	 * e' exatamente o comportamento de antes. */
	s_fkey	*fk;
	} Tfdata;
typedef	struct {
	Tchar	*name,
		*sqlname,
		numeric,
		lsb;
	Toptm	*m;
	Tshort	size,
		inputsize;
	Tint	(*funcao)(Tvar *, Tchar *, Tint, Tint);
	Tchar	init;
	} Tdtype;

Tshort	MakeDirPath(Tshort, Tchar *, Tchar *, ...);

// Universal event_flags dblib

#define	Xml_tabs		0x01
#define	Xml_type		0x02
#define	Event_noalloc		0x04
#define	Html_type		0x08

// End flags define

#define	MAX_TAGLEN		1024
#define	MAX_TAGDATALEN		16384
#define	MAX_NSLEN		32

Tint	OpenFormat(Tint, char *, ...);

#define	OpenAppend(args...)		OpenFormat(O_CREAT | O_RDWR | O_APPEND, ## args)
#define	OpenCreat(args...)		OpenFormat(O_CREAT | O_RDWR, ## args)
#define OpenOutput(...)			OpenFormat(O_CREAT | O_TRUNC | O_RDWR, __VA_ARGS__)
#define	OpenIO(args...)			OpenFormat(O_RDWR, ## args)
#define	OpenInput(args...)		OpenFormat(O_RDONLY, ## args)
#define	OpenTmp(a)			mkstemp(InitStrTmp(a))

/* Tbuf_* declarado em schipbase.h */
Tvoid	Tdb_free(Tvoid **);
Tshort	Tflg_type(Tchar *, Tshort);
Tshort	Tflg_index(Tchar *, Tshort);

#endif
