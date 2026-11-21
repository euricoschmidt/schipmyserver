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

#ifndef	dbflat_h
#define	dbflat_h		1

#include<dbtypes.h>
#include<schiptree.h>

typedef	struct Tflat {
	void	*map;
 	Tschiptree_map_header	*h;
	off_t	mapped_size,
		offset,
		recsize;
	int	pnt,
		lock;
	/* Fim do prefixo ABI de Tschiptree_map: dali para baixo os campos sao do
	 * Tflat. `slot_size` sobreviveu aqui porque dbschip ainda o usa como a
	 * largura dos ponteiros de par de lista (sempre sizeof(Trec)); libschiptree
	 * nao tem mais o conceito. */
	Tuchar	slot_size;
	Trec	pos_null,
		pos_mask;
	int	nkeys,
		rec_flg;
	s_table	*t;
	Tvar    *pvk;
	Tkey	*pkeys,
		*k;
	Tvoid	*rec,
		*old,
		*def,
		*tmp;
	Tuchar	*slotkey;	/* recid do registro corrente, em slot: use Tflat_recid()/Tflat_setrecid() */
	Trec	lastrec;
	Tbool	flg;
	Tint	next,
		key_next;
	Tchar	path[MAX_PATH_DBNAME];
	/* No fim: os 7 primeiros campos de Tflat sao ABI de Tschiptree_map e nao
	 * podem mover (o cast (Tschiptree_map *) f depende disso). */
	off_t	datasize;       /**< Bytes dos campos, sem o bitmap SQL NULL. */
	Tint	nullbytes;      /**< Bytes do bitmap no fim de cada registro. */
	/**
	 * @brief Houve escrita nao sincronizada neste arquivo.
	 *
	 * So' e' consultado quando `Tdb_sync_commit` esta' ligado: serve para
	 * `Tdb_sync()` sincronizar apenas as tabelas TOCADAS, em vez de varrer
	 * todas as abertas. Sem isto, um commit num banco com 207 tabelas (o
	 * Zabbix) pagaria 207 `msync`.
	 */
	Tbool	sync_dirty;
} Tflat;

/**
 * @name Transformacao de sinal da chave de indice
 *
 * O indice compara chaves byte a byte, entao os bytes precisam ser
 * monotonicos. Big-endian ja' resolve inteiro SEM sinal; com sinal e em
 * ponto flutuante nao, porque o bit mais alto inverte o sentido.
 * @{ */
#define	Tkey_sign_none		0	/**< Bytes crus (char/string/BCD). */
#define	Tkey_sign_int		1	/**< Inteiro com sinal: inverte o bit de sinal. */
#define	Tkey_sign_double	2	/**< IEEE-754: negativo inverte tudo, positivo liga o bit alto. */
/** @} */

/**
 * @brief Chave de indice de uma tabela.
 *
 * `data` e `old` sao buffers PROPRIOS (nao apontam mais para dentro do
 * registro): guardam a chave ja' codificada em ordem memcmp, produzida por
 * Tkey_encode() a partir do campo. O indice e' aberto sem
 * `Tschiptree_flg_lsb` porque a inversao de bytes passou a ser feita aqui,
 * junto com a transformacao de sinal -- as duas precisam acontecer na mesma
 * passagem para o resultado ser monotonico.
 */
/** Maximo de campos numa chave composta. */
#define	Tkey_max_fields		SCHIP_INDEX_MAX_FIELDS

typedef struct Tkey {
	Tvar	*v;		/**< Primeiro campo da chave (o unico, se simples). */
	Tuchar	lsb,		/**< Bytes de origem sao LSB-first (Types[].lsb). */
		sign,		/**< Tkey_sign_*. */
		*data,		/**< Chave codificada do registro corrente. */
		*old;		/**< Chave codificada do registro anterior. */
	Tint	key_rec_offset,	/**< Offset do 1o campo no registro. */
		len,		/**< Bytes da chave (soma dos campos). */
		size;
	Tschiptree	*e;
	Tflat	*f;
	/**
	 * @name Chave composta
	 *
	 * `nvc` == 1 e' a chave simples de sempre e o caminho e' identico ao
	 * anterior. Com `nvc` > 1 a chave e' a concatenacao dos campos, cada um
	 * codificado com o seu proprio `lsb`/`sign` -- por isso os vetores
	 * paralelos, e nao um flag unico por chave.
	 * @{ */
	Tuchar	nvc,
		grp,		/**< Grupo composto (0 = chave de campo unico). */
		dup,		/**< Chave aceita duplicatas (o recid entra na chave). */
		rec64,		/**< Chave forcada em 64 bits (I8). */
		unico;		/**< UNIQUE com campo nulavel: arvore com recid (`dup`)
				 *   para guardar a linha NULL; unicidade na escrita. */
	Tint	off[Tkey_max_fields],	/**< Offset de cada campo no registro. */
		flen[Tkey_max_fields];	/**< Bytes de cada campo. */
	Tuchar	flsb[Tkey_max_fields],
		fsign[Tkey_max_fields];
	Tvar	*fv[Tkey_max_fields];	/**< Os campos, para diagnostico. */
	Tchar	name[SCHIP_NAME_SIZE]; /**< Nome persistido do indice SQL, se houver. */
	/** @} */
} Tkey;

