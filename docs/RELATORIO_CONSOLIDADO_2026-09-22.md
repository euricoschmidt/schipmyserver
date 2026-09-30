> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricoalvesschmidt@gmail.com>
  Documentacao proprietaria e confidencial.
-->

# Relatório consolidado do SchipMyServer — 2026-09-22

Este é o documento de referência para estado, cobertura de protocolos, testes e
desempenho. Os antigos relatórios executivo e walkthrough agora têm funções
menores e apontam para esta síntese, evitando tabelas divergentes.

## Estado atual

O `schipmyserverd` atende três protocolos no mesmo daemon:

| Protocolo | Endpoint de homologação | Cliente principal |
|---|---:|---|
| MySQL/MariaDB | TCP 3316 e socket Unix | `libmariadb` / `mysql` |
| PostgreSQL | TCP 5416 | `libpq` / `psql` |
| Microsoft SQL Server, TDS 7.4 | TCP 1416 | FreeTDS / `pymssql` |

O serviço otimizado está instalado no `root@subspace` e ativo. O banco
`bench.sbtest1` contém 10.000 linhas para o ensaio `sysbench`; os bancos de
benchmark específicos são recriados em raízes temporárias quando o teste pode
alterar dados de homologação.

## Validação funcional

Resultados executados após as otimizações de schema, FK e autenticação:

| Suíte | Resultado |
|---|---:|
| `authcheck` | 243 verificações, 0 falhas |
| conformidade de dialeto MSSQL/T-SQL | 107 testes, 0 falhas |
| TDS básico | 16 testes, 0 falhas |
| TDS com FKs e transações | aprovado |
| FK JOIN e links da engine | 1.196 verificações, 0 falhas |

O MSSQL/TDS cobre identificadores entre colchetes, esquema `dbo`, `TOP`,
funções T-SQL, `@@VERSION`, `@@TRANCOUNT`, transações, `sys.*`,
`INFORMATION_SCHEMA`, `IDENTITY` e FKs. A especificação detalhada está em
[`DIALETO_MSSQL.md`](DIALETO_MSSQL.md) e a auditoria de compatibilidade em
[`AUDITORIA_DIALETO_MSSQL.md`](AUDITORIA_DIALETO_MSSQL.md).

## Otimização recente

O caminho comum passou a ler uma vez por comando as gerações de schema e
autenticação. FK, slot do banco, cache de plano e autorização reutilizam essa
fotografia; DDL e novos handshakes invalidam-na quando necessário. Também foi
reduzida a zeragem de vetores temporários em `Srv_sqlrow()` e o classificador de
`SELECT` comum deixou de testar comandos administrativos incompatíveis.

Na instância temporária, a leitura de metadados caiu de 603 para 301 chamadas
em 100 consultas simples. O `authcheck` confirmou que a invalidação entre
conexões não deixa grants ou credenciais obsoletos.

Os detalhes e limitações da medição estão em
[`auditoria-desempenho-subspace-2026-09-22.md`](auditoria-desempenho-subspace-2026-09-22.md).

## Como reproduzir

Os testes locais de protocolo são executados com:

```sh
make mssqlcheck tdscheck dialetocheck
make authcheck
```

Para a bateria comparativa, use os clientes em `scripts/bench.sh` e
`scripts/benchmssql.py`, sempre registrando servidor, porta, número de linhas,
repetições e política de durabilidade. O benchmark TDS é executado com
`pymssql` contra a porta 1416; ele não deve ser confundido com o teste de
conformidade `mssqlcheck`.

## Mapa da documentação

- [`RELATORIO_EXECUTIVO.md`](RELATORIO_EXECUTIVO.md): resumo executivo em português.
- [`EXECUTIVE_REPORT.md`](EXECUTIVE_REPORT.md): executive summary in English.
- [`WALKTHROUGH.md`](WALKTHROUGH.md): roteiro de reprodução e interpretação.
- [`DIALETO_MSSQL.md`](DIALETO_MSSQL.md): referência T-SQL/TDS.
- [`DIALETO_POSTGRES.md`](DIALETO_POSTGRES.md): referência PostgreSQL/libpq.
- [`MANUAL.md`](MANUAL.md): operação e administração.
- [`atualizacao-0.5.5.md`](atualizacao-0.5.5.md): mudanças da versão 0.5.5.
- [`atualizacao-0.5.7.md`](atualizacao-0.5.7.md): mudanças da versão 0.5.7
  (desempenho e conformidade dos três dialetos).
