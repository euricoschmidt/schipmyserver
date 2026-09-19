<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Exemplos do schipmyserverd

Cinco clientes em C, compiláveis, contra a **libmariadb oficial**. Nenhum
inclui cabeçalho do SchipDB — é o ponto: o cliente não sabe que do outro lado
há outro banco.

```bash
make run        # cria o banco, sobe o servidor, roda tudo na ordem, derruba
make servidor   # deixa o servidor no ar para você conectar com o que quiser
make clean      # apaga binários e o banco de demonstração
```

Precisa da libmariadb de desenvolvimento: `apt install libmariadb-dev`.

| | |
|---|---|
| [`01-conectar.c`](01-conectar.c) | Handshake e introspecção: `SHOW TABLES`, `DESCRIBE`, `SHOW COLUMNS`, `SHOW INDEX`. É o que uma ferramenta gráfica dispara ao abrir a conexão — sem isso ela nem monta a árvore de tabelas. Dispara também os casos que **não** funcionam, e imprime o resultado. |
| [`02-crud.c`](02-crud.c) | `INSERT`/`SELECT`/`UPDATE`/`DELETE`. Inclui o `recid` gerado voltando em `mysql_insert_id()` e a diferença entre linhas **casadas** e **alteradas** — números diferentes que metade dos clientes espera de um jeito e metade do outro. |
| [`03-consultas.c`](03-consultas.c) | Junção de 3 tabelas, prova de que a ordem do `FROM` não decide o plano, `LEFT JOIN` com `NULL` de verdade, agregação, expressões, `DISTINCT`, `LIMIT/OFFSET`, subconsulta em `IN`. |
| [`04-transacao.c`](04-transacao.c) | `BEGIN`/`COMMIT`/`ROLLBACK`, `SET autocommit`, a flag de transação no status do servidor — e a restrição de `Pt`/`Lt`, que é decisão de schema. |
| [`05-prepared.c`](05-prepared.c) | `mysql_stmt_*`: protocolo **binário**, não o de texto. É outro caminho no fio (`COM_STMT_PREPARE`/`EXECUTE`) e um servidor pode passar no de texto e falhar aqui. É o que JDBC, ODBC e PDO usam por baixo. |

Arquivos de apoio: [`loja.sql`](loja.sql) (o esquema, um dump MySQL comum) e
[`loja.h`](loja.h) (conexão e helpers compartilhados).

Aponte para outro servidor pelo ambiente — inclusive um MySQL de verdade,
para comparar:

```bash
SMY_HOST=127.0.0.1 SMY_PORT=3306 SMY_USER=root SMY_PASS=x SMY_DB=loja ./03-consultas
```

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

