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

#ifndef	dbvar_h
#define	dbvar_h		1

#include<dbtypes.h>

/* Textual SQL declarations use the otherwise unused decimal-scale byte.
 * Zero remains the legacy/unspecified declaration. No disk layout change. */
#define Tvar_sql_varchar 1
#define Tvar_sql_text    2
#define Tvar_sql_array_int 3
#define Tvar_sql_array_long 4
#define Tvar_sql_array_text 5
#define Tvar_sql_array_double 6
#define Tvar_sql_array_bool 7
#define Tvar_sql_array_decimal 8
#define Tvar_sql_array_short 9
#define Tvar_sql_record 10
#define Tvar_sql_name 11
#define Tvar_sql_json_text 12
#define Tvar_sql_pg_json 13
/* Result descriptor only: fixed CHAR propagated from an existing column. */
#define Tvar_sql_result_char 14
/* Computed REPEAT result: size is its maximum encoded byte width. */
#define Tvar_sql_result_repeat 15
/* Versioned textual key semantics in the unused high bits of the textual
 * declaration byte. Zero preserves existing catalogs and binary index files.
 * Only CHAR/VARCHAR use these bits; numeric scale is never masked. */
#define Tvar_text_decl(v) ((v)->f.dec & 31)
#define Tvar_collation(v) (((v)->f.type==Type_varchar||(v)->f.type==Type_char)?(((unsigned char)(v)->f.dec>>5)&3):0)
#define Tvar_collation_bin 1
#define Tvar_collation_uca400 2
/* Signed int64 microseconds. Only Type_long with these markers is SQL TIME.
 * Ordinary legacy integers retain marker zero and their original meaning. */
#define Tvar_sql_time_base 32
#define Tvar_sql_pg_time_base 48
#define TVAR_SQL_TIME(v) ((v) && (v)->f.type==Type_long && (((v)->f.dec>=32&&(v)->f.dec<=38)||((v)->f.dec>=48&&(v)->f.dec<=54)))
#define TVAR_TIME_PRECISION(v) ((v)->f.dec&7)
#define TVAR_TIME_FLAGS(v) ((v)->f.dec>=48?Tsql_time_postgres:Tsql_time_mysql)

/* Type_timestamp e' um Ttype proprio (nao reaproveita Type_long como TIME
 * faz), entao nao precisa de um range magico so' para se distinguir de um
 * inteiro comum -- f.type==Type_timestamp ja' desambigua. `.dec` guarda so'
 * precisao (0-6) e o marcador "e' TIMESTAMPTZ" (base 16, cabe com folga:
 * TIME ja' usa ate' 54 no mesmo campo Tchar). */
#define Tvar_sql_timestamptz_base 16
#define TVAR_TIMESTAMP_PRECISION(v) ((v)->f.dec&7)
#define TVAR_TIMESTAMP_TZ(v) ((v)->f.dec>=Tvar_sql_timestamptz_base)
/* TIMESTAMP do MySQL (bit 8, nunca junto do marcador de TIMESTAMPTZ): o valor
 * gravado e' o instante UTC, lido e escrito no fuso da sessao (Tsql_tz_*).
 * Sem o bit, o mesmo tipo e' DATETIME: hora de parede, sem conversao. */
#define Tvar_sql_timestamp_mysql 8
#define TVAR_TIMESTAMP_MYSQL(v) ((v)->f.dec<Tvar_sql_timestamptz_base&&((v)->f.dec&Tvar_sql_timestamp_mysql))

/* Byte length of a UTF-8 prefix containing at most `characters` codepoints.
 * Validates the complete input; ERRO for malformed UTF-8. */
Tint Tvar_utf8_prefix(const Tchar *text, Tint characters);

