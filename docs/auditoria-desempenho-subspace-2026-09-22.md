> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Auditoria de desempenho no `root@subspace` — 2026-09-22

## Escopo

Foi usada a instalação de homologação do `schipmyserver` em `root@subspace`, sem parar o serviço e sem alterar os bancos existentes. Os testes do banco usaram somente leituras em `bench.sbtest1`. Para separar o custo do servidor de tráfego concorrente, também foi iniciado um servidor temporário com raiz em `/var/tmp/schip-audit-ext4`; ele foi encerrado e os arquivos temporários foram removidos ao fim de cada ensaio.

## Reprodução

`sysbench oltp_point_select`, 10 segundos, tabela com 10.000 linhas:

| Transporte | Threads | Resultado observado |
|---|---:|---:|
| TCP | 1 | 36.746–36.823 QPS |
| TCP | 8 | 200.283–251.082 QPS |
| socket Unix | 1 | 55.164–55.908 QPS |
| socket Unix | 8 | 178.533–327.674 QPS |

O TCP reproduz a observação reportada (36.950 QPS em uma thread e aproximadamente 237 mil em oito). O socket Unix é mais rápido em uma thread, mas o resultado de oito threads variou bastante por carga concorrente do host.

## Perfil de CPU

Durante o teste TCP de uma thread, os maiores custos próprios foram:

- `memset`: 7,90%;
- `strlen`: 4,71%;
- `strncasecmp`: 4,39%;
- formatação `printf`: 4,08%;
- `Tbuf_write`: 3,88%;
- `memmove`: 3,40%;
- `strcasecmp`: 2,76%;
- `Tsql_exec_cb_len`: 2,48%.

`Tschiptree_find_raw` ficou em 0,69% e `pthread_mutex_lock`/`unlock` somados em cerca de 0,52%. Portanto, o caminho de leitura da árvore mmap não está bloqueado por mutex; o mutex aparece principalmente nos caminhos de mutação. A hipótese de contenção global do mmap não explica a regressão do `SELECT` por chave.

O contador de schema apareceu em 0,43%, `Tdb_fkeys_refresh` em 0,20% e a leitura física (`pread`) em 0,27% no perfil agregado. Cada item isolado é pequeno, mas a frequência por consulta é desnecessária.

## Leituras duplicadas de metadados

No servidor temporário, sem FKs e sem tráfego externo, `strace` contou 603 leituras de oito bytes para 100 consultas: 302 no descritor de `mysql/sets/generation.auth` e 301 no descritor de `table.schema.gen`. Isso equivale a aproximadamente três leituras do contador de autenticação e três do contador de schema por `SELECT` simples.

As chamadas vêm de pontos independentes do fluxo:

1. `Myauth_statement_begin()` sincroniza o cache no começo do comando;
2. o despacho/classificação de SQL percorre novamente as rotinas de autenticação;
3. a autorização consulta o cache outra vez;
4. `Srv_dbslot_refresh()` verifica a geração do schema por comando;
5. `Tdb_fkeys_refresh()` verifica a mesma geração;
6. o cache de planos verifica a geração novamente.

O contador é barato comparado à releitura de tabelas, mas três `pread` de cada tipo em toda consulta aumentam instruções, chamadas de função e pressão de cache. Esse é o primeiro alvo seguro da correção: propagar um contexto de comando com as gerações já lidas e reutilizá-las em todos esses pontos. A invalidação entre comandos continua preservada.

## Prepared statements

O A/B com `--db-ps-mode=auto` e `--db-ps-mode=disable` não apontou o prepared statement como causa principal:

- uma thread: 36.858,60 contra 36.675,08 QPS;
- oito threads: 225.606 contra 212.260 QPS.

A diferença ficou dentro da variação observada e não justifica a queda histórica.

## Outras oportunidades

