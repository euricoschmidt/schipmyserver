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
 * @file loja.h
 * @brief Conexao e helpers compartilhados pelos exemplos.
 *
 * Repare no que NAO tem aqui: nenhum cabecalho do SchipDB. Os exemplos usam
 * `<mysql.h>` e a libmariadb oficial, exatamente como fariam contra um MySQL
 * ou MariaDB de verdade. E' esse o ponto do schipmyserverd -- o cliente nao
 * precisa saber que do outro lado ha' outro banco.
 *
 * Por isso tambem os testes de aceitacao do servidor usam a libmariadb, e nao
 * o proprio codigo de protocolo dele: um protocolo consistente consigo mesmo
 * passa em qualquer teste que voce escreva com ele.
 */
#ifndef	loja_exemplo_h
#define	loja_exemplo_h	1

#include <mysql.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Os mesmos defaults do `make run`. Sobrescreva pelo ambiente para apontar
 * para outro servidor -- inclusive um MySQL de verdade, para comparar. */
static const char	*loja_host(void) { const char *v = getenv("SMY_HOST"); return v ? v : "127.0.0.1"; }
static const char	*loja_user(void) { const char *v = getenv("SMY_USER"); return v ? v : "teste"; }
static const char	*loja_pass(void) { const char *v = getenv("SMY_PASS"); return v ? v : "segredo"; }
static const char	*loja_base(void) { const char *v = getenv("SMY_DB");   return v ? v : "loja"; }
static unsigned		 loja_port(void) { const char *v = getenv("SMY_PORT"); return v ? (unsigned) atoi(v) : 13306; }

/** Conecta ou encerra o programa dizendo por que. */
static MYSQL	*loja_open(void) {
	MYSQL	*m = mysql_init(NULL);

	if(m == NULL) {
		fprintf(stderr, "mysql_init falhou\n");
		exit(2);
		}
	if(mysql_real_connect(m, loja_host(), loja_user(), loja_pass(),
			      loja_base(), loja_port(), NULL, 0) == NULL) {
		fprintf(stderr,
			"conexao com %s:%u falhou: %s\n"
			"o servidor esta' no ar? tente `make run` neste diretorio.\n",
			loja_host(), loja_port(), mysql_error(m));
		mysql_close(m);
		exit(2);
		}
	return m;
}

/**
 * Executa e encerra em caso de erro.
 *
 * Consumir o result set mesmo quando nao interessa nao e' zelo: deixar um
 * pendente dessincroniza o stream e o PROXIMO comando e' que falha, com uma
 * mensagem que nao tem nada a ver. E' o erro mais comum de quem escreve um
 * cliente na mao.
 */
static void	loja_exec(MYSQL *m, const char *sql) {
	MYSQL_RES *r;

	if(mysql_query(m, sql)) {
		fprintf(stderr, "ERRO em [%.120s]\n  -> %s\n", sql, mysql_error(m));
		mysql_close(m);
		exit(1);
		}
	if((r = mysql_store_result(m)) != NULL) mysql_free_result(r);
}

/** Como loja_exec(), mas nao encerra: devolve 0 se deu certo. */
static int	loja_try(MYSQL *m, const char *sql) {
	MYSQL_RES *r;
	int	  rc = mysql_query(m, sql);

	if((r = mysql_store_result(m)) != NULL) mysql_free_result(r);
	return rc;
}

/** Imprime o resultado de uma consulta em tabela. */
static void	loja_show(MYSQL *m, const char *sql) {
	MYSQL_RES	*r;
	MYSQL_FIELD	*f;
	MYSQL_ROW	 row;
	unsigned	 nc, i;

	if(mysql_query(m, sql)) {
		fprintf(stderr, "ERRO em [%.120s]\n  -> %s\n", sql, mysql_error(m));
		mysql_close(m);
		exit(1);
		}
	if((r = mysql_store_result(m)) == NULL) {
		printf("  (%llu linha(s) afetada(s))\n",
			(unsigned long long) mysql_affected_rows(m));
		return;
		}
	nc = mysql_num_fields(r);
	printf("  ");
	while((f = mysql_fetch_field(r)) != NULL) printf("%-20s", f->name);
	printf("\n  ");
	for(i = 0; i < nc; i++) printf("%-20s", "--------------------");
	printf("\n");
	while((row = mysql_fetch_row(r)) != NULL) {
		printf("  ");
		/* row[i] == NULL e' NULL de verdade, nao string vazia -- o
		 * schipmyserverd distingue os dois e o cliente enxerga isso. */
		for(i = 0; i < nc; i++) printf("%-20s", row[i] ? row[i] : "NULL");
		printf("\n");
		}
	printf("  (%llu linha(s))\n", (unsigned long long) mysql_num_rows(r));
	mysql_free_result(r);
}

/** Cabecalho de secao, so' para a saida ficar legivel. */
static void	loja_titulo(const char *t) {
	printf("\n-- %s ", t);
	for(size_t i = strlen(t); i < 66; i++) putchar('-');
	printf("\n");
}

#endif
