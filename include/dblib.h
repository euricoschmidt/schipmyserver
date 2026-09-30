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

#ifndef	dblib_h
#define	dblib_h		1

#define	_ISOC9X_SOURCE
#define	_FILE_OFFSET_BITS 	64
#define	_GNU_SOURCE
#define	DOS	1
#define	LINUX	6
#define	SYS 	LINUX

#include <dbtypes.h>
#include <netdb.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <resolv.h>
#include <sys/utsname.h>
#include <sys/param.h>
#include <getopt.h>
#include <pty.h>
#include <utmp.h>
#include <sys/file.h>
#include <regex.h>
#include <dlfcn.h>
#include <sys/times.h>
#include <syslog.h>
#include <sys/socket.h>
#include <pwd.h>
#include <grp.h>
#include <shadow.h>
#include <crypt.h>
#include <execinfo.h>
#include <string.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <utime.h>
#include <ctype.h>
#include <limits.h>
#include <dirent.h>
#include <math.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <assert.h>
#include <iconv.h>
#include <x86intrin.h>

#include <openssl/ssl.h>
#include <openssl/err.h>
#include <openssl/md5.h>
#include <openssl/evp.h>
#include <openssl/sha.h>
#include <schiptree.h>

#include <dbwin.h>
#include <dbtime.h>
#include <dbfuncoes.h>

#include<dberro.h>
#include<dbvar.h>
#include<dbflat.h>

#define	DB_LOGS	(-1)
#define Tlog_printf(...)	dprintf(_db_log, __VA_ARGS__)

/*
 * Tjson_log e' definido pela schipjson.h (puxada abaixo via dbtags.h), com os
 * 4 argumentos que Tjson_out() realmente tem. O fallback que existia aqui
 * expandia para Tjson_out(__FILE__, __LINE__, d) -- 3 argumentos -- e vencia
 * por ser definido primeiro. So' nao quebrava porque o /schip/include/schipjson.h
 * instalado estava velho e ainda declarava a versao de 3 parametros.
 */
#define	logw(...)		Tlog_schip(__FILE__, __LINE__, __VA_ARGS__)
#ifndef Tbuf_log
#define	Tbuf_log(b)		if(b->s.l > 0) logw("%d[%.*s]", b->s.l, b->s.l, b->s.d)
#endif
#define	Tarray_data(a)		(Tint)sizeof(a), a

#define	Ok		0
#define	False		0
#define	True		1
#define	Erro		(-1)
#define	Off		False
#define	On		True

#define	Tdb_timer_init	0x40000000
#define	Tdb_timer_end	0x20000000
#define	Tdb_timer_set	0x80000000
#define	Tdb_timer_start	(Tdb_timer_set | Tdb_timer_init)

