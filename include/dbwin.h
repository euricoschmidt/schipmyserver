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

#ifndef	dbwin_h
#define	dbwin_h		1

#include<dbtypes.h>

#define	DESCONECTADO	(-1)

#define	MD_ORIGEM	1
#define	MD_PULSE	2
#define	MD_PABX		4

#define	DISPLAY		1
#define	PRINT		2
#define	RAWDATA		4

enum {
	MD_ERRO = 0,
	MD_CONNECT,
	MD_RING,
	MD_NOCARRIER,
	MD_OK,
	MD_NODIALTONE,
	MD_BUSY,
	MD_NOANSWER,
	MD_RZMODEM,
	MD_ECHAT,
	MD_SCHAT,
	MD_ACHAT,
	MD_HOST,
	MD_GETARQ,
	MD_MODULO,
	MD_USER,
	MD_ITEM
};

/*
 * A familia Term* (TermOpen/TermClose/TermEmul/TermFlow/TermHangUp/TermPutc/
 * TermPutStr/TermPutStrn/TermGetStr/TermStrWait/Terminal) foi removida daqui em
 * 2026-08-17: era a API de linha serial/PABX, e a implementacao nao existe mais
 * em lugar nenhum da arvore -- ficaram so' os prototipos, sem chamador. Se a
 * camada voltar, ela volta com o .c junto. TermGetc sobreviveu porque e' real:
 * esta' no dbwin.c e sustenta o readchar() abaixo.
 */
Tshort	TermGetc(Tshort, Tshort);

#define	readchar(a)	TermGetc(__Pnt, a)

#define	TERM_BUF	1024
#define	TIMEOUT		(-2)
#define	READ		1
#define	READDELAY	50
#define	CHECK		(-1)
#define	INSERTKEY	0x100
#define	MCMD		0
#define	BS		8
#define	CR		13
#define	FORM_FEED	12
#define	TAB		9
#define	ENTER		CR
#define	SPACE		32

enum {
	CTRLA = 1,
	CTRLB,
	CTRLC,
	CTRLD,
	CTRLE,
	CTRLF,
	CTRLG,
	CTRLH,
	CTRLI,
	CTRLJ,
	CTRLK,
	CTRLL,
	CTRLM,
	CTRLN,
	CTRLO,
	CTRLP,
	CTRLQ,
	CTRLR,
	CTRLS,
	CTRLT,
	CTRLU,
	CTRLV,
	CTRLW,
	CTRLX,
	CTRLY,
	CTRLZ
};

enum {
	F1 = 128,
	F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
	SF1, SF2, SF3, SF4, SF5, SF6, SF7, SF8,	SF9, SF10, SF11, SF12,
	CF1, CF2, CF3, CF4, CF5, CF6, CF7, CF8,	CF9, CF10, CF11, CF12,
	CSF1, CSF2, CSF3, CSF4, CSF5, CSF6, CSF7, CSF8, CSF9, CSF10, CSF11, CSF12,
	HOME, KEYU, PGUP, KEYL, KEYR, END, KEYD, PGDN, INSERT, KEYDEL, ESPEC, QUIT,
	KEY_RESIZE
};

#define	LASTKEY		64
#define	ESC		27
#define	KEY_EDIT	F9
#define	KEY_MENU	F7
#define	KEY_CLEAR_FIELD	F6
#define	KEY_SKIP_FIELDS	F8
#define	KEY_HELP	F12
#define	KEY_CON		F1
#define	KEY_ALT		F2
#define	KEY_INC		F3
#define	KEY_EXC		F4
#define	KEY_CHANGE	'.'

enum {
	Tatr_cls = 0,
	Tatr_cursor,
	Tatr_normal,
	Tatr_normal_off,
	Tatr_blink,
	Tatr_blink_off,
	Tatr_underline,
	Tatr_underline_off,
	Tatr_bold,
	Tatr_bold_off,
	Tatr_reverse,
	Tatr_reverse_off,
	Tatr_graphic,
	Tatr_graphic_off,
	Tatr_color,
	Tatr_max
};

#define	Twin_color_black	0
#define	Twin_color_red		1
#define	Twin_color_green	2
#define	Twin_color_brown	3
#define	Twin_color_blue		4
#define	Twin_color_magenta	5
#define	Twin_color_cyan		6
#define	Twin_color_white	7
#define	Twin_color_null		127

#define Twin_atr_null		0
#define	Twin_atr_normal		0x01
#define	Twin_atr_blink		0x02
#define	Twin_atr_bold		0x04
#define	Twin_atr_reverse	0x08
#define	Twin_atr_underline	0x10
#define	Twin_atr_graphic	0x20
#define Twin_atr_all		-1

#define	Twin_flg_printing	0x01
#define	Twin_flg_setallatrib	0x02
#define	Twin_flg_resetallatrib	0x04
#define	Twin_flg_nojump		0x10

#define	ALIGN_LEFT	1
#define	ALIGN_CENTER	2
#define	ALIGN_RIGHT	4
#define	ALIGN_TOP	8
#define	ALIGN_DOWN	16

#define	DFT	atr2long(32,0,Twin_color_white,Twin_color_black)
#define	DFE	atr2long(32,Twin_atr_reverse,Twin_color_white,Twin_color_red)
#define	DFP	atr2long(0xb1,0,Twin_color_green,Twin_color_white)
#define	DFS	atr2long(32,Twin_atr_reverse,Twin_color_white,Twin_color_black)
#define	DF1	atr2long(32,0,Twin_color_brown,Twin_color_black)
#define	DF2	atr2long(32,0,Twin_color_blue,Twin_color_white)
#define	DF3	atr2long(32,Twin_atr_bold,Twin_color_brown,Twin_color_blue)
#define DFX     atr2long(32,0,Twin_color_black,Twin_color_white)