- [`parecer-desempenho-2026-09-22.md`](parecer-desempenho-2026-09-22.md):
  auditoria de desempenho que originou a 0.5.7.
- [`verificacao-mssql-2026-09-23.md`](verificacao-mssql-2026-09-23.md),
  [`verificacao-postgres-2026-09-23.md`](verificacao-postgres-2026-09-23.md),
  [`verificacao-mysql-2026-09-23.md`](verificacao-mysql-2026-09-23.md):
  conformidade de cada dialeto contra especificação e motor de referência real.

Números históricos que não tenham comando, data, host e configuração de
durabilidade identificados devem ser tratados como histórico, não como
resultado atual.

## Bateria de 100.000 registros — `root@subspace`

Execução de 2026-09-22, três repetições, mediana, cliente correspondente a
cada protocolo. MariaDB e PostgreSQL oficiais foram medidos com a configuração
de durabilidade corrente do servidor; não se deve compará-los como `fsync=0`
sem repetir a bateria com essa política igualada.

| Operação | SchipDB Unix | SchipDB MySQL TCP | SchipDB PostgreSQL TCP | MariaDB 11.8 | PostgreSQL 17.11 | SchipMSSQL TDS |
|---|---:|---:|---:|---:|---:|---:|
| INSERT autocommit | 35.523 | 26.824 | 19.865 | 973 | 15.759 | 24.666 |
| INSERT transação | 36.075 | 27.340 | 20.374 | 27.385 | 17.398 | 25.017 |
| SELECT pontual | 55.104 | 37.092 | 24.257 | 18.161 | 16.383 | 17.730 |
| SELECT faixa (100) | 6.523 | 6.116 | 5.229 | 5.520 | 4.527 | 3.264 |
| COUNT filtrado | 36.913 | 26.579 | 19.453 | 15.884 | 5.898 | 14.961 |
| JOIN filtro 1ª | 10.315 | 9.039 | 7.894 | 7.708 | 5.089 | 4.265 |
| JOIN filtro 2ª | 10.981 | 9.865 | 8.241 | 7.772 | 5.257 | 4.367 |
| UPDATE por chave | 32.507 | 25.104 | 19.203 | 933 | 14.132 | 20.209 |
| DELETE por chave | 34.135 | 26.283 | 20.006 | 934 | 15.679 | 21.977 |
| ROLLBACK (200×20) | 36.254 | 27.162 | 19.962 | 24.895 | 17.698 | 26.206 |

Valores em operações por segundo. O teste TDS usou `scripts/benchmssql.py` com
`pymssql` contra a porta 1416 e o banco temporário `bench_mssql_audit`. O
endpoint MSSQL oficial em 1433 respondeu na rede, mas as credenciais `sa`
disponíveis no ambiente não foram aceitas; por isso não há uma coluna oficial
1433 nesta rodada e nenhum número foi inventado para preenchê-la.

## Benchmarks embarcados e JSON

Os executáveis locais recompilados também foram medidos com 100.000 registros e
três repetições. A API nativa mede operações Pt/Lt diretamente na engine e não
é comparável a um protocolo de rede.

| Operação | SchipDB SQL embarcado | SchipDB API nativa |
|---|---:|---:|
| INSERT autocommit | 124.351 | 1.127.829 |
| INSERT transação | 124.613 | — |
| SELECT pontual | 385.489 | 6.048.761 |
| SELECT faixa | 15.969 | 115.515 |
| COUNT filtrado | 75.755 | 93.004 |
| JOIN | 19.691 | 395.301 |
| UPDATE por chave | 67.560 | 1.240.198 |
| DELETE por chave | 79.554 | 969.160 |
| ROLLBACK (200×20) | 65.501 | — |

No teste JSON do SchipDB (100.000 linhas, três repetições), foram medidos
**26.359 op/s** em INSERT autocommit, **26.648 op/s** em INSERT transacional,
**58.005 op/s** em SELECT do payload e **29.706 op/s** em UPDATE do payload.
O ensaio JSON equivalente na MariaDB foi interrompido após progresso parcial
porque o autocommit com durabilidade corrente mantinha carga prolongada; ele
não é usado como comparação numérica nesta edição.
