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

#ifndef dbschema_h
#define dbschema_h 1

/*
 * Camada declarativa leve para montar datasets SchipDB.
 *
 * Estas macros nao criam um novo formato: elas apenas expandem para os
 * mesmos inicializadores Tvar/Tfile usados por Tdb_new(), Tdb_open() e
 * pela geracao -o dataset.
 */

#define TDB_FIELDS(name)		Tvar name[] = {{},
#define TDB_END_FIELDS			};

#define TDB_FIELD(cdfile, index, type, size, dec, name, rel) \
	{{0, cdfile, index, type, size, dec, name, rel }},

#define TDB_FIELD_MAT(cdfile, index, type, size, dec, name, rel, mat) \
	{{0, cdfile, index, type, size, dec, name, rel, mat }},

#define TDB_INDEX(type, size, dec, name, rel) \
	TDB_FIELD(f_null, Ix, type, size, dec, name, rel)

#define TDB_VALUE(type, size, dec, name, rel) \
	TDB_FIELD(f_null, 0, type, size, dec, name, rel)

#define TDB_VALUE_MAT(type, size, dec, name, rel, mat) \
	TDB_FIELD_MAT(f_null, 0, type, size, dec, name, rel, mat)

#define TDB_PT(tableid, type, size, dec, name, rel) \
	TDB_FIELD(tableid, Pt, type, size, dec, name, rel)

#define TDB_PT_MAT(tableid, type, size, dec, name, rel, mat) \
	TDB_FIELD_MAT(tableid, Pt, type, size, dec, name, rel, mat)

#define TDB_LT(tableid) \
	{{0, tableid, Lt }},

#define TDB_TABLE(fields, type, id, rel) \
	{ fields, {0, 0, type, nfields(fields), id, rel }}

#define TDB_TABLE_LKM(fields, lkm, type, id, rel) \
	{ fields, {0, lkm, type, nfields(fields), id, rel }}

#define TDB_TABLES(name)		Tfile name[] = {
#define TDB_END_TABLES			{ NULL } };

#endif
