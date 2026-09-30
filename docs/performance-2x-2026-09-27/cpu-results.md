# CPU por consulta — mediana de três lotes

Tempos em µs. Razão maior que 1 favorece Schip. Todos por TCP local.
MariaDB/PostgreSQL: rodada perf8-tcp; Schip: versão indicada no arquivo de entrada.

| Caso | Schip/MySQL | MariaDB | Maria/Schip | Schip/PG | PostgreSQL | PG/Schip |
|---|---:|---:|---:|---:|---:|---:|
| between-wide-first | 26.5 | 52.0 | 1.96× | 29.5 | 84.5 | 2.86× |
| between-narrow-first | 26.5 | 51.5 | 1.94× | 29.5 | 85.0 | 2.88× |
| between-gt | 30.0 | 52.5 | 1.75× | 31.5 | 89.0 | 2.83× |
| between-lt | 30.0 | 51.0 | 1.70× | 33.0 | 89.5 | 2.71× |
| between-only | 23.5 | 47.0 | 2.00× | 26.0 | 59.0 | 2.27× |
| pk | 22.5 | 38.5 | 1.71× | 25.0 | 54.0 | 2.16× |
| redundant-upper | 28.5 | 50.0 | 1.75× | 30.5 | 76.5 | 2.51× |
| fractional | 26.0 | 51.5 | 1.98× | 29.0 | 1700.0 | 58.62× |
| in | 24.0 | 52.5 | 2.19× | 27.0 | 58.0 | 2.15× |
| sum | 800.0 | 1960.0 | 2.45× | 820.0 | 660.0 | 0.80× |
| groups | 1400.0 | 4120.0 | 2.94× | 1400.0 | 1520.0 | 1.09× |
| join-limit | 32.5 | 50.0 | 1.54× | 38.5 | 124.0 | 3.22× |
| join-not-null | 32.0 | 50.5 | 1.58× | 35.5 | 125.0 | 3.52× |

Pelo menos 2× nesta mediana: 4/13 contra MariaDB e 11/13 contra PostgreSQL.
Valores próximos do limiar não demonstram uma vantagem universal; consulte as amostras brutas.
Esta matriz cobre 13 casos de SELECT, não toda a bateria clássica nem todos os dialetos.
