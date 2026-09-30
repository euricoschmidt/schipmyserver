#ifndef	dbtrader_h
#define	dbtrader_h	1

#pragma pack(1)
typedef	struct {
	Trec	recid;			// Record_id
	Tchar	username[32];		// Codigo do Usuario
	Tchar	email[32];		// E-mail
	Tchar	password[32];		// Senha de acesso
	Tuchar	level;			// Nivel de seguranca
	Tshort	perms;			// Nivel de permissao
	Tstring	tpdoc[2];		// Tipo documento
	Tstring	docnum[20];		// Numero Documento identificador
	Tstring	sigla[8];		// Identificacao do Campo
	Tchar	name[20];		// Nome
	Tchar	surname[20];		// Sobre nome
	Tsexo	gender;			// Sexo
	Tuchar	fone;			// Telefone
	Tbool	flg;			// Ativo
	Tbool	emreq;			// Exigir e-mail validado
	Tbool	emv;			// E-mail validado
	Tbool	telreq;			// Exigir tel validado
	Tbool	telv;			// Telefone validado
	Tuint	pt;			// Numero do ponto
	Tuint	ptid;			// Identificacao do ponto
	Ttime	dtupdate;		// Ultima alteracao
	Tint	ptwallet[2];
	Tint	pttrade[2];
	Tint	ptalert[2];
	} s_trader_user;
typedef	struct {
	Trec	recid;			// Record_id
	Tchar	id[16];			// Identificador da Corretora
	Tchar	desc[32];		// Descricao
	Tchar	apikey[96];		// Chave de API
	Tchar	apisecret[96];		// Segredo da API
	Tbool	flg;			// Ativado
	} s_trader_exchange;
typedef	struct {
	Trec	recid;			// Record_id
	Tchar	id[16];			// Identificacao do Campo
	Tchar	desc[30];		// Descricao
	Tulong	amount;			// Saldo
	Tulong	available;		// Saldo Disponivel
	Tbool	flg;			// Ativado
	} s_trader_symbol;
typedef	struct {
	Trec	recid;			// Record_id
	Tushort	exchangeid;		// Registro da Trader
	Tmemo	symbolid[4];		// Par
	Tuchar	precision;		// Precisao do preco
	Tushort	imargin;		// Margem Inicial
	Tushort	mmargin;		// Margem Minima
	Tulong	maxos;			// Maximo valor da ordem
	Tulong	minos;			// Minimo valor da ordem
	Tulong	val;			// Ultima cotacao
	Tulong	low;			// Minima
	Tulong	high;			// Maxima
	Tulong	volume;			// Volume Negociado
	Tint	pttrade[2];
	} s_trader_pair;
typedef	struct {
	Trec	recid;			// Record_id
	Trec	exchangeid;		// Registro da Trader
	Trec	userid;			// Codigo do usuario
	Tint	ptuser[2];
	Trec	symbolid;		// Moeda
	Tstring	address[48];		// Endereco  Carteira
	Tbool	flg;			// Ativada
	Tdate	dsl;			// Data Saldo anterior/cadastro
	} s_trader_wallet;
typedef	struct {
	Trec	recid;			// Record_id
	Trec	exchangeid;		// Registro da Trader
	Tuchar	type;			// Tipo da ordem
	Tuchar	padrao;			// Padrao da ordem
	Tuchar	status;			// Status Ordem
	Tushort	pairid;			// Pares
	Trec	wuser;			// Carteira cliente
	Tuchar	context;		// Contexto
	Tulong	price;			// Preco Unitario
	Tulong	amount;			// Quantidade
	Tulong	remaining;		// Saldo Execucao
	Ttime	timestamp;		// Hora de criacao
	} s_trader_order;
typedef	struct {
	Trec	recid;			// Record_id
	Tulong	tid;			// Codigo da trade
	Trec	userid;			// Codigo do usuario
	Tint	ptuser[2];
	Trec	exchangeid;		// Registro da Trader
	Tuchar	type;			// Tipo da ordem
	Tuchar	padrao;			// Padrao da ordem
	Tushort	pairid;			// Par
	Tint	ptpair[2];
	Tuchar	context;		// Contexto
	Tulong	price;			// Preco Unitario
	Tulong	amount;			// Quantidade
	Ttime	timestamp;		// Hora de criacao
	} s_trader_trade;
typedef	struct {
	Trec	recid;			// Record_id
	Trec	exchangeid;		// Registro da Trader
	Trec	userid;			// Codigo do usuario
	Tint	ptuser[2];
	Tushort	pairid;			// Pares
	Tulong	price;			// Preco Unitario
	} s_trader_alert;
typedef	struct {
	Trec	recid;			// Record_id
	Tchar	id[32];			// Identificacao
	Tchar	symbol[16];		// Simbolo
	Tchar	name[64];		// Nome
	Tlong	volume;			// Volume Negociado
	Tlong	marketcap;		// Valor Mercado
	Tlong	marketcap24;		// Ultimas 24 horas
	Tshort	rank;			// Posicao de mercado
	Tlong	price;			// Preco Unitario
	Tint	marketcap24p;		// Variacao % 24 horas
	Tint	marketcapp;		// Variacao % 24 horas
	} s_trader_stats;