#define	FLUSH           1024
#define	CMD_LOG		1
#define	CMD_EXECVP	2
#define	CMD_CLEAN	4
#define	CMD_BIG		(CMD_EXECVP | CMD_CLEAN)
#define	LF              10
#define	ERRO            (-1)
#define	SINAL       	8
#define	OLD     	16
#define	NEW     	32
#define	BUFFER  	2048
#define	PRINT_WINDOW	1
#define	PRINT_SCREEN	2
/*
#define	TIME_START	0
#define	TIME_SPENT	1
#define	TIME_USER_SPENT	2
*/
#define	INIT_WINDOWS		1
#define	INIT_KEYS		2
#define	INIT_ALL		3
#define	ALL_WINDOWS		1
#define	DEFAULT_ROWS		25
#define	DEFAULT_COLS		80
#define	REPORT_OPEN		0x0001
#define	REPORT_HEADER		0x0002
#define	REPORT_ITEM		0x0004
#define	REPORT_IN		0x0008
#define	REPORT_LINE		0x0010
#define	REPORT_OUT		0x0020
#define	REPORT_FOOTER		0x0040
#define	REPORT_CLOSE		0x0080
#define	FORMAT_DC		0x0001
#define	FORMAT_SIGN		0x0002
#define	FORMAT_COMMA		0x0004
#define	FORMAT_DOTS		0x0008
#define	FORMAT_SHORT		0x0010
#define	REMOVE_PIPE		1
#define	REMOVE_BEFOREOPEN	2
#ifndef	PATH_MAX
#define	PATH_MAX 1024
#endif
#define	MAX_KEY_LEN	64
#define	MODE	S_IRWXU | S_IRWXG | S_IRWXO
#define	IMP_LOCAL	0
#define	IMP_REDE	1
#define	IMP_FILE	2
#define	IMP_EMAIL	3
#define	IMP_TXT		0
#define	IMP_PDF		1
#define	IMP_RTF		2
#define	IMP_HTML	3
#define	IMP_HP		0
#define	IMP_EPSON	1
#define	IMP_EMILIA	2
#define	IMP_XEROX	3
#define	IMP_HPL		4
#define	IMP_AUTO	0
#define	IMP_10CPP	1
#define	IMP_12CPP	2
#define	IMP_17CPP	3
#define	IMP_20CPP	4
#define	IMP_6LPP	1
#define	IMP_8LPP	2
#define	IMP_RETRATO	0
#define	IMP_PAISAGEM	1
#define	IMP_SEM_SALTO	0
#define	IMP_COM_SALTO	1
#define	IMP_CRCR	0
#define	IMP_CRLF	1
#define	IMP_CRCRLF	2
#define	IMP_NULO	3
#define	IMP_LFLF	0
#define	IMP_LFCR	1
#define	IMP_LFCRLF	2
#define	IMP_NULO	3
#define	MAX_LPT_BUF	1024
#define	FS_BLOCK_SIZE	4096
#define	MAX_TOKSIZE	32

typedef	struct {
	Ttime	init;
	Tulong	t1,
		t2;
	Tlong	total,
		total_erros,
		counter,
		counter_erros;
struct	timeval	tv1,
		tv2;
struct	rusage	r1,
		r2;
	} Timer;

typedef	struct {
	Tuchar	mod;
	Tuchar	lpp;
	Tstring	rede[15];
	Tuchar	ori;
	Tstring	saida[15];
	Tuchar	cpp;
	Tuchar	dcr;
	Tuchar	dlf;
	Tuchar	imp;
	Tuchar	flx;
	Tuchar	repeat;
	Tuchar	body;
	Tuchar	out;
	Tuchar	slt;
	Tstring	email[36];
	Tstring	cc[36];
}	S_printer;
typedef	struct {
	Tchar	a;
}	Tresult;
#define	PRINTER_IMP_PATHNAME	"%s/.prt_list"
#define	PRINTER_CFG_PATHNAME	"%s/.prt_config"
#define	PRT_CFG_OPEN	1
#define	PRT_CFG_READ	2
#define	PRT_CFG_WRITE	4
#define	PRT_CFG_CLOSE	8
#define	PRT_GET_LINES	16
extern S_printer	lp;
typedef	struct {
	Tshort	(*func)(Tuchar);
	Tchar	flg;
	} keyfuncs;
typedef	struct {
	Tshort	pos, flg;
	Tchar	tok[MAX_TOKSIZE];
	Tshort	ret;
	} token;
typedef	struct {
	Tuchar	dec	:3;
	Tuchar	len	:5;
	} inpv;

#define	Thash_type_sha256	1

typedef	struct {
//	Tbuf	*b;
	Tuchar	*hash;
	Tshort	size;
	EVP_MD_CTX	*mdctx;
} Thash;

Thash	*Thash_init(Tvoid);
Tvoid	Thash_update(Thash *, Tvoid *, Tint);
Tchar	*Thash_final(Thash *, Tchar *);
Tvoid	Thash_free(Thash *);

#include <dbschip.h>

/* Tdata_d declarado em schipjson.h (mesmo layout, tipos nativos). */

#define	Top_and			0x0020
#define	Top_or			0x0040
#define	Top_not			0x0080

