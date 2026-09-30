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

#ifndef	dberro_h
#define	dberro_h		1

enum {
	Tdb_err_OK = 0,
	Tdb_err_baderror,
	Tdb_err_generic,
	Tdb_err_badreqmem,
	Tdb_err_nomemory,
	Tdb_err_dbinit,
	Tdb_err_badpnt,
	Tdb_err_dbopened,
	Tdb_err_maxfilename,
	Tdb_err_iomode,
	Tdb_err_badtype,
	Tdb_err_noopen,
	Tdb_err_dbname,
	Tdb_err_dbhash,
	Tdb_err_badstruct,
	Tdb_err_noopenidx,
	Tdb_err_namedup,
	Tdb_err_type,
	Tdb_err_overflow,
	Tdb_err_noindex,
	Tdb_err_badvarpnt,
	Tdb_err_noclose,
	Tdb_err_noread,
	Tdb_err_badfield,
	Tdb_err_badpar,
	Tdb_err_badposmat,
	Tdb_err_nomakedir,
	Tdb_err_nocreate,
	Tdb_err_notermcap,
	Tdb_err_llicencas,
	Tdb_err_noitens,
	Tdb_err_reclock,
	Tdb_err_signal,
	Tdb_err_vsnprintf,
	Tdb_err_noserver,
	Tdb_err_dupcod,
	Tdb_err_dupkey,
	Tdb_err_nokey,
	Tdb_err_fieldcheck,
	Tdb_err_fieldnull,
	Tdb_err_contlevel,
	Tdb_err_nooption,
	Tdb_err_varsize,
	Tdb_err_badcnpj,
	Tdb_err_chksize,
	Tdb_err_dupcnpj,
	Tdb_err_baduser,
	Tdb_err_sameuser,
	Tdb_err_userbuf,
	Tdb_err_namesize,
	Tdb_err_outoflimits,
	Tdb_err_recdeleted,
	Tdb_err_chklist,
	Tdb_err_dupopt,
	Tdb_err_fileinfo,
	Tdb_err_badtablename,
	Tdb_err_ctamov,
	Tdb_err_dtsyslock,
	Tdb_err_dtctlock,
	Tdb_err_contaigual,
	Tdb_err_con_noperms,
	Tdb_err_inc_noperms,
	Tdb_err_alt_noperms,
	Tdb_err_exc_noperms,
	Tdb_err_ctanomov,
	Tdb_err_norelfunc,
	Tdb_err_noinputfunc,
	Tdb_err_nodatabase,
	Tdb_err_badcmd,
	Tdb_err_badstrcmd,
	Tdb_err_badregex,
	Tdb_err_badtest,
	Tdb_err_badfilesize,
	Tdb_err_lote,
	Tdb_err_modulo,
	Tdb_err_operando,
	Tdb_err_badlink,
	Tdb_err_outofarray,
	Tdb_err_filtro,
	Tdb_err_modfileperms,
	Tdb_err_blobarray,
	Tdb_err_noopenblob,
	Tdb_err_hostbyname,
	Tdb_err_opensocket,
	Tdb_err_sockconnect,
	Tdb_err_sockflush,
	Tdb_err_filenokeys,
	Tdb_err_typenotfound,
	Tdb_err_badperms,
	Tdb_err_badslot,	/* sempre no fim: inserir no meio renumera os codigos */
	Tdb_err_rawsize,
	Tdb_err_rawlink,
	Tdb_err_orphanpt,
	Tdb_err_ptdup,
	Tdb_err_maxitens
};

#endif
