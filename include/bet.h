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

/*
 * To change this license header, choose License Headers in Project Properties.
 * To change this template file, choose Tools | Templates
 * and open the template in the editor.
 */

/* 
 * File:   bet.h
 * Author: eurico
 *
 * Created on 10 de marco de 2021, 10:48
 */

#ifndef	bet_h
#define bet_h  1

#define Tint_referr			46409649
#define Tfree_signal			SIGTERM

#define Tfree_cmd_pid			1
#define Tfree_cmd_xy			2

#define Tfree_max_procs			16
#define Tfree_pos_init			(-1)
#define Tfree_flg_get			(-2)
#define Tfree_pos_delete		(-3)
#define Tfree_pos_set			0x04
#define Tfree_flg_pid			0x08

#define Tfree_sort_normal		0
#define Tfree_sort_reverse		1

#define Tfree_sortflg_timeRoll		0
#define Tfree_sortflg_lastRoll		1
#define Tfree_sortflg_faucet		2
#define Tfree_sortflg_captchaCost	3
#define Tfree_sortflg_username		4
#define Tfree_sortflg_email		5
#define Tfree_sortflg_lottery		6
#define Tfree_sortflg_golden		7
#define Tfree_sortflg_lotteryC		8
#define Tfree_sortflg_captcha		9
#define Tfree_sortflg_saldo		10
#define Tfree_sortflg_bsaldo		11
#define Tfree_sortflg_diff		12
#define Tfree_sortflg_perc		13
#define Tfree_sortflg_freepoints	14
#define Tfree_sortflg_freepointsT	15
#define Tfree_sortflg_score		16
#define Tfree_sortflg_proxy		17

#define Tbet_flg_freebitcoin		1
#define Tbet_flg_btcmaker		2
#define Tbet_flg_bitking		4
#define Tbet_flg_litking		8

#define Tbet_flg_init			0x0001
#define Tbet_flg_detail			0x0002
#define Tbet_flg_footer			0x0004
#define Tbet_flg_report			0x0008
#define Tbet_flg_satoshis		0x0010
#define Tbet_flg_rewards		0x0020
#define Tbet_flg_popinit		0x0040
#define Tbet_flg_monitor		0x0080
#define Tbet_flg_funPrice		0x0100
#define	Tbet_flg_total			(Tbet_flg_rewards | Tbet_flg_satoshis | Tbet_flg_funPrice)

#define	Tbet_flg_notfound		0
#define	Tbet_flg_imgfound		1
#define	Tbet_flg_img			2
#define	Tbet_flg_ai			4

#define Max_beeps			3

#define MAX_NUM				60
#define MIN_OCCURS			5
#define MIN_PAR				4
#define MIN_IMPAR			4
#define MIN_LINE			4
#define MIN_COL				3
#define MIN_SEQ				4

#define FLG_MEGASENA			0
#define FLG_LOTOFACIL			1
#define FLG_QUINA			2
#define FLG_LOTOMANIA			3
#define FLG_TIMEMANIA			4

typedef	struct {
	Tchar	num;
	Tshort	recid,
		cnt;
} S_sena;

typedef	struct {
        Tshort	captchaCost;
	s_bet_user	u;
        Tpid	pid;
        Tint	perc;
	Tint	t,
		step,
		wait,
		score;
        Tlong   funPrice,
		bfunPrice,
		saldo,
                bsaldo;
} Tbet;
typedef	struct {
	Tlong	saldo,
		bsaldo;
	Tint	fun,
		timeout,
		lotteryc,
		lottery,
		score,
		freePoints;
	Tshort	len,
		contas,
		golden,
		queue,
		countCaptcha[3],
		flg;
} Totais;

#endif