#pragma pack()

typedef enum {
	f_trader_user = f_nsysfiles,
	f_trader_exchange,
	f_trader_symbol,
	f_trader_pair,
	f_trader_wallet,
	f_trader_order,
	f_trader_trade,
	f_trader_alert,
	f_trader_stats,
	f_trader_maxtables
} _trader;

typedef enum {
	f_trader_user_recid,
	f_trader_user_username,
	f_trader_user_email,
	f_trader_user_password,
	f_trader_user_level,
	f_trader_user_perms,
	f_trader_user_tpdoc,
	f_trader_user_docnum,
	f_trader_user_sigla,
	f_trader_user_name,
	f_trader_user_surname,
	f_trader_user_gender,
	f_trader_user_fone,
	f_trader_user_flg,
	f_trader_user_emreq,
	f_trader_user_emv,
	f_trader_user_telreq,
	f_trader_user_telv,
	f_trader_user_pt,
	f_trader_user_ptid,
	f_trader_user_dtupdate,
	f_trader_user_Ltwallet,
	f_trader_user_Lttrade,
	f_trader_user_Ltalert
} _trader_user;

#define k_trader_user_username		0
#define k_trader_user_email		1

typedef enum {
	f_trader_exchange_recid,
	f_trader_exchange_id,
	f_trader_exchange_desc,
	f_trader_exchange_apikey,
	f_trader_exchange_apisecret,
	f_trader_exchange_flg
} _trader_exchange;

#define k_trader_exchange_id		0

typedef enum {
	f_trader_symbol_recid,
	f_trader_symbol_id,
	f_trader_symbol_desc,
	f_trader_symbol_amount,
	f_trader_symbol_available,
	f_trader_symbol_flg
} _trader_symbol;

#define k_trader_symbol_id		0

typedef enum {
	f_trader_pair_recid,
	f_trader_pair_exchangeid,
	f_trader_pair_symbolid,
	f_trader_pair_precision,
	f_trader_pair_imargin,
	f_trader_pair_mmargin,
	f_trader_pair_maxos,
	f_trader_pair_minos,
	f_trader_pair_val,
	f_trader_pair_low,
	f_trader_pair_high,
	f_trader_pair_volume,
	f_trader_pair_Lttrade
} _trader_pair;

#define k_trader_pair_symbolid		0

typedef enum {
	f_trader_wallet_recid,
	f_trader_wallet_exchangeid,
	f_trader_wallet_userid,
	f_trader_wallet_symbolid,
	f_trader_wallet_address,
	f_trader_wallet_flg,
	f_trader_wallet_dsl
} _trader_wallet;

#define k_trader_wallet_address		0

typedef enum {
	f_trader_order_recid,
	f_trader_order_exchangeid,
	f_trader_order_type,
	f_trader_order_padrao,
	f_trader_order_status,
	f_trader_order_pairid,
	f_trader_order_wuser,
	f_trader_order_context,
	f_trader_order_price,
	f_trader_order_amount,
	f_trader_order_remaining,
	f_trader_order_timestamp
} _trader_order;

typedef enum {
	f_trader_trade_recid,
	f_trader_trade_tid,
	f_trader_trade_userid,
	f_trader_trade_exchangeid,
	f_trader_trade_type,
	f_trader_trade_padrao,
	f_trader_trade_pairid,
	f_trader_trade_context,
	f_trader_trade_price,
	f_trader_trade_amount,
	f_trader_trade_timestamp
} _trader_trade;

#define k_trader_trade_tid		0

typedef enum {
	f_trader_alert_recid,
	f_trader_alert_exchangeid,
	f_trader_alert_userid,
	f_trader_alert_pairid,
	f_trader_alert_price
} _trader_alert;

typedef enum {
	f_trader_stats_recid,
	f_trader_stats_id,
	f_trader_stats_symbol,
	f_trader_stats_name,
	f_trader_stats_volume,
	f_trader_stats_marketcap,
	f_trader_stats_marketcap24,
	f_trader_stats_rank,
	f_trader_stats_price,
	f_trader_stats_marketcap24p
} _trader_stats;

#define k_trader_stats_id		0

typedef	struct {
	Tfile	*table,
		*field,
		*index,
		*user,
		*exchange,
		*symbol,
		*pair,
		*wallet,
		*order,
		*trade,
		*alert,
		*stats;
	} p_trader;

typedef	struct {
	s_table				*table;
	s_field				*field;
	s_index				*index;
	s_trader_user			*user;
	s_trader_exchange		*exchange;
	s_trader_symbol			*symbol;
	s_trader_pair			*pair;
	s_trader_wallet			*wallet;
	s_trader_order			*order;
	s_trader_trade			*trade;
	s_trader_alert			*alert;
	s_trader_stats			*stats;
	} s_trader;

extern	p_trader	P_trader;
extern	s_trader	R_trader, D_trader, O_trader, T_trader;
#endif
