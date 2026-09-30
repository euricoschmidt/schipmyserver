# Resultados — Subspace, 27/09/2026

Operações/s; mediana de três repetições. Ver metodologia e durabilidade no relatório.

## 20,000 linhas

| Operação | schip-unix-20000 | schip-mysql-20000 | schip-pg-auth-20000 | schip-tds-canonical-20000 | maria-tcp-20000 | maria-unix-20000 | pg-20000 | sqlite-off-20000 | sqlite-full-20000 | benchemb-20000 | benchnative-20000 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| insert autocommit | 46,809 | 35,842 | 24,538 | 21,790 | 951 | 1,014 | 16,011 | 69,338 | 314 | 192,161 | — |
| insert em transacao | 48,981 | 36,600 | 25,110 | 22,381 | 28,891 | 34,210 | 18,215 | 251,565 | 229,526 | 192,411 | — |
| select pontual | 49,361 | 35,830 | 23,450 | 16,861 | 19,076 | 21,653 | 17,207 | 155,640 | 100,294 | 516,778 | 7,415,361 |
| select faixa (100) | 26,739 | 22,184 | 16,718 | 12,370 | 13,450 | 14,177 | 11,974 | 63,723 | 51,974 | 162,689 | — |
| count(*) filtrado | 47,987 | 34,029 | 23,429 | 17,165 | 18,639 | 21,130 | 13,937 | 152,190 | 102,649 | 242,573 | — |
| join filtro na 1a | 22,061 | 18,925 | 14,727 | 8,861 | 11,659 | 12,370 | 10,120 | 46,956 | 39,775 | 86,544 | — |
| join filtro na 2a | 23,233 | 19,675 | 15,102 | 9,044 | 11,700 | 12,482 | 10,040 | 50,075 | 42,428 | 96,262 | — |
| update por chave | 36,832 | 29,673 | 21,501 | 20,537 | 874 | 932 | 14,221 | 90,871 | 305 | 126,065 | 2,199,063 |
| delete por chave | 39,669 | 31,552 | 22,544 | 22,627 | 909 | 968 | 16,314 | 76,367 | 289 | 149,155 | 1,460,807 |
| rollback (200x20) | 48,605 | 36,511 | 25,223 | 23,576 | 26,403 | 32,592 | 18,300 | 241,167 | 207,458 | 182,884 | — |
| insert | — | — | — | — | — | — | — | — | — | — | 1,706,029 |
| select faixa (100, Pt/Lt) | — | — | — | — | — | — | — | — | — | — | 1,136,884 |
| count(*) filtrado (Pt/Lt) | — | — | — | — | — | — | — | — | — | — | 1,128,849 |
| join (Pt/Lt) | — | — | — | — | — | — | — | — | — | — | 1,128,961 |

## 100,000 linhas

| Operação | schip-unix-100000 | schip-mysql-100000 | schip-pg-auth-100000 | schip-tds-canonical-100000 | maria-tcp-100000 | maria-unix-100000 | pg-100000 | sqlite-off-100000 | benchemb-100000 | benchnative-100000 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| insert autocommit | 46,993 | 35,980 | 24,927 | 21,887 | 981 | 1,039 | 16,130 | 66,235 | 184,949 | — |
| insert em transacao | 48,337 | 36,464 | 25,561 | 22,371 | 28,633 | 34,770 | 17,976 | 240,034 | 193,766 | — |
| select pontual | 51,041 | 36,175 | 24,020 | 16,754 | 19,331 | 21,209 | 16,546 | 151,075 | 530,689 | 7,354,853 |
| select faixa (100) | 9,211 | 8,598 | 7,385 | 4,298 | 5,517 | 5,736 | 3,098 | 14,349 | 43,789 | — |
| count(*) filtrado | 34,982 | 26,750 | 19,164 | 15,140 | 16,204 | 17,551 | 3,305 | 111,321 | 95,682 | — |
| join filtro na 1a | 13,022 | 11,517 | 9,484 | 4,670 | 7,981 | 8,494 | 3,105 | 25,320 | 39,760 | — |
| join filtro na 2a | 13,723 | 12,225 | 10,238 | 4,966 | 7,933 | 8,338 | 3,101 | 26,712 | 47,337 | — |
| update por chave | 37,701 | 29,244 | 21,331 | 20,488 | 987 | 945 | 14,414 | 93,039 | 126,588 | 2,288,296 |
| delete por chave | 39,655 | 31,020 | 22,558 | 23,179 | 946 | 997 | 15,814 | 72,557 | 149,258 | 1,546,829 |
| rollback (200x20) | 48,618 | 37,058 | 25,392 | 23,213 | 24,651 | 29,881 | 18,404 | 212,619 | 185,524 | — |
| insert | — | — | — | — | — | — | — | — | — | 1,762,158 |
| select faixa (100, Pt/Lt) | — | — | — | — | — | — | — | — | — | 238,144 |
| count(*) filtrado (Pt/Lt) | — | — | — | — | — | — | — | — | — | 229,362 |
| join (Pt/Lt) | — | — | — | — | — | — | — | — | — | 464,979 |