#define	Top_minor_or_equal	(Tfile_flg_equal | Tfile_flg_minor)
#define	Top_major_or_equal	(Tfile_flg_equal | Tfile_flg_major)

/* Top declarado em schiphttp.h (campo v e void *; use Top_var()). */

#define	Top_flg_false	0
#define	Top_flg_true	1
#define	Top_flg_break	2

#include <dbtags.h>
#include <dbflow.h>

#define	REPORT_POS_HEADER	0
#define	REPORT_POS_LINE		1
#define	REPORT_POS_FOOTER	2
#define	REPORT_POS_IN		3
#define	REPORT_POS_OUT		8
#define	REPORT_MAX_POS		6
#define	REPORT_SPACES		0x100
#define	REPORT_PAI		256
#define	REPORT_FILHO		257
#define	REPORT_UPDATE		258

typedef	struct {
	Tchar	*buf;
	Tshort	len,
		nli,
		nco;
	} Tprint;
struct Treport {
	Tbuf	*buf;
	Toptm	*menu;
	struct {
		Tfile	*p;
		Tvar	*v;
		Tint	size;
		Ttype	data;
		Tshort	(*edit)(Treport *, Tvar *, Tshort, Tvoid *);
	}	master, detail;
	Tfile	*screen;
	Tvar	*v;
	Tvoid	(*detalhe)(Treport *, Tvar *, Tshort, Tvoid *, Tchar *),
		(*printer)(Treport *, Tvar *, Tshort, Tvoid *, Tchar *),
		(*past)(Treport *, Tvar *, Tshort, Tvoid *, Tvoid *),
		(*events)(Treport *, Tvar *, Tshort, Tvoid *);
	Tint	itens,
		itempos,
		maxitens,
		cnt,
		pag,
		paginicial,
		(*compara)(const Tvoid *, const Tvoid *);
	Tbit1	flag;
	Tprint	h[REPORT_MAX_POS],
		d[REPORT_MAX_POS],
		f[REPORT_MAX_POS],
		i[REPORT_MAX_POS],
		t[REPORT_MAX_POS];
	Tshort	key,
		pos,
		relpos,
		telapos,
		infopos,
		maxnco,
		maxlin,
		maxbuflen,
		type,
		lpp,
		lptflag,
		clines,
		mod,
		lcnt,
		(*procedure)(Treport *, Tvar *, Tshort, Tvoid *),
		(*fs)(Treport *, Tvar *v, Tvoid *, Tshort),
		(*insert)(Treport *, Tvar *, Tshort, Tvoid *, Tvoid *);
	Tuchar	sortpos;
	Tchar	sorttype,
		*membuf,
		*out,
		update,
		tit[50];
};
typedef	struct {
	Tshort	type,
		class;
	} Th;
typedef	struct {
	Th	h;
	Tint	ttl;
	Tshort	dlen;
	Tshort	a;
	} Tmx;
#define	TYPE_132		1
#define	TYPE_SCREEN		2
#define	TYPE_PREVIEW		4
#define	TYPE_NOPAINT		8
#define	TYPE_INSERT		16
#define	TYPE_FILE		32
#define	TYPE_PADRAO		(TYPE_PREVIEW | TYPE_NOPAINT | TYPE_132)
#define	TYPE_EDIT		(TYPE_PREVIEW | TYPE_NOPAINT)
#define	TYPE_EDIT132		(TYPE_PREVIEW | TYPE_NOPAINT | TYPE_132)
#define Vdate(a, b)		v[a-1].rec.d[b]
#define Vchar(a, b)		v[a-1].rec.c[b]
#define Vshort(a, b)		v[a-1].rec.s[b]
#define Vint(a, b)		v[a-1].rec.i[b]
#define Vlong(a, b)		v[a-1].rec.l[b]
#define	Vpvar(a)		(v + (a - 1))
#define Vpchar(a)		v[a-1].rec.c
#define Vpdate(a)		v[a-1].rec.d
#define Vpshort(a)		v[a-1].rec.s
#define Vpint(a)		v[a-1].rec.i
#define Vplong(a)		v[a-1].rec.l
#define	menor_Tchar(a)		(v[a-1].rec.c[1] < v[a-1].rec.c[0])
#define	menor_Tshort(a)		(v[a-1].rec.s[1] < v[a-1].rec.s[0])
#define	menor_Tint(a)		(v[a-1].rec.i[1] < v[a-1].rec.i[0])
#define	menor_Tlong(a)		(v[a-1].rec.l[1] < v[a-1].rec.l[0])
#define	D_size_pt(a)		sizeof(a), &a
#define	Treport_pars(a, b)	D_size_pt(a), D_size_pt(b)

