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
 * @file 02-crud.c
 * @brief INSERT, SELECT, UPDATE e DELETE pelo protocolo.
 *
 * Inclui as duas coisas que distinguem "aceita a sintaxe" de "implementa a
 * semantica": o `recid` gerado voltando em `mysql_insert_id()`, e a diferenca
 * entre linhas CASADAS e linhas ALTERADAS num UPDATE.
 */
#include "loja.h"

int	main(void) {
	MYSQL	*m = loja_open();

	/* Do zero, para o exemplo poder rodar duas vezes seguidas. */
	loja_exec(m, "DELETE FROM pedido   WHERE pedidoid > 0");
	loja_exec(m, "DELETE FROM cliente  WHERE clienteid > 0");
	loja_exec(m, "DELETE FROM vendedor WHERE vendedorid > 0");

	loja_titulo("INSERT, e o recid gerado volta");
	loja_exec(m, "INSERT INTO vendedor (cnpj,nome,cidade,comissao) "
		     "VALUES ('66222333000181','Alice','Santos',15.50)");
	printf("  mysql_insert_id() = %llu\n",
		(unsigned long long) mysql_insert_id(m));

	loja_titulo("INSERT multi-linha, numa viagem so'");
	loja_exec(m, "INSERT INTO vendedor (cnpj,nome,cidade,comissao) VALUES "
		     "('66222333000182','Bruno','Campinas',12.00),"
		     "('66222333000183','Carla','Sorocaba',9.75)");
	printf("  mysql_affected_rows() = %llu\n",
		(unsigned long long) mysql_affected_rows(m));

	loja_exec(m, "INSERT INTO cliente (cnpj,nome,cidade,vendedorid) VALUES "
		     "('11222333000181','Padaria do Ze','Santos',1),"
		     "('11222333000182','Mercado Central','Santos',1),"
		     "('11222333000183','Bar do Joao','Campinas',2)");
	loja_exec(m, "INSERT INTO pedido (numero,clienteid,valor,status) VALUES "
		     "(1001,1,250.00,'pago'),(1002,1,90.50,'aberto'),"
		     "(1003,3,1200.00,'pago'),(1004,2,75.25,'aberto')");

	loja_titulo("SELECT com filtro e ordenacao");
	loja_show(m, "SELECT nome, cidade, comissao FROM vendedor "
		     "WHERE comissao > 10 ORDER BY comissao DESC");

	loja_titulo("UPDATE: casadas x alteradas");
	/*
	 * Este UPDATE casa 2 linhas e nao altera nenhuma: o valor gravado ja'
	 * e' o que se esta' mandando gravar. O MySQL reporta ALTERADAS por
	 * padrao, e CASADAS quando o cliente pede CLIENT_FOUND_ROWS -- sao
	 * numeros diferentes, e guardar so' um deles obrigaria a mentir para
	 * metade dos clientes.
	 */
	loja_exec(m, "UPDATE pedido SET status = 'aberto' WHERE status = 'aberto'");
	printf("  mesmo valor -> afetadas = %llu\n",
		(unsigned long long) mysql_affected_rows(m));
	loja_exec(m, "UPDATE pedido SET status = 'faturado' WHERE status = 'aberto'");
	printf("  valor novo  -> afetadas = %llu\n",
		(unsigned long long) mysql_affected_rows(m));

	loja_titulo("UPDATE com expressao no SET");
	loja_exec(m, "UPDATE pedido SET valor = valor * 1.10 WHERE status = 'pago'");
	loja_show(m, "SELECT numero, valor, status FROM pedido ORDER BY numero");

	loja_titulo("DELETE");
	loja_exec(m, "DELETE FROM pedido WHERE numero = 1004");
	printf("  afetadas = %llu\n", (unsigned long long) mysql_affected_rows(m));
	/*
	 * DELETE sem WHERE e' RECUSADO de proposito -- apagar a tabela inteira
	 * por esquecimento de clausula e' o acidente mais caro do SQL. Quando a
	 * intencao for essa mesmo, escreva o WHERE.
	 */
	if(loja_try(m, "DELETE FROM pedido") != 0)
		printf("  DELETE sem WHERE recusado: %s\n", mysql_error(m));

	/*
	 * `count(*) pedidos` e nao `count(*) AS pedidos`: a palavra AS aplicada
	 * a um AGREGADO ainda e' recusada. O alias implicito funciona, e alias
	 * com AS em coluna, funcao escalar ou expressao tambem. Ver o README.
	 */
	loja_show(m, "SELECT count(*) pedidos FROM pedido");
	mysql_close(m);
	return 0;
}
