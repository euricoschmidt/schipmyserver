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
 * @file 04-transacao.c
 * @brief BEGIN/COMMIT/ROLLBACK -- e a restricao que voce precisa conhecer.
 *
 * A transacao existe e desfaz de verdade. Mas uma tabela declarada com link
 * nativo `Pt`/`Lt` da SchipDB, ou com blob, e' RECUSADA dentro dela: a cascata
 * de delecao e o religamento das listas encadeadas nao sao reversiveis por
 * desfazer de registro, e meio-desfazer seria pior que recusar.
 *
 * As tabelas deste exemplo vieram de um dump MySQL comum, com chave
 * estrangeira por coluna e nao por link nativo, entao aceitam transacao. Se
 * voce desenhar um schema com Pt/Lt para ganhar a navegacao por ponteiro,
 * saiba que troca isso pela transacao naquelas tabelas. E' uma decisao de
 * schema, tomada cedo e cara de desfazer depois.
 */
#include "loja.h"

/** Quantas linhas uma consulta de contagem devolve. */
static long	conta(MYSQL *m, const char *sql) {
	MYSQL_RES	*r;
	MYSQL_ROW	 row;
	long		 n = -1;

	if(mysql_query(m, sql) == 0 && (r = mysql_store_result(m)) != NULL) {
		if((row = mysql_fetch_row(r)) != NULL && row[0]) n = atol(row[0]);
		mysql_free_result(r);
		}
	return n;
}

int	main(void) {
	MYSQL	*m = loja_open();
	long	 antes, dentro, depois;

	loja_titulo("ROLLBACK desfaz");
	antes = conta(m, "SELECT count(*) FROM pedido");
	loja_exec(m, "BEGIN");
	loja_exec(m, "INSERT INTO pedido (numero,clienteid,valor,status) "
		     "VALUES (9001,1,10.00,'efemero')");
	/*
	 * Conferir DENTRO da transacao antes de desfazer. Sem isto, um INSERT
	 * que falhasse deixaria a contagem igual no fim e o exemplo pareceria
	 * provar que o rollback funciona -- sem ter havido nada para desfazer.
	 */
	dentro = conta(m, "SELECT count(*) FROM pedido");
	loja_exec(m, "ROLLBACK");
	depois = conta(m, "SELECT count(*) FROM pedido");
	printf("  antes=%ld  dentro da transacao=%ld  apos ROLLBACK=%ld  -> %s\n",
		antes, dentro, depois,
		(dentro == antes + 1 && depois == antes) ? "ok" : "INESPERADO");

	loja_titulo("COMMIT mantem");
	loja_exec(m, "START TRANSACTION");
	loja_exec(m, "INSERT INTO pedido (numero,clienteid,valor,status) "
		     "VALUES (9002,1,20.00,'confirmado')");
	loja_exec(m, "COMMIT");
	printf("  apos COMMIT=%ld -> %s\n",
		(depois = conta(m, "SELECT count(*) FROM pedido")),
		depois == antes + 1 ? "ok" : "INESPERADO");

	loja_titulo("o servidor informa a transacao aberta no status");
	loja_exec(m, "BEGIN");
	printf("  em transacao apos BEGIN:    %s\n",
		(m->server_status & SERVER_STATUS_IN_TRANS) ? "sim" : "nao");
	loja_exec(m, "ROLLBACK");
	printf("  em transacao apos ROLLBACK: %s\n",
		(m->server_status & SERVER_STATUS_IN_TRANS) ? "sim" : "nao");

	loja_titulo("SET autocommit = 0");
	loja_exec(m, "SET autocommit=0");
	loja_exec(m, "DELETE FROM pedido WHERE numero = 9002");
	printf("  apagado na transacao: %ld\n",
		conta(m, "SELECT count(*) FROM pedido WHERE numero = 9002"));
	loja_exec(m, "ROLLBACK");
	printf("  apos ROLLBACK:        %ld\n",
		conta(m, "SELECT count(*) FROM pedido WHERE numero = 9002"));
	loja_exec(m, "SET autocommit=1");

	loja_titulo("limpeza");
	loja_exec(m, "DELETE FROM pedido WHERE numero >= 9000");
	loja_show(m, "SELECT count(*) pedidos FROM pedido");

	mysql_close(m);
	return 0;
}