## Comparação histórica — 100 mil linhas

| Protocolo | Operação | 22/09 | 27/09 | Razão atual/anterior |
|---|---|---:|---:|---:|
| schip-unix | insert autocommit | 35,523 | 46,993 | 1.32× |
| schip-unix | insert em transacao | 36,075 | 48,337 | 1.34× |
| schip-unix | select pontual | 55,104 | 51,041 | 0.93× |
| schip-unix | select faixa (100) | 6,523 | 9,211 | 1.41× |
| schip-unix | count(*) filtrado | 36,913 | 34,982 | 0.95× |
| schip-unix | join filtro na 1a | 10,315 | 13,022 | 1.26× |
| schip-unix | join filtro na 2a | 10,981 | 13,723 | 1.25× |
| schip-unix | update por chave | 32,507 | 37,701 | 1.16× |
| schip-unix | delete por chave | 34,135 | 39,655 | 1.16× |
| schip-unix | rollback (200x20) | 36,254 | 48,618 | 1.34× |
| schip-mysql | insert autocommit | 26,824 | 35,980 | 1.34× |
| schip-mysql | insert em transacao | 27,340 | 36,464 | 1.33× |
| schip-mysql | select pontual | 37,092 | 36,175 | 0.98× |
| schip-mysql | select faixa (100) | 6,116 | 8,598 | 1.41× |
| schip-mysql | count(*) filtrado | 26,579 | 26,750 | 1.01× |
| schip-mysql | join filtro na 1a | 9,039 | 11,517 | 1.27× |
| schip-mysql | join filtro na 2a | 9,865 | 12,225 | 1.24× |
| schip-mysql | update por chave | 25,104 | 29,244 | 1.16× |
| schip-mysql | delete por chave | 26,283 | 31,020 | 1.18× |
| schip-mysql | rollback (200x20) | 27,162 | 37,058 | 1.36× |
| schip-pg-auth | insert autocommit | 19,865 | 24,927 | 1.25× |
| schip-pg-auth | insert em transacao | 20,374 | 25,561 | 1.25× |
| schip-pg-auth | select pontual | 24,257 | 24,020 | 0.99× |
| schip-pg-auth | select faixa (100) | 5,229 | 7,385 | 1.41× |
| schip-pg-auth | count(*) filtrado | 19,453 | 19,164 | 0.99× |
| schip-pg-auth | join filtro na 1a | 7,894 | 9,484 | 1.20× |
| schip-pg-auth | join filtro na 2a | 8,241 | 10,238 | 1.24× |
| schip-pg-auth | update por chave | 19,203 | 21,331 | 1.11× |
| schip-pg-auth | delete por chave | 20,006 | 22,558 | 1.13× |
| schip-pg-auth | rollback (200x20) | 19,962 | 25,392 | 1.27× |
| schip-tds-canonical | insert autocommit | 24,666 | 21,887 | 0.89× |
| schip-tds-canonical | insert em transacao | 25,017 | 22,371 | 0.89× |
| schip-tds-canonical | select pontual | 17,730 | 16,754 | 0.94× |
| schip-tds-canonical | select faixa (100) | 3,264 | 4,298 | 1.32× |
| schip-tds-canonical | count(*) filtrado | 14,961 | 15,140 | 1.01× |
| schip-tds-canonical | join filtro na 1a | 4,265 | 4,670 | 1.09× |
| schip-tds-canonical | join filtro na 2a | 4,367 | 4,966 | 1.14× |
| schip-tds-canonical | update por chave | 20,209 | 20,488 | 1.01× |
| schip-tds-canonical | delete por chave | 21,977 | 23,179 | 1.05× |
| schip-tds-canonical | rollback (200x20) | 26,206 | 23,213 | 0.89× |
| maria-tcp | insert autocommit | 973 | 981 | 1.01× |
| maria-tcp | insert em transacao | 27,385 | 28,633 | 1.05× |
| maria-tcp | select pontual | 18,161 | 19,331 | 1.06× |
| maria-tcp | select faixa (100) | 5,520 | 5,517 | 1.00× |
| maria-tcp | count(*) filtrado | 15,884 | 16,204 | 1.02× |
| maria-tcp | join filtro na 1a | 7,708 | 7,981 | 1.04× |
| maria-tcp | join filtro na 2a | 7,772 | 7,933 | 1.02× |
| maria-tcp | update por chave | 933 | 987 | 1.06× |
| maria-tcp | delete por chave | 934 | 946 | 1.01× |
| maria-tcp | rollback (200x20) | 24,895 | 24,651 | 0.99× |
| pg | insert autocommit | 15,759 | 16,130 | 1.02× |
| pg | insert em transacao | 17,398 | 17,976 | 1.03× |
| pg | select pontual | 16,383 | 16,546 | 1.01× |
| pg | select faixa (100) | 4,527 | 3,098 | 0.68× |
| pg | count(*) filtrado | 5,898 | 3,305 | 0.56× |
| pg | join filtro na 1a | 5,089 | 3,105 | 0.61× |
| pg | join filtro na 2a | 5,257 | 3,101 | 0.59× |
| pg | update por chave | 14,132 | 14,414 | 1.02× |
| pg | delete por chave | 15,679 | 15,814 | 1.01× |
| pg | rollback (200x20) | 17,698 | 18,404 | 1.04× |