/** Chave UNIQUE no sentido SQL. `dup` diz como a arvore/leitura se comporta:
 *  um UNIQUE nulavel e' `dup` (varias linhas NULL) e ainda assim unico. */
#define	Tkey_unique(k)	(!(k)->dup || (k)->unico)

/** Monta a chave a partir do registro inteiro (caminho da chave composta). */
Tvoid	Tkey_gather(Tkey *k, const Tvoid *recbase, Tuchar *dst);
/** Codifica `len` bytes do campo em `src` para ordem memcmp em `dst`. */
Tvoid	Tkey_encode(Tkey *k, const Tvoid *src, Tuchar *dst);
/* Versioned text encoding: UNIQUE prefixes count characters; non-unique
 * prefixes truncate full-value weights. Both use collation padding. */
Tvoid Tkey_text_encode(Tvar *v,const Tchar *src,size_t length,Tuchar *dst,Tint width,Tbool unique);
/** Recodifica `k->data` a partir do campo no registro corrente. */
Tuchar	*Tkey_data(Tkey *k);
/** Recodifica `k->old` a partir do campo no buffer `old`. */
Tuchar	*Tkey_dataold(Tkey *k);

/**
 * @brief Arquivo externo de pares de ponteiros de lista (`.lkn`).
 *
 * Um relacionamento Lt/Pt guarda seu(s) par(es) de ponteiros (head/tail no
 * lado pai, prev/next no lado filho) fora do registro, num arquivo `.lkn`
 * proprio: um array `Trec[recid][pairs*2]`, sem indice nem free-list. `pairs`
 * e 1 para o lado pai (um head/tail so, sempre) e o `mat` do campo `Pt` para
 * o lado filho (suporta um filho pertencer a `mat` listas independentes do
 * mesmo tipo). O arquivo cresce em lockstep com a tabela que ele acompanha —
 * recid N da tabela sempre tem slot N no `.lkn` (ver Tdb_write, que garante
 * isso a cada insercao).
 */
typedef struct Tlnk {
	Trec	*map;
	int	pnt;
	off_t	mapped_size;
	Tshort	pairs;
	struct Tlnk *owner; /**< Vista de um slot; owner possui o mmap e o fd. */
	Tint first; /**< Primeiro Trec da vista dentro do registro. */
	off_t offset; /**< Cabecalho do arquivo; zero nos Pt/Lt classicos. */
} Tlnk;

/**
 * @name Slot de disco
 *
 * O recid ocupa sempre `sizeof(Trec)` bytes no registro (8 bytes), gravado
 * little-endian — mesmo contrato do libschiptree, cujo Tschiptree_rec_get/put
 * e reaproveitado. libschiptree tambem fixou a celula de disco em `Trec`
 * (o slot variavel 2-8 foi removido), entao as duas larguras coincidem.
 * Os pares de ponteiro de lista (Lt/Pt) deixaram de ocupar espaco no registro —
 * vivem em arquivos `.lkn` proprios, sempre em `Trec` fixo (ver Tlnk em dbflat.c).
 * @{ */
#define	Tflat_recid_size	((Tuchar) sizeof(Trec))	/**< Largura fixa do recid em disco (bytes). */
/** @brief Bytes ocupados por um par de ponteiros de lista (head/tail ou prev/next). */
#define	Tflat_pointer_size	(sizeof(Trec) * 2)

/**
 * @brief Le o recid do registro corrente.
 *
 * #Binary nao grava o recid dentro do registro (o dado e cru), entao ali o id
 * do registro corrente vive so em `lastrec` — que Tflat_rdrec()/Tflat_writerec()
 * mantem atualizado. Nos demais tipos o recid e o slot no inicio do registro.
 */
static inline
Trec	Tflat_recid(Tflat *f) {
	if(f->t->type & Binary) return f->lastrec;
	return Tschiptree_rec_get(f->slotkey);
}
/** @brief Grava o recid no registro corrente (no-op em #Binary, que nao o guarda). */
static inline
Tvoid	Tflat_setrecid(Tflat *f, Trec rec) {
	if(f->t->type & Binary) return;
	Tschiptree_rec_put(f->slotkey, rec);
}
/**
 * @brief Le o ponteiro `idx` de um par de lista.
 * @param slot Largura do ponteiro: hoje sempre #Tflat_recid_size (sizeof(Trec)).
 *             Mantido no prototipo para os chamadores existentes.
 * @param pt   Base do par dentro do registro.
 */