typedef	struct {
	Tuchar	cod,
		atr,
		cot,
		cob;
	} Tatr;
typedef	union {
	Tint	val;
	Tuchar	atr[4];
	} cnvatr;
typedef	union {
	Tint	val;
	Tuchar	atr[4];
	struct {
		Tuchar	cod, atr, cot, cob;
	} a;
} Ttest;
typedef	struct {
	Tvoid	*pnt;
	Tshort	brd,
		lii,
		coi,
		nli,
		nco,
		lin,
		col,
		rel,
		sli,
		slf,
		flg;
	Tatr	atr, fundo[0];
} Twin;
typedef	struct {
	Tuchar	gse,
		ghz,
		gsu,
		gsd,
		gvr,
		ges,
		gct,
		gdi,
		gie,
		gin,
		gid;
	} boards;
typedef	struct {
	Tchar	name;
	Tshort	lin, col;
	Tushort	key;
	Tbool	atr;
	} Botao;
	
enum {
	G_SE = 0,
	G_HZ,
	G_SU,
	G_SD,
	G_VR,
	G_ES,
	G_CT,
	G_DI,
	G_IE,
	G_IN,
	G_ID
};
typedef	struct {
	Tchar	*mat[32],
		par[32],
		let[26],
		buf[512];
	Tshort	opt,
		pos[32],
		len[32],
		lin[32];
	} Tmenu;
#define	MAX_MENU_ITENS		128
#define	MAXMENULIN		2048
#define	MAXBOARDS		2
#define	MAX_CAPSIZE		64
#define	CONF_NEG		1
#define	CONF_YES		2
#define	CONF_BAR		4
#define	CONF_MINUS		8
#define	MSGBOX_SN		1
#define	MSGBOX_SN_WINDOW	2
#define	MSGBOX_WINDOW		4
#define	MSGBOX_RN		8
#define	MSGBOX_CONF		(MSGBOX_SN | MSGBOX_SN_WINDOW)
#define	MSGBOX_RECONF		(MSGBOX_SN | MSGBOX_RN)
#define	EOL_GOTO_INICIO		1
#define	EOL_NO_GOTO_FIM		2
	
#define	MAXITEMSIZE		80
	
Tvoid	Twin_getline(Tchar *, Tshort, Tshort, Tshort);
Tuchar	grafico(Tshort);
Tshort	Twin_keyset(Tmemo *, Tshort, Tshort, Tchar *);
Tshort	tint(Tchar *, Tchar *, Tshort, Tshort);
Tshort	tgetcap(Tchar *, Tchar *);
Trec	Tmenu_getkey(Tflat *, Trec);
Tshort	ksetfunc(Tshort, Tshort, Tuchar (*)(Tuchar));
Tshort	inpkey(Tint);
Tshort	letecla(Tshort);
Tvoid	Twin_dbmenu(Tdb *);
Tvoid	Twin_clearfield(char *, Tshort, Tshort);
Tshort	Twin_input(Tchar *, Tshort, Tshort, Tshort, Tshort, Tshort, Tint);
Tint	Twin_printf(Tchar *, ...);
Tshort	Twin_menu1(Tfile *);
Tshort	Twin_menu2(Tmenu *m, Tshort (*)(Tmenu *));
Tshort	Twin_menu_optm(Toptm *, Tuchar *, Tshort, Tshort);
Tshort	Twin_menu4(Tfile *, Tvar *);
Tshort	Twin_menu5(Toptm *, Tshort, Tshort, Tuchar *);
Tshort	openmenu5(Tfile *, char *);
Tint	Twin_center(Tshort, Tshort, Tchar *, ...);
Tint	Twin_printf_lc(Tshort, Tshort, Tchar *, ...);
Tshort	Twin_msgbox(Tshort, Tchar *, ...);
Tvoid	Twin_cls(Tvoid);
Tshort	Twin_close(Tvoid);
Tvoid	Twin_gotolc(Tshort, Tshort);
Tvoid	Twin_jgotolc(Tshort, Tshort);
Tvoid	Twin_atr_reset(Tshort);
Tint	Twin_puts_eol(Tchar *);
Tvoid	Twin_clear_eol(Tshort);
Tvoid	putstrn(Tchar *, Tshort);
Tshort	cursor(Tshort);
Tshort	Tmenu_open(Tfile *p);
Tshort	menu(Tfile *, Tvar *);
/* Abre a tela de manutencao de uma tabela: wrapper de menu(). Veio do
 * dbschip.c -- e' da camada de TUI (libschipui.a), nao do nucleo. */
Tshort	Tdb_cmd_prg(Tdb *db, Tint cmd);
Tint	Tmenu_edit_chk(Tfile *, Tint);
Tint	Tmenu_edit(Tfile *, Tvoid *, Tint);
Tshort	Tmenu_screen_build(Tfile *);
Tshort	Tmenu_input_build(Tfile *, Tshort);
Tshort	Tmenu_screen_input(Tfile *);
Tshort	Tmenu_input_field(Tfile *, Tvar *, Tshort, Tshort);
Tvoid	Tmenu_screen_print(Tchar *, Tchar *, Tshort);

#endif