typedef struct	Tvar {
	s_field	f;
	Toptm	*m;
	Tshort	(*menu)(Tfile *, Tvar *),
		fieldpos;
	/* Runtime widths must represent the 32-bit catalog declaration. This
	 * changes the public ABI, not the persisted s_field/row format. */
	Tint	size,
		inputsize;
	Tshort	flg,
		slen,
		lin,
		col,
		(*var_func)(Tfile *, Tvar *, Tshort);
	Tchar	numeric,
		lsb,
		initflg;
	Tfile	*p;
	Tkey	*k;
	Ttype	rec,
		def,
		old,
		tmp;
	Tmat	matpos;
	Tint	perms,
		offset,
		(*funcao)(Tvar *, Tchar *, Tint, Tint);
	/* Tabela que possui fisicamente o campo. `p` pode apontar para a tabela
	 * referenciada por um Pt, portanto nao serve para localizar o bitmap NULL. */
	Tfile	*owner;
	/**
	 * Descritor do arquivo `<tabela>.<campo>.var`, aberto sob demanda.
	 *
	 * ERRO = ainda nao aberto. Fica aberto enquanto a tabela estiver aberta:
	 * abrir e fechar a cada valor lido custava duas syscalls por linha numa
	 * varredura -- e passou a pesar tambem na montagem de chave de indice
	 * UNICO, que le' o valor completo.
	 *
	 * `Tvarlen_compact` renomeia o arquivo por cima; quem tiver descritor
	 * antigo ficaria lendo o inode apagado. Por isso a compactacao INVALIDA
	 * este campo (`Tvarlen_fdclose`) antes de renomear.
	 */
	Tint	varfd;
	/**
	 * @name DEFAULT da coluna, vindo do dataset
	 *
	 * O valor vai como TEXTO e e' aplicado uma unica vez, na criacao do banco
	 * (Tdb_new), pelo mesmo Tvar_fromchar() que o import de SQL usa -- nao ha'
	 * um segundo codificador. Depois disso o default vive na imagem `.def`.
	 *
	 * `d == NULL` e `dnull == 0` significam "coluna sem DEFAULT declarado", que
	 * NAO e' a mesma coisa que `DEFAULT NULL`: este ultimo liga `dnull` e acende
	 * o bit da coluna no bitmap, que fica fora da struct s_<banco>_<tabela> e
	 * por isso nao caberia num inicializador de registro.
	 * @{ */
	Tchar	*d;
	Tchar	dnull;
	/** @} */
	/* Valor varlen usado somente por comparacoes/indices temporarios de SQL.
	 * Nunca aponta para o arquivo persistente `.var`. */
	Tbuf	*var_tmp;
	Tvoid	*varmap;
	size_t	varmap_size;
	} Tvar;
	
#define	Tvar_flg_null		0x00000000
#define	Tvar_flg_rec		0x00000001
#define	Tvar_flg_def		0x00000002
#define	Tvar_flg_old		0x00000004
#define	Tvar_flg_tmp		0x00000008
#define	Tvar_flg_bufmask	0x0000000f

#define	Tvar_flg_deep		0x00000010
#define	Tvar_flg_inputsize	0x00000020
#define	Tvar_flg_display	0x00000040
#define	Tvar_flg_fix		0x00000080
#define	Tvar_flg_check		0x00000100
#define	Tvar_flg_size		0x00000200
#define	Tvar_flg_test		0x00000400
#define	Tvar_flg_input		0x00000800
#define	Tvar_flg_padding	0x00001000
#define	Tvar_flg_inputsignal	0x00002000
#define	Tvar_flg_inputalfa	0x00004000
#define	Tvar_flg_input_cr	0x00008000
#define	Tvar_flg_input_clear	0x00010000
#define	Tvar_flg_input_pwd	0x00020000
#define	Tvar_flg_input_dtmin	0x00040000
#define	Tvar_flg_input_dtmax	0x00080000
#define	Tvar_flg_input_ano	0x00100000
#define	Tvar_flg_input_anomes	0x00200000
#define	Tvar_flg_input_nozeros	0x00400000
#define	Tvar_flg_input_rigth	0x00800000
#define	Tvar_flg_input_crypt	0x01000000

