# Investigação de SELECT por PK na 0.5.5

Data: 22/09/2026. Comparação com os pacotes preservados da 0.5.2.

## Pergunta

O relato recebido foi de 58.528 para 36.950 QPS com uma thread (-36,9%) e
de 282.385 para 237.033 com oito threads (-16,1%). Os comandos e logs exatos
dessas duas medições não foram localizados; portanto esses números não são
uma comparação reproduzida nesta investigação.

## Evidência no código e nas syscalls

`Tsql_exec_cb_len()` chama `Tdb_fkeys_refresh()` antes de executar qualquer
instrução. Mesmo sem FKs, essa função lê a geração do esquema por meio de
`Tdb_schema_generation()`, que faz um `pread()` de 8 bytes. O servidor e o
cache de planos já consultavam essa geração.

Com `strace`, para 100 SELECTs, foram contadas estas leituras de `schema.gen`:

| Variante | Leituras |
|---|---:|
| 0.5.2 | 200 |
| 0.5.5 | 301 |
| 0.5.5 com refresh de FK desativado para diagnóstico | 201 |

A diferença confirma uma syscall adicional por consulta; as contagens também
incluem a inicialização da conexão/cache. Não se trata de percorrer listas de filhos ou de
ler os arquivos `.lkn` a cada SELECT por PK.

## Método

- Host subspace: Intel i7-9700, 8 CPUs, kernel 6.12.107+deb13-amd64,
  sysbench 1.0.20.
- Pacotes completos extraídos em diretórios isolados, com suas respectivas
  bibliotecas. Nenhum pacote de produção foi substituído.
- Servidores temporários com oito workers, portas 13366/15366/11366 e sockets
  próprios; base `bench`, uma tabela `sbtest1`, 10.000 registros, sem FKs.
- A variante de diagnóstico usa `LD_PRELOAD` para substituir somente
  `Tdb_fkeys_refresh()` por retorno de sucesso. Isso serve exclusivamente
  para isolar o custo neste banco sem FKs; não é uma correção utilizável em
  produção, pois remove a detecção de alterações de esquema/links.
- TCP: três execuções de 10 segundos por variante/thread,
  `--db-ps-mode=disable`, dados em tmpfs.
- Socket: três execuções de 8 segundos por variante/thread,
  `--db-ps-mode=auto`; CPU somada do servidor e de seus workers usando
  `/proc/PID/stat`, dividida pelo total de consultas. Rodadas em tmpfs e em
  ext4; a ordem das variantes é alternada na rodada ext4.
- `perf record -e cycles -g` coletou amostras dos workers em execuções
  separadas; `strace` também foi separado das medições de desempenho.
- O host mantém seus serviços usuais: os resultados têm ruído e não
  representam um ambiente dedicado. TCP e socket não devem ser comparados
  entre si como se fossem a mesma configuração.

## Primeira comparação: TCP, tmpfs

Medianas de três execuções, QPS:

| Variante | 1 thread | 8 threads |
|---|---:|---:|
| 0.5.2 | 39.827 | 284.620 |
| 0.5.5 | 40.456 | 265.756 |
| 0.5.5 sem refresh, diagnóstico | 40.630 | 272.631 |

Neste cenário, a queda original em uma thread não se reproduziu. Em oito
threads houve queda de 6,6%, com recuperação parcial ao remover a leitura.

## Socket, tmpfs

Medianas de três execuções; CPU em microssegundos por consulta:

| Variante | QPS, 1 thread | CPU/consulta | QPS, 8 threads | CPU/consulta |
|---|---:|---:|---:|---:|
| 0.5.2 | 67.746 | 10,774 | 430.630 | 11,667 |
| 0.5.5 | 65.438 | 11,230 | 353.902 | 12,775 |
| 0.5.5 sem refresh, diagnóstico | 67.163 | 10,830 | 443.671 | 11,245 |

## Socket, ext4 (mesmo tipo de filesystem da produção)

Medianas de três execuções; CPU em microssegundos por consulta:

| Variante | QPS, 1 thread | CPU/consulta | QPS, 8 threads | CPU/consulta |
|---|---:|---:|---:|---:|
| 0.5.2 | 66.704 | 11,036 | 477.491 | 10,398 |
| 0.5.5 | 66.068 | 11,029 | 455.252 | 10,676 |
| 0.5.5 sem refresh, diagnóstico | 67.051 | 11,035 | 468.275 | 10,592 |

A diferença de QPS foi de -1,0% com uma thread e -4,7% com oito threads.
A CPU por consulta ficou praticamente igual com uma thread e aumentou
2,7% com oito. Retirar o refresh recuperou parte do QPS, mas o efeito em
CPU foi pequeno neste cenário. Com três repetições em host compartilhado,
essas diferenças pequenas não permitem uma estimativa precisa do custo.

## Conclusão e direção de correção

A suspeita tem fundamento: foi introduzida uma leitura de geração por
consulta, inclusive em SELECT por PK de tabela sem FK. Em tmpfs/socket,
a variante de diagnóstico recuperou desempenho e reduziu o custo de CPU;
em ext4 o efeito foi menor. Não se confirmou a perda relatada de 36,9%
com uma thread nem se demonstrou que o refresh explique integralmente
os números originais. Transporte, filesystem, prepared statements e
carga do host precisam ser iguais na comparação.

O `perf` da rodada TCP teve cerca de 37 mil amostras por versão, sem
amostras perdidas nas versões 0.5.2/0.5.5. Na 0.5.5, o tempo próprio de
`Tdb_fkeys_refresh` foi 0,18%; esse percentual **não** inclui o custo de
seus descendentes e syscalls. O perfil ficou distribuído entre execução
SQL, libc e rede. O experimento controlado e a contagem de syscalls são
evidências mais diretas do custo adicional do que esse percentual isolado.

A correção indicada é compartilhar uma leitura de geração por instrução
entre a atualização de handles de FK e a validação do cache de planos,
preservando a detecção de DDL e reconstrução de links por outro processo.
Não basta remover o refresh nem pulá-lo permanentemente quando o banco
não tem FKs: outro processo pode adicionar uma FK ou substituir os links.
Essa mudança ainda precisa ser implementada e validada com testes de
invalidação entre workers e reconstrução de FK; não foi aplicada nesta
investigação.

Nenhum código executável, serviço ou banco de produção foi alterado.
Todos os servidores temporários foram encerrados; o serviço de produção
permaneceu ativo.

## Artefatos e reprodução

No subspace: `/tmp/fk-perf-investigation/` contém logs individuais, resultados
JSONL, traces e `perf.data`. Os scripts são `/tmp/fk-perf-bench.sh`,
`/tmp/fk-perf-cpu.py`, `/tmp/fk-perf-cpu-ext4.py`,
`/tmp/fk-perf-strace.sh` e `/tmp/fk-perf-summary.py`.

SHA-256 dos pacotes:

- 0.5.2: `0ea5a93514dd5a4552358b273b762a253e36675a24e771ff44b894126721a4a5`
- 0.5.5: `4f3b440c1225634e19c9634cb93598d8a6e650d0f007b79b88eb773f8e45a7d2`
