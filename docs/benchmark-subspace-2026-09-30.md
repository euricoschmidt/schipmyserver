> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Benchmark subspace — 2026-09-30 (0.5.15, 8 workers)

SchipMyServer `0.5.15+schip1`, host `subspace` (8 núcleos), servidor reiniciado
com `-w 8` (antes `-w 16`, o dobro dos núcleos). Bateria sequencial, sem
outro cliente ativo. Logs brutos: `/root/bench_0930/` no `subspace`.

Este documento **substitui** os números da rodada de 2026-09-30 do Gemini
(35k/123k/233k QPS no `point_select`): aquela rodada foi medida logo depois de
MariaDB/PostgreSQL/MSSQL e não se reproduz — o mesmo binário deu 49k/169k/302k.

## bench — protocolo MySQL (N=20.000, 3 repetições, mediana, op/s)

| Workload | SchipSocket | SchipTCP (3316) | MariaDB 11.8 |
|---|---:|---:|---:|
| INSERT autocommit | 32.182 | 26.260 | 975 |
| INSERT transação | 34.364 | 27.717 | 28.705 |
| SELECT pontual | 44.638 | 33.890 | 18.402 |
| SELECT faixa (100) | 24.695 | 21.275 | 13.391 |
| COUNT(*) filtrado | 43.353 | 33.419 | 18.630 |
| JOIN filtro 1ª tabela | 20.728 | 17.995 | 11.687 |
| JOIN filtro 2ª tabela | 21.838 | 18.387 | 11.399 |
| UPDATE por chave | 33.692 | 28.443 | 939 |
| DELETE por chave | 36.728 | 29.827 | 986 |
| ROLLBACK (200×20) | 32.276 | 27.934 | 26.839 |

MSSQL (1416) não foi remedido nesta rodada.

## benchpg — protocolo PostgreSQL (N=20.000, mediana, op/s)

| Workload | SchipPG (5416) | PostgreSQL 17.11 |
|---|---:|---:|
| INSERT autocommit | 19.436 | 16.486 |
| INSERT transação | 20.211 | 18.051 |
| SELECT pontual | 22.006 | 17.293 |
| SELECT faixa (100) | 15.723 | 11.118 |
| COUNT(*) filtrado | 22.098 | 14.666 |
| JOIN filtro 1ª tabela | 13.754 | 9.879 |
| JOIN filtro 2ª tabela | 14.129 | 10.170 |
| UPDATE por chave | 19.926 | 14.513 |
| DELETE por chave | 21.337 | 16.288 |
| ROLLBACK (200×20) | 20.264 | 18.454 |

O PostgreSQL de referência variou bastante entre rodadas (COUNT 8,5k na rodada
do Gemini, 14,7k nesta); a vantagem sobre ele depende da rodada.

## sysbench oltp_point_select — socket Unix (`bench.sbtest1`, 20k linhas, 15 s)

| Threads | Rodadas (QPS) | Mediana |
|---:|---|---:|
| 1 | 49.097 / 49.354 / 49.289 | **49.289** |
| 4 | 123.461 / 169.157 / 168.400 | **168.400** |
| 8 | 306.449 / 306.235 / 303.921 | **306.235** |

A 1ª rodada de 4 threads (123k) é um outlier de ~27%; a mediana a descarta.
Com `-w 16` (mesma máquina, horas antes): 1t ≈ 49,3k, 4t ≈ 169,6k, 8t = 242k a
302k. Com `-w 8` o resultado de 8 threads ficou estável (±0,5%) e ≈ igual ao
melhor caso de 16 workers.

## Leitura

- Não há regressão do `point_select` na 0.5.15: 49k (1t) e 306k (8t) ficam
  perto/acima dos 58k e 282k atribuídos à 0.5.2.
- `-w 8` (= núcleos) reduz a variância em 8 threads; o desempenho médio não
  caiu.
- Não rodados aqui: pgbench -S, memória (PSS) e disco; os números do relatório
  anterior nesses itens não foram refeitos.