Tshort Type_print(Tshort, Tchar *, Tchar *, ...);

#define Type_print_c(f, a) Type_print(f, #a, "%s", a)
#define Type_print_d(f, a) Type_print(f, #a, "%d", a)
#define Type_print_l(f, a) Type_print(f, #a, "%Ld", a)
#define Type_print_p(f, a) Type_print(f, #a, "%p", a)
#define Type_print_x(f, a) Type_print(f, #a, "%016x", a)
#define Type_print_s(f, a) Type_print(f, #a, "%d:[%.*s]", sizeof(a), sizeof(a), a)

Tshort	PrintRel(Treport *);
Treport	*ReportOpen(Tfile *, Tfile *, Tchar *, Tshort, Tvoid (*)(Treport *, Tvar *, Tshort, Tvoid *, Tchar *), Tint, Tvoid *, Tint, Tvoid *);
Tvoid	ReportParams(Treport *, Tshort  (*)(Treport *, Tvar *, Tshort, Tvoid *), Tchar *, ...);
Tshort	ReportHeader(Treport *, Tchar *);
Tshort	ReportNext(Treport *);
Tshort	ReportLeitura(Treport *);
Tvoid	DisplayHeader(Treport *, Tprint *, Tshort);
Tshort	DisplayLine(Treport *, Tint, Tshort);
Tvoid	DisplayFooter(Treport *, Tshort);
Tvoid	DisplayLines(Treport *, Tshort, Tshort);
Tvoid	DisplayPagina(Treport *, Tshort);
Tvoid	ReportReSize(Treport *, Tint, Tvoid *, Tint, Tvoid *);
Tshort	ReportInsert(Treport *);
Tshort	InputTela(Treport *);
Tshort	ReportMenu(Treport *);
Tvoid	ReportPrintLine(Treport *, Tshort);
Tvoid	ReportPrintHeader(Treport *);
Tvoid	ReportPutPos(Treport *, Tvoid *, Tint, Tshort);
Tvoid	ReportGetPos(Treport *, Tvoid *, Tint);
Tshort	ReportClose(Treport *);
Tshort	ReportKeyAction(Treport *, Tshort);
Tvoid	ReportPrint(Treport *, Tprint *, Tshort, Tchar, Tchar);
Tvoid	ReportSort(Treport *);
extern	Twin	*Win;
extern	Toptm	Msem[], Mlogrtp[], Mcmpltp[], Muf[], Meses[], *MesesShort[], Toptm_http_content[], Toptm_http_type[];
extern	Tchar	TimeMask, Spc, Jfill;
extern	Tshort	Input_Flag, __Trap, __Pnt, TimeOut, Mode, __term, __upper;
extern	Tvoid	(*FuncSignal)(Tint);
extern	Tchar	*_DbRootDir;
extern	Timer	SysTime;
//_LastSec, _Dupl;
extern	struct	passwd	*_db_userid;
extern	Tdb	*_db;
extern	Treport	*_db_printf_r, _db_atransf;
extern	struct winsize	WinSet;
Tvoid   Twin_setterm(Tshort);
Tvoid	Tdb_timer(Tint);
Tshort	Tstats_init(Tflow *, Tshort);
/* Era copia de Tsock_ips (libschipbase) para a libschip nao depender da lib
 * de rede; desde a fusao base+json+http ela ja' depende. */