static inline
Trec	Tflat_ptget(Tuchar slot, const Tuchar *pt, Tint idx) {
	return Tschiptree_rec_get(pt + (size_t) idx * slot);
}
/** @brief Grava o ponteiro `idx` de um par de lista. */
static inline
Tvoid	Tflat_ptput(Tuchar slot, Tuchar *pt, Tint idx, Trec rec) {
	Tschiptree_rec_put(pt + (size_t) idx * slot, rec);
}
/** @} */

#define	Tflat_flg_next		0x00
#define	Tflat_flg_prev		0x01
#define	Tflat_flg_stat		0x08

#define	Tflat_flg_flat		(Tvoid *) 0x00
#define	Tflat_flg_lastkey	(Tvoid *) 0x01
#define	Tflat_flg_nextkey	(Tvoid *) 0x02
#define	Tflat_flg_pkey		(Tvoid *) 0x03

#define	Tflat_flg_newrec	0x00
#define	Tflat_flg_getkey	0x01
#define	Tflat_flg_delkey	0x02
#define	Tflat_magic		0x31415926
#define	Tfile_flg_down		0x0008
#define	Tfile_flg_equal		0x0010
#define	Tfile_flg_up		0x0020
#define	Tfile_flg_not_equal	0x0040
#define	Tfile_flg_like		0x0080

#define	Tflat_val_inc		( 1)
#define	Tflat_val_dec		(-1)

enum {
	Tflat_event_next = 1,
	Tflat_event_read_before,
	Tflat_event_read,
	Tflat_event_write_before,
	Tflat_event_write,
	Tflat_event_update_before,
	Tflat_event_update,
	Tflat_event_delete_before,
	Tflat_event_delete
};


Tint	Tflat_raw_init(Tflat *);
Tvoid	Tflat_raw_close(Tflat *);
Toffset	Tflat_pwrite(Tflat *, Tvoid *, Toffset, Toffset);
Toffset	Tflat_pread(Tflat *, Tvoid *, Toffset, Toffset);
Trec	Tflat_rdrec(Tflat *, Tvoid *, Trec);
Trec	Tflat_wrrec(Tflat *, Tvoid *, Trec);
Trec	Tflat_setmem(Tflat *, Trec);
Trec	Tkey_get(Tkey *, Tvoid *);
/** UNIQUE nulavel -> `unico` (arvore com recid); antes de abrir a arvore. */
Tvoid	Tkey_unique_nulls(Tkey *k, Tflat *f);
/** Insere k->data -> recid, conferindo a unicidade de um `unico`. */
Trec	Tkey_put(Tkey *k, const Tvoid *recbase, Trec recid);
/** Localiza conflito em qualquer chave unica usando a imagem corrente do registro.
 * Preserva o registro corrente; devolve o recid conflitante ou ERRO. */
Trec	Tflat_find_unique(Tflat *);

Trec	Tflat_readkey(Tflat *, Tkey *, Tvoid *);
Trec	Tflat_readrec(Tflat *, Trec);
Trec	Tflat_readrec_ro(Tflat *, Trec);
Trec	Tflat_writerec(Tflat *, Trec);
Trec	Tflat_delete(Tflat *, Trec);
Trec	Tflat_writeindex(Tflat *, Tbool);
Tint	Tflat_checkindex(Tflat *);
Tvoid	Tflat_deleteindex(Tflat *, Tbool);
Tflat	*Tflat_table_reset(Tflat *);
Trec	Tflat_readvarkey(Tfile *, Tkey *, Tvar *, Tshort);
Trec	Tflat_keyval(Tfile *, Tkey *, Tlong);

Tint	Tlnk_open(Tlnk *, const Tchar *, Tshort);
Tvoid	Tlnk_close(Tlnk *);
Tint	Tlnk_ensure(Tlnk *, Trec);
Trec	Tlnk_get(Tlnk *, Trec, Tint);
Tvoid	Tlnk_put(Tlnk *, Trec, Tint, Trec);
Tvoid	Tlnk_zero(Tlnk *, Trec);


Trec	Tkey_start(Tflat *, Tkey *, Tvoid *, Tint);
Trec	Tkey_nextrec(Tflat *);


#define	Tkey_for(f, fk, key, flg)	for(Tkey_start(f, fk, key, flg); Tkey_nextrec(f) > 0;)
#define	Tkey_for_find(f, fk, key, flg)	for(Tkey_start(f, fk, key, flg); (f)->k && Tschiptree_find((f)->k->e) > 0;)
#define	Tflat_pkey(f)			(f->t->type & Indexed ? f->pkeys : NULL)
#define	Tflat_toseek(f, k)		(f->offset + (((off_t) k - 1) * f->recsize))
#define	Tkey_toseek(f, k)		(f->offset + (((off_t) k - 1) * f->recsize))
#define	Tkey_reset_page(k)		memcpy(k->page_data, tbl0, k->recsize);
/* Remocao adiada das transacoes concorrentes (dblock.c). */
Trec	Tflat_delete_pendente(Tflat *f, Trec flatkey);
Tvoid	Tflat_delete_finaliza(Tflat *f, Trec flatkey);
#endif
