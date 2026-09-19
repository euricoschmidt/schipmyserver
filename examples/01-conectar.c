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
 * @file 01-conectar.c
 * @brief Conectar e olhar o servidor: e' um MySQL para qualquer cliente.
 *
 * O programa nao sabe -- nem tem como saber -- que do outro lado ha' um
 * SchipDB. Ele fala o protocolo classico do MySQL com a libmariadb oficial, e
 * o handshake, os metadados e o result set chegam onde ele espera.
 *
 * `SHOW TABLES`, `DESCRIBE` e `SHOW CREATE TABLE` sao os comandos que toda
 * ferramenta grafica dispara ao abrir uma conexao. Sem eles, um DBeaver ou um
 * phpMyAdmin nem mostra a arvore de tabelas -- por isso vem primeiro.
 */
#include "loja.h"

int	main(void) {
	MYSQL	*m = loja_open();

	printf("conectado em %s:%u/%s como '%s'\n",
		loja_host(), loja_port(), loja_base(), loja_user());
	printf("  libmariadb (cliente): %s\n", mysql_get_client_info());
	printf("  servidor:             %s\n", mysql_get_server_info(m));
	printf("  protocolo:            %u\n", mysql_get_proto_info(m));

	loja_titulo("o que um cliente grafico pergunta ao abrir");
	loja_show(m, "SELECT VERSION(), DATABASE(), USER()");
	loja_show(m, "SHOW TABLES");

	loja_titulo("DESCRIBE cliente");
	loja_show(m, "DESCRIBE cliente");

	loja_titulo("SHOW COLUMNS e SHOW INDEX");
	loja_show(m, "SHOW COLUMNS FROM pedido");
	loja_show(m, "SHOW INDEX FROM pedido");

	loja_titulo("SHOW CREATE TABLE: ainda NAO existe");
	/*
	 * O unico SHOW que falta. Nao e' fatal -- um cliente grafico monta a
	 * arvore com SHOW TABLES + DESCRIBE --, mas quem gera DDL a partir do
	 * banco depende dele. Esta' aqui como exemplo em vez de escondido:
	 * a lista de limitacoes do README so' vale se der para conferi-la.
	 */
	if(loja_try(m, "SHOW CREATE TABLE pedido") != 0)
		printf("  recusado, como esperado: %s\n", mysql_error(m));
	else
		printf("  passou a funcionar -- atualize a lista do README\n");

	loja_titulo("SELECT sem tabela nenhuma");
	/* Um SELECT de literais e' o ping de metade das bibliotecas de pool. */
	loja_show(m, "SELECT 1 AS um, 2 AS dois");
	loja_show(m, "SELECT VERSION(), DATABASE(), USER()");

	/*
	 * Sem FROM, o servidor atende NUMERO e CHAMADA DE FUNCAO. Nao atende
	 * literal de texto nem expressao aritmetica -- `SELECT 'oi'` e
	 * `SELECT 2 + 3 * 4` sao recusados. Dentro de uma consulta com FROM as
	 * duas coisas funcionam normalmente (ver 03-consultas.c).
	 *
	 * Ficam aqui como caso executavel, e nao escondidos numa lista: uma
	 * limitacao documentada que ninguem consegue conferir envelhece sem que
	 * ninguem perceba.
	 */
	if(loja_try(m, "SELECT 'texto'") != 0)
		printf("  literal de texto sem FROM recusado: %s\n", mysql_error(m));
	else	printf("  literal de texto sem FROM passou -- atualize o README\n");
	if(loja_try(m, "SELECT 2 + 3 * 4") != 0)
		printf("  expressao sem FROM recusada:        %s\n", mysql_error(m));
	else	printf("  expressao sem FROM passou -- atualize o README\n");

	mysql_close(m);
	return 0;
}