#define	Tvar_flg_notfound	(-2)
#define	Tvar_flg_matpos		(-1)
	
#define	Tmenu_flg_grid		0x0001
#define	Tmenu_flg_keyret	0x0002
#define	Tmenu_flg_update	0x0004
#define	Tmenu_flg_detail	0x0008
#define	Tmenu_flg_master	0x0010
#define	Tmenu_flg_edit		0x0020
#define	Tmenu_flg_pinta		0x0040
#define	Tmenu_flg_keys_alpha	0x0100
#define	Tmenu_flg_keys_numeric	0x0200
#define	Tmenu_flg_md		(Tmenu_flg_master | Tmenu_flg_detail)
	
#define	FLG_FUNC_INIT	0x0001
#define	FLG_FUNC_OFF	0x0002
#define FLG_FUNC_ON	0x0004
#define	FLG_FUNC_OUT	0x0008
#define	FLG_FUNC_END	0x0010
#define	FLG_FUNC_TAB	0x0020
#define	FLG_FUNC_CONF	0x0040
#define	FLG_FUNC_MENU	0x0080
	
#define	CHECK_CNPJ	0x15
#define	CHECK_CPF	0x21
#define	CHECK_PIS	0x41
	
#define	MODE_CHANGED		0x0010
#define	MODE_COMPARE		0x0020
#define	MODE_CNF		0x0040
#define	MODE_JUST		0x0080
#define	MODE_SKIP		0x0100
#define	MODE_NONFIELDS		0x0200
#define	MODE_CONFRET		0x0400
#define	MODE_ESPECIAL		0x0800
#define	MODE_RONLY		0x1000
#define	MODE_DECLARED		0x2000
#define	MODE_STATIC		0x8000
	
#define	Tvar_perms_inc		0x00000001
#define	Tvar_perms_alt		0x00000002
#define	Tvar_perms_exc		0x00000004
#define	Tvar_perms_con		0x00000008
#define	Tvar_perms_reverse	0x00000010
#define	Tvar_perms_copy		0x00000020
#define	Tvar_perms_invisible	0x00000040
#define	Tvar_perms_remark	0x00000080
#define	Tvar_perms_fields	0x00000100
#define	Tvar_perms_lock		0x00000200
#define	Tvar_perms_save		0x00000400
#define	Tvar_perms_restore	0x00000800
#define	Tvar_perms_conf		0x00001000
#define	Tvar_perms_sum		0x00002000
#define	Tvar_perms_past		0x00004000
#define	Tvar_perms_set		0x00008000
#define	Tvar_perms_rdonly	0x00010000
#define	Tvar_perms_index	0x00020000
#define	Tvar_perms_view		0x00040000
#define	Tvar_perms_view_all	0x40000000
	
	
// #define	Tvar_perms_mode		(Tvar_flg_padding | Tvar_flg_perms_view | Tvar_flg_perms_index)
#define	Tvar_perms_mode		(Tvar_flg_padding | Tvar_perms_view_all)
#define	Tvar_perms_display	(Tvar_perms_mode)
	
#define	Tvar_data_min		0
#define	Tvar_data_max		99991231

	
Tint	Tvar_size(Tvar *, Tint, Tint);
Tshort	Tvar_fix(Tvar *);
Tvoid	Tvar_reset(Tvar *, Tint);
Tint	Tvar_val(Tvar *, Tchar *, Tint, Tint);
Tint	Tvar_opt(Tvar *, Tchar *, Tint, Tint);
Tint	Tvar_grade(Tvar *, Tchar *, Tint, Tint);
Tint	Tvar_tochar(Tvar *, Tchar *, Tint, Tint);
Tint	Tvar_tochar_sql(Tvar *, Tchar *, Tint, Tint);	/* data/hora em ISO 8601, para SQL */

