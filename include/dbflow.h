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

#ifndef	dbflow_h
#define	dbflow_h		1

/*
 * Ponte entre a SchipDB e a libschiphttp.
 *
 * Copyright (c) 1988 Eurico Alves Schmidt <euricosalvesschmidt@gmail.com>
 * SPDX-License-Identifier: Proprietary
 *
 * Sockets, TLS, HTTP, WebSocket, cookies e URL moram agora em <schiphttp.h>.
 * Aqui ficam apenas as rotinas que ligam esse core aos tipos do banco
 * (Tdb, Tfile, Tvar).
 *
 * Nota sobre campos opacos: a libschiphttp declara `Tflow.db` e `Top.v` como
 * `void *` porque nao conhece os tipos `Tdb` e `Tvar`. Do lado da SchipDB eles
 * guardam ponteiros tipados — use os acessores abaixo em vez de acessar o
 * campo direto, para a conversao ficar explicita.
 */
#include <schiphttp.h>

/** O `Tdb *` guardado no fluxo. Use `Tflow_db(f)->x` no lugar de `f->db->x`. */
#define	Tflow_db(f)		((Tdb *) (f)->db)
/** O `Tvar *` associado a um parametro da query string. */
#define	Top_var(o)		((Tvar *) (o)->v)

/* Os operadores de comparacao da query string sao os mesmos flags de busca do
   banco; os apelidos abaixo mantem o codigo existente legivel. */
#define	Tflow_op_equal		Thttp_op_equal
#define	Tflow_op_major		Thttp_op_major
#define	Tflow_op_minor		Thttp_op_minor
#define	Tflow_op_down		Thttp_op_down
#define	Tflow_op_not_equal	Thttp_op_not_equal

#define	Telegram_sendmessage	0
#define	Telegram_sendphoto	1

/* ------------------------------------------------------------------ */
/* Ponte com o banco                                                   */
/* ------------------------------------------------------------------ */

/** Avalia os filtros da query string contra o registro corrente. */
Tshort	Top_check(Tflow *, Tfile *);
/** Preenche os campos de `p` a partir dos parametros da requisicao. */
Tvoid	Tflow_get(Tflow *, Tfile *, Tshort);
/** Preenche um registro a partir de um formulario HTML. */
Tvoid	Tflow_get_form(Tflow *, Tfile *, Tshort, Tshort);

/** Emite a listagem em grade de uma tabela. */
Tvoid	Thtml_grid(Tfile *, Tflow *, Tags *);
/** Emite o formulario de um registro. */
Tvoid	Thtml_table(Tflow *, Tags *, Tfile *, Tchar *);
/** Emite o cabecalho da pagina. */
Tvoid	Thtml_header(Tdb *, Tflow *, Tags *);
/** Emite o indice de tabelas do banco. */
Tvoid	Thtml_tables(Tdb *, Tflow *, Tags *);
/** Cor de destaque de um campo conforme seu valor. */
Tshort	Thtml_color(Tvar *, Tchar *, Tshort);
Tvoid	Thtml_init(Tflow *);

/** Recupera o usuario da sessao a partir do cookie. */
Trec	Thtml_session_get(Tflow *, Tdb *);
Tvoid	Thtml_session_set(Tflow *, Tdb *, Trec);
Tvoid	Thtml_session_clear(Tflow *);
Trec	Thtml_login_check(Tdb *, Tchar *, Tchar *);
Tvoid	Thtml_login(Tdb *, Tflow *, Tags *, Tchar *);

/** Envia mensagem ou foto pelo Bot API do Telegram via libschiphttp. */
Tvoid	Tflow_telegram(Tchar *, Tchar *, Tchar *, Tchar *);

#endif
