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

#ifndef	dbtags_h
#define	dbtags_h		1

/*
 * Ponte entre a SchipDB e a libschipjson.
 *
 * O parser/gerador de JSON e XML (Tags, Tjtag, Tpars, Tjson_*, Txml_*) mora
 * agora em <schipjson.h>. Aqui ficam apenas as funcoes que ligam esse core
 * aos tipos do banco (Tdb, Tfile, Tvar) — que, por dependerem do dataset,
 * nao podem viver numa lib generica.
 */
#include <schipjson.h>

/* Aliases historicos mantidos para nao quebrar codigo existente. */
#define	JSON_WONLY		1
#define	JSON_RONLY		2
#define	JSON_TBUF		4

/* ------------------------------------------------------------------ */
/* Ponte com o banco                                                   */
/* ------------------------------------------------------------------ */

/** Instala os adaptadores da SchipDB (log e conversor Tags_type_var) na
 *  libschipjson. Chamado automaticamente na carga da libschip. */
Tvoid	Tjson_schip_init(Tvoid);

/** Formata um timestamp para uso em documentos XML. */
Tchar	*XmlDate(Ttime, Tshort);

/** Varredura legada de pares chave/valor, usada pelas rotinas de dataset. */
Tchar	*Tjson_tagnext(Tags *, Tchar *);
/** Desce um nivel na varredura legada. */
Tchar	*Tjson_getdata(Tags *);
/** Insere a virgula separadora antes do proximo elemento. */
Tvoid	Tjson_comp(Tags *);

/** HMAC-SHA384 em hexadecimal (assinatura de APIs). */
Tchar	*Tjson_str384(Tchar *, Tuchar *, Tchar *);

/** Le/gera o JSON de um registro completo. */
Tchar	*Tjson_file_gen(Tdb *, Tags *, Tfile *, Tshort, Tchar *, Tchar *);
/** Processa um lote de operacoes (Insert/Update/Delete) descrito em JSON. */
Tshort	Tjson_transaction(Tdb *, Tags *, Tags *);

/** Serializa um campo. */
Tvoid	Tvar_jsondump(Tvar *, Tbuf *, Tshort);
/** Serializa o registro corrente. */
Tvoid	Tfile_jsonrec(Tfile *, Tbuf *, Tshort);
/** Serializa a tabela inteira. */
Tvoid	Tfile_jsondump(Tfile *, Tbuf *, Tshort);

Tint	Tjson_vardisplay(Tvar *, Tchar *, Tshort);
Tvoid	Tags_vardump(Tags *, Tvar *, Tshort);

#endif
