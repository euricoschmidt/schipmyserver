/*
 * schipmyserver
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

/**
 * @file 05-prepared.c
 * @brief Prepared statements: o protocolo BINARIO, nao o de texto.
 *
 * `mysql_stmt_*` nao e' acucar sintatico em cima de `mysql_query()`. E' outro
 * caminho no protocolo: COM_STMT_PREPARE, COM_STMT_EXECUTE, e as linhas voltam
 * em formato binario, com os tipos declarados em vez de tudo como texto. Um
 * servidor pode responder perfeitamente ao protocolo de texto e falhar aqui.
 *
 * Importa na pratica porque e' o que todo driver serio usa por baixo: JDBC,
 * ODBC, PDO com emulacao desligada, e qualquer coisa que faca bind de
 * parametro. E' tambem o unico jeito de nao concatenar valor em SQL.
 */
#include "loja.h"

/** Encerra dizendo o erro do statement, que nao e' o mesmo do mysql_error(). */
static void	morre(MYSQL_STMT *s, const char *onde) {
	fprintf(stderr, "%s: %s\n", onde, mysql_stmt_error(s));
	exit(1);
}

int	main(void) {
	MYSQL		*m = loja_open();
	MYSQL_STMT	*st;
	MYSQL_BIND	 par[1], col[3];
	double		 limite;
	/* Os buffers de saida e os indicadores que o driver preenche. */
	int		 numero;
	double		 valor;
	char		 status[32];
	unsigned long	 status_len;
	my_bool		 nulo[3], erro[3];

	loja_titulo("consulta com parametro, sem concatenar SQL");
	if((st = mysql_stmt_init(m)) == NULL) { fprintf(stderr, "stmt_init\n"); return 1; }

	static const char *sql =
		"SELECT numero, valor, status FROM pedido "
		" WHERE valor > ? ORDER BY valor DESC";

	if(mysql_stmt_prepare(st, sql, (unsigned long) strlen(sql))) morre(st, "prepare");
	printf("  parametros esperados: %lu\n",
		(unsigned long) mysql_stmt_param_count(st));

	memset(par, 0, sizeof par);
	limite            = 100.0;
	par[0].buffer_type = MYSQL_TYPE_DOUBLE;
	par[0].buffer      = &limite;
	if(mysql_stmt_bind_param(st, par)) morre(st, "bind_param");
	if(mysql_stmt_execute(st))         morre(st, "execute");

	memset(col, 0, sizeof col);
	col[0].buffer_type = MYSQL_TYPE_LONG;   col[0].buffer = &numero;
	col[1].buffer_type = MYSQL_TYPE_DOUBLE; col[1].buffer = &valor;
	col[2].buffer_type = MYSQL_TYPE_STRING; col[2].buffer = status;
	col[2].buffer_length = sizeof status;   col[2].length = &status_len;
	for(int i = 0; i < 3; i++) { col[i].is_null = &nulo[i]; col[i].error = &erro[i]; }
	if(mysql_stmt_bind_result(st, col)) morre(st, "bind_result");
	/* store_result traz tudo de uma vez; sem ele o cursor fica no servidor. */
	if(mysql_stmt_store_result(st))     morre(st, "store_result");

	printf("  valor > %.2f  ->  %llu linha(s)\n", limite,
		(unsigned long long) mysql_stmt_num_rows(st));
	while(mysql_stmt_fetch(st) == 0)
		printf("    numero=%-6d valor=%-10.2f status=%.*s\n",
			numero, valor, (int) status_len, status);

	loja_titulo("o mesmo statement com outro parametro, sem repreparar");
	/* E' o ganho real do prepare: o plano ja' esta' do lado do servidor. */
	limite = 500.0;
	if(mysql_stmt_execute(st))      morre(st, "execute 2");
	if(mysql_stmt_store_result(st)) morre(st, "store_result 2");
	printf("  valor > %.2f  ->  %llu linha(s)\n", limite,
		(unsigned long long) mysql_stmt_num_rows(st));
	while(mysql_stmt_fetch(st) == 0)
		printf("    numero=%-6d valor=%-10.2f status=%.*s\n",
			numero, valor, (int) status_len, status);

	mysql_stmt_close(st);

	loja_titulo("INSERT preparado, com parametros de tipos diferentes");
	{
	MYSQL_BIND	ins[4];
	int		num = 9100;
	long long	cli = 1;
	double		val = 42.75;
	char		sta[] = "preparado";
	unsigned long	sta_len = (unsigned long) strlen(sta);
	static const char *isql =
		"INSERT INTO pedido (numero,clienteid,valor,status) VALUES (?,?,?,?)";

	if((st = mysql_stmt_init(m)) == NULL) return 1;
	if(mysql_stmt_prepare(st, isql, (unsigned long) strlen(isql))) morre(st, "prepare insert");

	memset(ins, 0, sizeof ins);
	ins[0].buffer_type = MYSQL_TYPE_LONG;     ins[0].buffer = &num;
	ins[1].buffer_type = MYSQL_TYPE_LONGLONG; ins[1].buffer = &cli;
	ins[2].buffer_type = MYSQL_TYPE_DOUBLE;   ins[2].buffer = &val;
	ins[3].buffer_type = MYSQL_TYPE_STRING;   ins[3].buffer = sta;
	ins[3].buffer_length = sizeof sta;        ins[3].length = &sta_len;

	if(mysql_stmt_bind_param(st, ins)) morre(st, "bind insert");
	if(mysql_stmt_execute(st))         morre(st, "execute insert");
	printf("  inseridas: %llu   recid gerado: %llu\n",
		(unsigned long long) mysql_stmt_affected_rows(st),
		(unsigned long long) mysql_stmt_insert_id(st));
	mysql_stmt_close(st);
	}

	loja_titulo("limpeza");
	loja_exec(m, "DELETE FROM pedido WHERE numero >= 9000");
	loja_show(m, "SELECT count(*) pedidos FROM pedido");

	mysql_close(m);
	return 0;
}
