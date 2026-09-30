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

#ifndef	dbfuncoes_h
#define	dbfuncoes_h		1
#include<dbtypes.h>

typedef	struct
	{
	Tchar	Mac[6];
	Tint	HD;
	} Thinfo;

#define	menor(a, b)	(a < b ? a : b)
#define	maior(a, b)	(a > b ? a : b)

/*
 * CUIDADO: os nomes destes dois sao quase iguais e as operacoes sao INVERSAS.
 *   GetValHex(h)      LE  dois digitos hex de `h` e devolve o byte.
 *   GetHexVal(buf, v) ESCREVE o byte `v` como dois digitos hex em `buf`.
 * Regra pratica: quem tem so' um argumento le; quem tem dois escreve.
 */
Tshort	GetValHex(Tchar *);	/**< hex -> valor (le). */
Tvoid	GetHexVal(Tchar *, Tuchar);	/**< valor -> hex (escreve). */
Tshort	GetStr(char *, Tshort);
Tshort	bit(Tuchar *, Tshort, Tshort);
Tdate	Tdate_calc(Tdate, Tint, Tshort);
Tint	GetAge(Tdate, Tdate, Tshort);
Tbool	Tfun_checkhor(time_t, Thor *, Tshort);
Tdate	Tserial_date(Tserial);
Tserial	Tdate_serial(Tdate);
// char	*getdata(Tchar *, time_t, Tshort);
time_t	str2time(char *, Tshort);
void	Null2Space(char *, Tshort);
Tvoid	DebugMem(void *, Tshort, Tshort);
/* procura/strchange/stradd/strsub/strsubstr/Tchar_check/movestr: schipbase.h */
Tvoid	Tlog_backtrace(Tvoid);
/*
 * Log da libschip: vai para syslog (ou _db_log), destino fixo. E' o alvo do
 * macro logw() do dblib.h.
 *
 * NAO confunda com Tschip_log() da libschipbase, cujo nome e' o espelho deste:
 * aquele tem handler substituivel (Tschip_log_handler) e e' o alvo do macro
 * Tschip_logw(). Sao dois sistemas de log paralelos -- ao escrever codigo novo
 * numa lib, prefira o da base; aqui dentro da libschip, siga o que o arquivo
 * ja' usa.
 */
Tint	Tlog_schip(Tchar *, Tint, Tchar *, ...);
Tchar	*GetHexDump(Tchar *, Tuchar *, Tshort);
Tvoid	Tfun_charset(Tchar *, Tchar *);

#define	MoveInt(a, b)		Tlong_Tstring(a, b, sizeof(a))
#define	LeInt(a)		Tstring_Tlong(a, sizeof(a))

#endif