O perfil mostra custo relevante na montagem da resposta. `Srv_sqlrow()` cria um `Tbuf` para cada coluna variável e converte os valores antes de escrever a linha; isso ocorre mesmo no resultado pequeno do `oltp_point_select`. A redução de alocações e cópias nesse ponto deve vir depois da eliminação das validações duplicadas.

Também há duas varreduras de texto por consulta: o classificador de palavras-chave de `sql_exec_cb_len_impl()` e o parser SQL. Para `SELECT` simples, um primeiro token já conhecido poderia evitar a varredura completa de recursos opcionais (WINDOW/FETCH/LIMIT etc.). As funções `strlen`/`strcasecmp`/`strncasecmp` somam mais de 11% do perfil, o que torna essa otimização relevante.

## Ordem recomendada

1. Repetir o teste TCP e socket em janela ociosa do host, com três repetições por ponto, para comparar a versão corrigida.
2. Encurtar a classificação duplicada do SQL, depois de medir a variação do host.
3. Atualizar o serviço permanente do `subspace` somente após essa comparação final.

Não há evidência nesta auditoria de que remover o mutex do caminho de leitura ou retirar a lógica de FK resolva a regressão; a árvore já lê sem mutex e o custo medido da rotina de FK é pequeno. O ganho provável está em retirar trabalho repetido do caminho comum.

## Primeira otimização aplicada

Foi implementada e testada a fotografia da geração do schema por comando. FK, cache de plano e DDL reutilizam a leitura inicial; o caminho de DDL faz uma nova leitura depois de incrementar a geração. O teste de FK continuou com 1.196 verificações e zero falhas.

Em seguida, `generation.auth` passou a ser lido uma vez por comando e reutilizado pela classificação e autorização; qualquer escrita local invalida a fotografia imediatamente.

No servidor temporário do `subspace`, a contagem caiu de 603 para 301 leituras de oito bytes em 100 consultas. Comparando a instalação antiga com o binário otimizado, nas mesmas portas isoladas:

- uma thread: 40.092 → 40.411 QPS;
- oito threads: 71.380 → 75.279 QPS.

O ganho ainda é parcial porque a montagem da resposta e as varreduras de texto continuam no caminho quente. O serviço permanente do `subspace` não foi reiniciado nesta etapa.

Também foi removida a zeragem de um vetor de ponteiros de BLOB em cada linha de
resultado. `Srv_sqlrow()` agora registra somente as colunas que realmente
precisam de um `Tbuf` temporário e libera essa lista; valores inline continuam
passando pelo mesmo caminho. O binário recompilado mediu 40.820 QPS em uma
thread e 74.146 QPS em oito threads no servidor temporário. A variação entre
repetições ainda é maior que esse ganho, portanto a alteração será mantida
como redução de trabalho por linha, mas não será atribuída sozinha à melhora
da regressão.

Para `Myauth_query()`, consultas cujo primeiro verbo é `SELECT` agora vão
direto ao único tratamento que pode se aplicar a elas (`auth_catalog()` para
as tabelas de privilégio). Isso evita as verificações de comandos
administrativos que nunca correspondem a um `SELECT` comum. Com o mesmo
servidor temporário, a medição subiu para 41.184 QPS em uma thread e 78.884
QPS em oito threads. A primeira rodada revelou que a fotografia global podia
vazar para o handshake da conexão seguinte; a invalidação foi adicionada em
`Myauth_handshake()` e `Myauth_account_find()`. Depois da correção, o teste
completo `authcheck` passou com **243 verificações e 0 falhas**.

Após essa validação, o binário e `libschip.so` foram instalados no serviço de
homologação do `subspace`, com cópias anteriores guardadas em `/var/tmp` para
rollback. O serviço voltou ativo e uma consulta TCP ao `bench.sbtest1` confirmou
as 10.000 linhas. O primeiro ensaio no serviço permanente marcou 41.601 e
41.465 QPS em duas repetições de uma thread; o host apresentou variação elevada
nas execuções seguintes, então a comparação controlada continua sendo a da
instância temporária.