#define	GetIps	Tsock_ips
Tvoid	font(Tchar *, Tshort, Tshort);
Tshort	Twin_box(Tvoid);
Tvoid	Twin_initscr(Tshort);
Tint	atr2long(Tuchar, Tuchar, Tuchar, Tuchar);
Twin	*Twin_new(Tshort, Tshort, Tshort, Tshort, Tint);
Tvoid	Twin_keypad(Tvoid);
Tshort	Twin_dialog(Tchar *, Tchar *, Tshort, Tint);
Tvoid	PintaBotao(Botao *, Tshort);
Tlong	current_timestamp(Tvoid);
Tvoid	Script(Tshort);
Tvoid	putchr(Tushort);
Tint	putstr(Tchar *, ...);
Tint	command(Tshort, Tchar *, ...);
Tvoid	fileputc(Tshort, Tchar);
Tvoid	fileputs(Tshort, Tchar *);
Tvoid	PrinterStatus(Tchar);
Tshort	PrinterOpen(Tvoid);
Tshort	PrinterClose(Tvoid);
Tshort	PrinterWrite(Tchar);
Tshort	lpts(Tchar *, Tshort);
Tint	pprintf(Tchar *, ...);
Tvoid	lptn(Tchar *, Tshort);
Tvoid	Twin_printc(Tchar);
Tvoid	Twin_puts(Tchar *);
Tshort	Twin_putstring(Tchar *);
Tvoid	Twin_putstrn(Tchar *, Tshort);
Tshort	jgets(Tchar *buf);
Tvoid	Twin_scrool(Tvoid);
Tvoid	Twin_print(Tshort);
Tvoid	Twin_refresh(Tshort);
Tshort	printscreen(Tshort);
Tshort	Twin_reset_atr(Tuchar);
Tshort	Twin_set_atr(Tshort);
Tvoid	Twin_setcolorb(Tshort);
Tvoid	Twin_setcolort(Tshort);
Tvoid	jdel(Tshort);
Tvoid	jins(Tshort);
Tvoid	jinsl(Tshort);
Tvoid	Twin_new_window(Tshort, Tshort, Tshort, Tshort, Tchar *);
Tvoid	Tbox_box(Tshort, Tshort, Tshort, Tshort);
Tvoid	Twin_line_horiz(Tshort, Tshort, Tshort);
Tvoid	Twin_line_vert(Tshort, Tshort, Tshort);
Tvoid	Twin_clear_end_of_screen(Tvoid);
Tshort	Tmenu_format(Tfile *);
Tint	Tmenu_display(Tfile *, Tchar *, Tint, Tint);
Trec	Tmenu_selection(Tfile *, Tshort);
Trec	lselecao(Tfile *, Tshort);
Tshort	tcadeia(Tchar *, Tchar *);
Tint	rdchk(Tint);
Tshort	toktst(token *, Tshort, Tchar);
Tshort	tokset(Tchar *, Tshort);
Tshort	listadir(Tchar *, Tshort, Tshort(*)(Tchar *, struct stat *));
Tshort	conf(Tshort);
Tvoid	ecry(Tchar *, Tshort);
Tvoid	dcry(Tchar *, Tshort);
Tvoid	Twin_title(Tchar *, Tshort);
#define	lptc(a) PrinterWrite(a)
#define	isctrlkey(a)	(a <= CTRLZ)
#define	isfunckey(a)	(a >= F1 && a <= F12)
#define	IsKeyEdit(a)	(a == KEY_ALT || a == KEY_EXC || a == KEY_CON || a == KEY_INC)
#define	OFF			1
#define	ON			2
#define	GET_VALUE		4
#define	SET_VALUE		8
#define	EXTENSO_FEM		1
#define	EXTENSO_MOEDA		2
#define	R_FLAG_INS(a)	a->flag.b0
#define	R_FLAG_F9(a)	a->flag.b1
#define	R_FLAG_F10(a)	a->flag.b2
#define	R_FLAG_WIN(a)	a->flag.b3

