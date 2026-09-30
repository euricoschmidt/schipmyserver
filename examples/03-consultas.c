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
 * @file 03-consultas.c
 * @brief Juncao, agregacao, expressoes e NULL.
 *
 * E' a parte do dialeto que separa um servidor que responde ao handshake de um
 * que serve para trabalhar. Cada consulta aqui foi conferida contra o MariaDB
 * durante o desenvolvimento -- o MariaDB e' o arbitro, nao a nossa opiniao.
 */
#include "loja.h"

int	main(void) {
	MYSQL	*m = loja_open();

	loja_titulo("juncao de 3 tabelas");
	loja_show(m,
		"SELECT v.nome AS vendedor, c.nome AS cliente, p.valor "
		"  FROM pedido p "
		"  JOIN cliente c ON p.clienteid = c.clienteid "
		"  JOIN vendedor v ON c.vendedorid = v.vendedorid "
		" ORDER BY p.valor DESC");

	loja_titulo("a ordem do FROM nao decide o plano");
	/*
	 * As duas consultas abaixo sao a mesma, com o filtro seletivo em lados
	 * opostos da juncao. O planejador escolhe quem dirige em vez de obedecer
	 * a ordem escrita; antes dessa inversao, a segunda forma custava ~120x a
	 * primeira. O resultado tem de ser identico -- ganhar tempo devolvendo
	 * linhas erradas nao e' ganho.
	 */
	loja_show(m, "SELECT c.nome, p.numero FROM pedido p, cliente c "
		     "WHERE p.clienteid = c.clienteid AND c.clienteid = 1");
	loja_show(m, "SELECT c.nome, p.numero FROM cliente c, pedido p "
		     "WHERE p.clienteid = c.clienteid AND c.clienteid = 1");

	loja_titulo("LEFT JOIN: o que nao tem par vira NULL");
	/* NULL aqui e' NULL de verdade: row[i] == NULL no cliente, nao "". */
	loja_show(m,
		"SELECT v.nome AS vendedor, c.nome AS cliente "
		"  FROM vendedor v LEFT JOIN cliente c ON c.vendedorid = v.vendedorid "
		" ORDER BY v.nome");

	loja_titulo("agregacao e agrupamento");
	/*
	 * Alias SEM `AS`: com `AS` num agregado o servidor ainda recusa
	 * (`count(*) AS n` falha, `count(*) n` passa). Em coluna, funcao
	 * escalar e expressao o `AS` funciona normalmente.
	 */
	loja_show(m,
		"SELECT cidade, count(*) clientes FROM cliente "
		" GROUP BY cidade ORDER BY clientes DESC");
	loja_show(m,
		"SELECT status, count(*) qtd, sum(valor) total, avg(valor) media "
		"  FROM pedido GROUP BY status ORDER BY status");
	/*
	 * Sem HAVING de proposito: nesta versao o HAVING so' aceita NOME DE
	 * CAMPO. `HAVING count(*) > 1` responde "campo HAVING nao encontrado:
	 * 'count'", e com o alias (`HAVING qtd > 1`) tambem nao passa. Filtre
	 * o agregado no consumidor. Esta' na lista do README.
	 */
	loja_show(m, "SELECT count(*) pedidos, min(valor) menor, max(valor) maior FROM pedido");

	loja_titulo("agrupar sobre o resultado de uma JUNCAO");
	/*
	 * Ate' pouco tempo isto devolvia UMA linha, com a chave de agrupamento
	 * vazia e o total geral -- e sem erro, o que e' pior: quem confiasse no
	 * numero levava o total achando que era o do grupo. O executor de
	 * juncao simplesmente nao agrupava; somava tudo num acumulador unico.
	 */
	loja_show(m,
		"SELECT c.cidade, count(*) pedidos, sum(p.valor) total "
		"  FROM pedido p JOIN cliente c ON p.clienteid = c.clienteid "
		" GROUP BY c.cidade ORDER BY total DESC");

	loja_titulo("expressoes e funcoes escalares");
	loja_show(m,
		"SELECT upper(nome) AS nome, length(cidade) AS tam, "
		"       concat(cidade, '/SP') AS local "
		"  FROM cliente ORDER BY upper(nome)");
	loja_show(m,
		"SELECT numero, valor, round(valor * 0.9, 2) AS com_desconto, "
		"       CASE WHEN valor > 500 THEN 'grande' ELSE 'normal' END AS porte "
		"  FROM pedido ORDER BY numero");

	loja_titulo("DISTINCT, LIMIT/OFFSET e subconsulta em IN");
	loja_show(m, "SELECT DISTINCT cidade FROM cliente ORDER BY cidade");
	loja_show(m, "SELECT numero, valor FROM pedido ORDER BY numero LIMIT 2 OFFSET 1");
	loja_show(m,
		"SELECT nome FROM cliente "
		" WHERE clienteid IN (SELECT clienteid FROM pedido WHERE valor > 200)");

	loja_titulo("LIKE, BETWEEN, IS NOT NULL");
	loja_show(m, "SELECT nome FROM cliente WHERE nome LIKE '%do%'");
	loja_show(m, "SELECT numero, valor FROM pedido WHERE valor BETWEEN 100 AND 1000");
	loja_show(m, "SELECT count(*) com_cidade FROM cliente WHERE cidade IS NOT NULL");

	mysql_close(m);
	return 0;
}