## CPU dos casos específicos

| Banco | Caso | Execuções por lote | Mediana CPU (s) | Mediana parede (s) |
|---|---|---:|---:|---:|
| schip-pg | between-wide-first | 10000 | 0.420 | 0.5983 |
| schip-pg | between-narrow-first | 10000 | 0.430 | 0.6074 |
| schip-pg | between-gt | 10000 | 0.450 | 0.6339 |
| schip-pg | between-lt | 10000 | 0.450 | 0.6244 |
| schip-pg | between-only | 10000 | 0.380 | 0.5533 |
| schip-pg | pk | 10000 | 0.290 | 0.4748 |
| schip-pg | redundant-upper | 10000 | 0.430 | 0.6102 |
| schip-pg | fractional | 10000 | 0.430 | 0.6024 |
| schip-pg | in | 10000 | 0.400 | 0.5766 |
| schip-pg | sum | 1000 | 0.770 | 0.8419 |
| schip-pg | groups | 100 | 0.190 | 0.1966 |
| schip-pg | join-limit | 100 | 0.620 | 0.6293 |
| postgres | between-wide-first | 10000 | 0.850 | 1.0176 |
| postgres | between-narrow-first | 10000 | 0.850 | 1.0328 |
| postgres | between-gt | 10000 | 0.890 | 1.0641 |
| postgres | between-lt | 10000 | 0.900 | 1.0927 |
| postgres | between-only | 10000 | 0.580 | 0.7549 |
| postgres | pk | 10000 | 0.540 | 0.7078 |
| postgres | redundant-upper | 10000 | 0.780 | 0.9443 |
| postgres | fractional | 10000 | 17.000 | 17.6216 |
| postgres | in | 10000 | 0.590 | 0.7545 |
| postgres | sum | 1000 | 0.660 | 0.7274 |
| postgres | groups | 100 | 0.150 | 0.1592 |
| postgres | join-limit | 100 | 0.020 | 0.0165 |
| maria | between-wide-first | 10000 | 0.510 | 0.7772 |
| maria | between-narrow-first | 10000 | 0.510 | 0.7838 |
| maria | between-gt | 10000 | 0.520 | 0.7952 |
| maria | between-lt | 10000 | 0.540 | 0.8218 |
| maria | between-only | 10000 | 0.490 | 0.7640 |
| maria | pk | 10000 | 0.380 | 0.6663 |
| maria | redundant-upper | 10000 | 0.500 | 0.7812 |
| maria | fractional | 10000 | 0.540 | 0.8098 |
| maria | in | 10000 | 0.530 | 0.8136 |
| maria | sum | 1000 | 1.950 | 2.0434 |
| maria | groups | 100 | 0.410 | 0.4236 |
| maria | join-limit | 100 | 0.020 | 0.0251 |

## Sysbench: consultas pontuais, chaves existentes

| Banco/transporte | Threads | Rodadas | Mediana QPS | Mín–máx QPS | CPU serviço µs/query |
|---|---:|---:|---:|---:|---:|
| maria-tcp | 1 | 3 | 24,596 | 24,429–24,661 | 36.17 |
| maria-tcp | 8 | 3 | 162,034 | 160,591–166,120 | 36.12 |
| maria-unix | 1 | 3 | 27,657 | 27,389–28,672 | 32.60 |
| maria-unix | 8 | 3 | 197,712 | 181,559–201,412 | 30.85 |
| schip-tcp | 1 | 3 | 38,447 | 38,261–38,545 | 19.99 |
| schip-tcp | 8 | 3 | 238,484 | 220,057–248,846 | 18.88 |
| schip-unix | 1 | 3 | 53,715 | 48,096–55,223 | 14.26 |
| schip-unix | 8 | 3 | 317,627 | 296,896–333,616 | 13.59 |

## JOIN LIMIT: confirmação em lotes maiores

| Banco | Execuções/lote | CPU mediana (s) | CPU por consulta (µs) |
|---|---:|---:|---:|
| schip-pg | 1000 | 6.27 | 6270 |
| postgres | 1000 | 0.12 | 120 |
| maria | 1000 | 0.05 | 50 |
