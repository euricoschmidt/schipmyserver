# Bateria clássica — 20 mil linhas, três repetições

Operações/s, mediana de tempo de parede dos clientes C; todos por TCP local.
Schip sem garantia equivalente a fsync/commit; MariaDB flush=1; PostgreSQL fsync=off.
Razões de escrita incluem essas diferenças de durabilidade. Não equivalem a ganhos de CPU.

| Caso | Schip/MySQL | MariaDB | Schip/Maria | Schip/PG | PostgreSQL | Schip/PG ref. |
|---|---:|---:|---:|---:|---:|---:|
| insert autocommit | 33622 | 953 | 35.28× | 32427 | 16373 | 1.98× |
| insert em transacao | 34243 | 29155 | 1.17× | 33571 | 17928 | 1.87× |
| select pontual | 34065 | 18974 | 1.80× | 31128 | 16573 | 1.88× |
| select faixa (100) | 21496 | 13783 | 1.56× | 20146 | 8388 | 2.40× |
| count(*) filtrado | 32366 | 18829 | 1.72× | 30301 | 8289 | 3.66× |
| join filtro na 1a | 17992 | 11751 | 1.53× | 16900 | 6252 | 2.70× |
| join filtro na 2a | 18692 | 11655 | 1.60× | 17301 | 6469 | 2.67× |
| update por chave | 28285 | 924 | 30.61× | 27261 | 13966 | 1.95× |
| delete por chave | 29656 | 912 | 32.52× | 29195 | 16071 | 1.82× |
| rollback (200x20) | 33871 | 26095 | 1.30× | 31740 | 18180 | 1.75× |
