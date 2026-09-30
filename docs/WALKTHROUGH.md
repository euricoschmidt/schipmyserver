> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Documentacao proprietaria. -->

# Roteiro de validação e benchmarks

Os resultados consolidados estão em
[`RELATORIO_CONSOLIDADO_2026-09-22.md`](RELATORIO_CONSOLIDADO_2026-09-22.md).
Este roteiro descreve como reproduzi-los sem manter uma segunda tabela de
números.

## Protocolos

1. Compile o servidor e as suítes: `make`.
2. Rode `make authcheck` para autenticação e permissões.
3. Rode `make mssqlcheck tdscheck dialetocheck` para T-SQL/TDS.
4. Rode `make pgcheck` para o protocolo PostgreSQL; diferenças do ambiente de
   referência devem ser registradas no log.

O endpoint MySQL é TCP 3316 ou socket Unix; PostgreSQL usa 5416; MSSQL/TDS usa
1416. Os clientes e seus formatos são diferentes, portanto os resultados de
throughput devem ser comparados somente dentro do mesmo cliente e transporte.

## Bateria de desempenho

Use `scripts/bench.sh` para o cliente MySQL/MariaDB e PostgreSQL, e
`scripts/benchmssql.py` para TDS. Registre sempre:

- host e data;
- volume de linhas e repetições;
- transporte e porta;
- usuário e banco de teste;
- `fsync`, `synchronous_commit` e `innodb_flush_log_at_trx_commit`.

Crie bancos temporários quando o benchmark fizer `DROP TABLE`, `CREATE TABLE`
ou `DELETE` em massa. Não execute esses ensaios diretamente nos bancos de
produção do Observium ou do Zabbix.

## Interpretação

`mssqlcheck` mede conformidade de protocolo e sintaxe; `benchmssql.py` mede
throughput TDS. `bench.sh` mede clientes MySQL e PostgreSQL e inclui as
referências MariaDB e PostgreSQL oficiais quando estão disponíveis. Um número
histórico sem configuração completa deve ser tratado apenas como referência.

Para a descrição das implementações, consulte
[`DIALETO_MSSQL.md`](DIALETO_MSSQL.md), [`DIALETO_POSTGRES.md`](DIALETO_POSTGRES.md)
e [`MANUAL.md`](MANUAL.md).