Tchar	*strcase(Tchar *, Tint (*)(Tint));
Tchar	*string(Tchar *, Tshort, Tchar);
Tvoid	Twin_beep(Tvoid);
Tvoid	beepSound(Tbool);
Tvoid	*Tdb_memory(size_t, size_t, Tvoid *);
Tshort	setvar(Tchar *, Tshort, Tshort, Tshort);
Tchar	*Tchar_getline(Tchar *, Tchar *, Tshort);
Tshort	Extenso(Tchar *, Tlong, Tshort, Tshort);
/*
 * Convencao de nome divergente, ja' consolidada: aqui e' `<destino>_<origem>`
 * (Tlong_Tstring escreve um Tlong num Tstring), enquanto a libschipbase usa
 * `<destino>_from_<origem>` (Tchar_from_Tstring). Nos dois casos o PRIMEIRO
 * argumento e' o destino -- e' essa a regra a seguir, nao o nome.
 */
Tchar*	Tlong_Tstring(Tchar *, Tlong, Tint);	/**< Tlong -> Tstring (destino primeiro). */
Tlong	Tstring_Tlong(Tchar *, Tint);	/**< Tstring -> Tlong. */
Tshort	PrinterCfg(Tshort);
Tshort	setprt(Tvoid);
Tshort	permissao(Tfile *);
Tvoid	chn_menu_flg(Tfile *);
Tchar	*Tchar_conv(Tchar *, Tchar *, Tint (*)(Tint));
Tint	Tchar_putfile(Tchar *, Tint, Tchar *, ...);
Tpid	Tlib_checkPid(Tchar *, Tbool);
Tshort	Ttime_select(Ttime *, Tshort, Tshort);
Tint	hora2long(time_t);
Tshort	Funcao(Tfile *, Tvoid *);
Tshort	Calculadora(Tvar *v, Tshort, Tshort);
Tint	Tchar_getfield(Tchar *, Tchar *, Tchar, Tshort);
Tchar	*Format(Tchar *, Tlong, Tshort, Tshort);
Tshort	emailto(Tchar *, Tchar *, Tchar *, Tchar *, Tchar *, Tchar *, Tchar *);
Tshort	ExtensoData(Tchar *, Tint);
Tshort	GetPathUserFile(Tchar *, Tchar *, Tchar *);
Tchar	*XmlDate(Ttime, Tshort);
Tpid	Tsys_run(Tchar **, Tshort);
Tint	my_system(Tshort, Tchar *);
Tvoid	inctabs(Tshort, Tshort, Tshort);

/*
 * Ordena um Tbuf usado como VETOR DE REGISTROS: `nitens` elementos de
 * `recsize` bytes cada.
 *
 * `recsize` passou a ser explicito. Antes o macro usava `m->salto`, que e' a
 * GRANULARIDADE DE CRESCIMENTO do buffer -- um campo com dois donos. Quem
 * ajustasse o crescimento corrompia a ordenacao em silencio, e isso nao e'
 * hipotetico: `schipmyserverd.c` escreve `c->in->salto = c->out->salto = 4096`
 * logo depois do handshake, justamente para afinar o crescimento.
 *
 * O macro nao tinha NENHUM chamador quando isto mudou, entao a troca de
 * assinatura nao quebra codigo existente -- e agora quem ordenar precisa
 * dizer o tamanho do registro, que e' a informacao que o Tbuf nao tem.
 */
#define	Tbuf_sort(m, recsize, funcao)	qsort((m)->s.d, (size_t) (m)->nitens, (size_t) (recsize), (Tint (*)(const Tvoid *, const Tvoid *)) funcao)
#define	vsinal(a, b)		(a < b ? -1 : a > b ? 1 : 0)
#define	Toptm_getidx(a, p)	(a[p].idx)



#include<dbsql.h>
#endif