/* Campos de comprimento variavel (Type_varchar/varbin/varjson). */
Tint	Tvarlen_write(Tvar *, Tint matpos, Tint flg, const Tchar *dado, Tint len);
Tint	Tvarlen_read(Tvar *, Tint matpos, Tint flg, Tbuf *buf);
Tint	Tvarlen_readat(Tvar *, Tvoid *hdr, Tbuf *buf);
/* Borrowed bytes, not NUL terminated; valid until this field's next heap
 * operation/close. NULL means unavailable; callers may use readat fallback. */
const Tchar *Tvarlen_viewat(Tvar *,const Tvoid *hdr,size_t *length);
/** PAD SPACE da sessao (ver dbvar.c): Tsql_dialect_set arma; padrao ligado. */
Tvoid	Tvar_pad_space_set(Tbool ligado);
Tbool	Tvar_pad_space_get(Tvoid);
/** O espaco final de `v` e' ignorado na comparacao? (CHAR sempre; VARCHAR/TEXT so' com PAD SPACE; VARBINARY nunca) */
Tbool	Tvar_trim_var(const Tvar *v);
/** Bytes de um lado de Tvar_compare sem copiar quando da' (Tbuf em *tmp so' no fallback; devolver com Tbuf_give). */
const Tchar *Tvar_cmp_view(Tvar *v, Tint matpos, Tint flg, Tint *len, Tbuf **tmp);
Tint	Tvarlen_read_buf(Tvar *, Tint matpos, Tint flg, Tchar *dst, Tint dstcap);
Tint	Tvarlen_readat_buf(Tvar *, Tvoid *hdr, Tchar *dst, Tint dstcap);
Tint	Tvarlen_len(Tvar *, Tint matpos, Tint flg);
Tbool	Tvar_isvarlen(Tshort tipo);
Tvoid	Tvarlen_fdclose(Tvar *v);		/* fecha o descritor do .var */
Tlong	Tvarlen_compact(Tfile *p, Tvar *v);	/* reescreve o .var sem o lixo */
Tint	Tvarlen_undo_restore(Tvar *v, Tulong off, const Tchar *data, Tuint len);
Tint	Tvar_bin_write(Tvar *, Tbuf *);	/* binario com comprimento, nos 2 formatos */
Tvoid*	Tvar_fromchar(Tvar *, Tchar *, Tint, Tint);
/* CURRENT_TIMESTAMP (ou CURRENT_TIME, com `time_only`) no campo, no fuso da
 * sessao: TIMESTAMP e TIMESTAMPTZ recebem o instante UTC; DATETIME, DATE e
 * os tipos legados, a hora de parede da sessao, como no MySQL. */
Tvoid	Tvar_set_now(Tvar *v, Tint flg, Tbool time_only);
Tvoid	*Tvar_buf(Tvar *, Tmat, Tint);
Tvoid	*Tvar_write(Tvar *, Tint, Tint, Tlong);
Tlong	Tvar_toval(Tvar *, Tint, Tint);
Tint	Tvar_compare(Tvar *, Tvar *, Tint, Tint, Tint, Tint);
Tvoid	Tvar_move(Tvar *, Tvar *, Tint, Tint, Tint, Tint);
Tint	Tvar_valid(Tfile *, Tvar *, Tint);
Tint	Tvar_unumeric(Tvar *, Tchar *, Tint, Tint);
Tint	Tvar_time(Tvar *, Tchar *, Tint, Tint);
Tint	Tvar_date(Tvar *, Tchar *, Tint, Tint);
Tint	Tvar_cnpj(Tvar *, Tchar *, Tint, Tint);
Tint	Tvar_ip(Tvar *, Tchar *, Tint, Tint);
Tint	Tvar_char(Tvar *, Tchar *, Tint, Tint);
Tint	Tvar_string(Tvar *, Tchar *, Tint, Tint);
Tint	Tvar_inputval(Tvar *, Tint, Tint);
Tbool	Tvar_init(Tvar *);
Tlong   tvar_pow10(Tint n);

#endif
