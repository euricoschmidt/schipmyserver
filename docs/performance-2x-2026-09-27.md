> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# Meta de desempenho por caso — trabalho em andamento

Atualização posterior à auditoria: o conteúdo final perf10 foi publicado
como **0.5.10** e instalado em subspace/observium a pedido do usuário.
Ver [release 0.5.10](release-0.5.10.md). As referências abaixo à produção
0.5.9-2 descrevem o estado durante os benchmarks, antes dessa implantação.

O usuário ampliou a meta para todos os resultados dos benchmarks: buscar pelo
menos 2× os bancos de referência quando viável. Não usar uma média geral para
ocultar casos lentos. Isso ainda não foi atingido.

## Etapa validada: JOIN ordenado, 0.5.9-3~joinorder4

Depois do acesso ordenado da revisão joinorder1, o rastreamento encontrou
aproximadamente quatro openat, oito mmap e oito munmap por self-join, para
quatro índices. Era a abertura/fechamento dos cursores independentes do alias.

`dbsql.c` agora mantém até 16 handles independentes ociosos por thread;
handles emprestados nunca são compartilhados com outro cursor. O excedente
usa o caminho anterior. A identidade é conferida por dispositivo/inode,
geração de schema, callback, tamanho da chave e modo de locking. O fechamento
do banco esvazia o pool. Buffers de registros e Tvars continuam por execução.
Há um custo limitado de retenção de descritores/mapeamentos; não é uma
redução universal de memória.

Foi permitido cache textual exato para ORDER/LIMIT sem WHERE, preservando
templates numéricos. Self-joins de duas tabelas com projeção direta têm um
caso de cache restrito. Os vínculos do plano são restaurados para o catálogo
antes de liberar os aliases. Isso evita ponteiros pendentes e copiar o plano
de vários megabytes. Sem mudança de ABI pública ou formato persistente.

### Medição confirmada

16.384 linhas, coluna ordenada NOT NULL, quatro índices, três lotes de
50.000 consultas. CPU de `/proc/PID/stat`; MariaDB passa a usar a CPU da
thread da conexão (`information_schema.PROCESSLIST.TID`, confirmado
`one-thread-per-connection`) para excluir outras sessões. Schip usa processo
único isolado. Referência MariaDB por socket, Schip MySQL por TCP local;
não são medições com transportes idênticos.

| Caso | CPU Schip | CPU MariaDB | Razão Maria/Schip |
|---|---:|---:|---:|
| Self-join, primeira ordem | 1,58 s | 2,52 s | 1,59× |
| Duas tabelas, primeira ordem | 1,39 s | 2,43 s | 1,75× |
| Self-join, ordem invertida | 1,63 s | 2,31 s | 1,42× |
| Duas tabelas, ordem invertida | 1,37 s | 2,37 s | 1,73× |

Na confirmação, tempo de parede mediano do self-join: Schip 3,492 s,
MariaDB 3,977 s; duas tabelas: 3,126 s versus 4,095 s. Parede inclui cliente
e transporte; não equivale à razão de CPU. **Ainda abaixo da meta de 2×.**
O caso anulável original continua no heap nesta revisão; não lhe atribuir
os ganhos do caso NOT NULL.

### Validação

- Matriz contra MariaDB/PostgreSQL: 38/38, valores e planos.
- Ciclo de vida dos handles: 20/20, incluindo UPDATE, rollback, crescimento,
  DELETE, mais aliases que slots, subconsulta, FD limitado, DROP INDEX,
  CREATE INDEX, ALTER, TRUNCATE, DROP/recriação e reconexão.
- JOIN/top-N: 45/45 valores; permanece uma diferença de representação
  preexistente do literal externo 1.
- Planos/aliases: 167/167, com metadados; escolhas 8/8 e cadeia GLPI 8/8.
- Nativo groupstress: 609/609 normal e 609/609 com ASan/UBSan/LSan.
  O cliente e `dbsql.c` foram instrumentados; as demais bibliotecas privadas
  usadas nessa rodada são release. Nenhum diagnóstico observado.

Compilação local; cada versão testada instalada por .deb em contêiner no
root@subspace. Sem fontes das engines no host. Produção permanece 0.5.9-2.
Revisões intermediárias joinorder2 (pool) e joinorder3 (cache restritivo que
ainda rejeitava self-join) não são versões finais.

## Etapa seguinte: 0.5.9-3~perf10

Além do pool de cursores e do cache de self-join, esta revisão inclui:

- Cache por texto exato para SELECTs elegíveis com constantes, BETWEEN e
  IN. A chave compara todos os bytes e conserva as guardas de dialeto,
  geração de schema e reentrada; o template numérico continua disponível.
- JOIN ordenado com coluna inteira anulável: índices não únicos completos
  usam duas fases, NULL e não NULL, na ordem exigida pelo dialeto ou pela
  cláusula explícita. A fase NULL examina o bloco codificado em zero e
  consulta o bitmap: INT_MIN e zero unsigned podem compartilhar essa
  codificação sem serem NULL. LIMIT/OFFSET atravessam as duas fases.
  UNIQUE, ponto flutuante e índices compostos permanecem no fallback.
- GROUP BY de uma coluna inteira direta identifica os grupos pelo valor
  nativo e pela marca NULL, sem snprintf/hash de texto por linha. Textos,
  expressões, collations e agrupamentos compostos mantêm o caminho geral.

São mudanças privadas de execução; sem alteração de ABI pública ou de
formato dos arquivos. Não se desativaram cancelamento, locks ou checagens
de NULL para obter os ganhos. Uma hipótese de substituir a varredura da
PK por leitura física foi testada em perf8/perf9 e retirada em perf10:
não trouxe ganho mensurável nesta carga. A macro `Tflat_pkey` já retorna
NULL para o tipo de tabela SQL usado, portanto a leitura anterior já era
física. Não atribuir a essa tentativa uma otimização inexistente.

### Validação da revisão perf10

1.324 verificações regulares, todas aprovadas:

- 199 casos diferenciais: JOIN/NULL/limites inteiros, valores mínimos e
  máximos, tipos excluídos, índices UNIQUE, agrupamentos inteiros, unsigned,
  ponto flutuante, expressões e chaves compostas; MySQL e PG comparados
  aos respectivos bancos de referência.
- 38 casos de escolha/resultado do JOIN ordenado; 20 de ciclo de vida dos
  aliases; 45 de top-N; 167 de planos/metadados; 8 escolhas de acesso;
  195 aliases de resultado; 8 casos da cadeia de atores GLPI.
- 644 verificações nativas, incluindo cache de self-join, extremos de
  BIGINT, NULL, exclusão/reutilização de slots e crescimento dos grupos.

A mesma suíte nativa passou em mais 644 verificações com ASan/UBSan/LSan,
sem diagnóstico. Cliente e dbsql.c instrumentados; demais bibliotecas
privadas release. Há uma diferença preexistente de representação do
literal externo 1 na suíte top-N, sem diferença de valor.

Evidências: `performance-2x-2026-09-27/perf10-regressions/`, logs nativo e
ASan e `perf10-sha256.txt`. Todos executados no contêiner do Subspace com
pacotes compilados localmente e instalados por dpkg. Sem fontes de engine
enviados. Nenhum teste de engine executado localmente.

### Medição e gargalos restantes

[Tabela completa de CPU](performance-2x-2026-09-27/cpu-results.md):
**4/13 casos atingem 2× contra MariaDB nesta mediana, um exatamente no
limiar; 11/13 contra PostgreSQL. Não atingimos a meta em todos os casos.**

Comparação das versões no mesmo fixture, porta MySQL (µs de CPU):

| Caso | Antes desta etapa, joinorder4 | perf10 | MariaDB/TCP | Maria/Schip atual |
|---|---:|---:|---:|---:|
| BETWEEN concorrentes | 49,5 | 26,5 | 52,0 | 1,96× |
| Busca por PK | 23,5 | 22,5 | 38,5 | 1,71× |
| GROUP BY | 1.960 | 1.400 | 4.120 | 2,94× |
| JOIN/ORDER BY anulável/LIMIT 1 | 6.300 | 32,5 | 50,0 | 1,54× |

O JOIN ganhou cerca de 194× frente à implementação anterior deste caso;
isso **não** significa 194× contra MariaDB. A diferença contra PostgreSQL
no SUM continua desfavorável: Schip/PG 820 µs, referência 660 µs. GROUP BY
fica em 1.400 contra 1.520 µs, somente 1,09×. As consultas curtas variam
de 1,70× a 2,19× contra MariaDB, com vários casos próximos do limiar.

As rodadas até perf7 usavam socket Unix no MariaDB e TCP no Schip. Para
retirar essa diferença, a rodada perf8-tcp mediu novamente os quatro
caminhos por TCP local. As referências MariaDB/PostgreSQL dessa rodada
servem à medição perf10, com fixture e resultados idênticos. Mediana de três
lotes; CPU por thread/backend/conexão, sem outras baterias nossas em
paralelo. Consultas curtas e JOIN usam 20 mil execuções por lote; SUM 500;
GROUP BY 250. PostgreSQL fracionário usa 1.000. Host compartilhado com os
aplicativos existentes; valores próximos de 2× não são garantia universal.

Um perfil de busca pontual em perf7 encontrou 50,79% das amostras no
kernel, 24,58% na libc, 19,33% no executável SQL/servidor, 3,49% na
libschip e 1,09% na libschiptree. Isso mede o caminho completo de uma
consulta pequena, incluindo rede e syscalls; não é uma medida isolada
da árvore. Perfil: `cpu-pk-profile7-dso.txt`. Não atribuir todos os 50,79%
à rede: o kernel também executa outras syscalls do servidor.

### Bateria clássica final

[Resultados completos](performance-2x-2026-09-27/perf10-classic/results.md):
20 mil linhas, três repetições, dez categorias, clientes C existentes,
Schip nas duas portas, MariaDB e PostgreSQL por TCP. Quatro execuções
completas com código zero; limpeza dos bancos/contas temporários sem erro.

Nas leituras clássicas, Schip/MySQL ficou entre **1,53× e 1,80×** MariaDB;
portanto o ganho da matriz de CPU não pode ser generalizado para todas as
consultas. Pela porta PG, faixas/COUNT/JOIN ficaram entre 2,40× e 3,66×
PostgreSQL, mas busca pontual ficou em 1,88×. INSERT em transação ficou em
1,17× MariaDB e 1,87× PostgreSQL. A meta de 2× em todas as categorias
continua não atendida também nesta bateria.

INSERT autocommit/UPDATE/DELETE atingem razões grandes frente ao MariaDB,
mas este usa `innodb_flush_log_at_trx_commit=1`, enquanto Schip não oferece
garantia equivalente de fsync por commit. PostgreSQL permanece com fsync
desligado. Essas razões incluem durabilidade diferente, não são evidência
de ganho puro de processamento. Configurações globais não foram alteradas.
Metadados finais em `final-environment.txt`; logs brutos e códigos de saída
em `perf10-classic/`. Como na bateria histórica, os clientes verificam
execução/contagens; a conferência diferencial de valores está nas matrizes.

Não se repetiram nesta etapa os testes SQLite, a API nativa, nem o TDS.
O SQL Server Microsoft continua sem credencial de referência disponível;
não usar a porta TDS do Schip como se fosse o banco Microsoft. Os resultados
anteriores dessas interfaces continuam no relatório geral de 27/09.

### Pendência preexistente encontrada no preparo clássico

O esquema automático `-c` dos clientes C declara uma coluna `recid`.
Na sequência MySQL/PG, o CREATE MySQL foi recusado e o preparo pela porta
PG derrubou o daemon isolado. O mesmo cenário foi reproduzido com o pacote
original **0.5.9-2**, em diretório novo; não é uma regressão introduzida
pelas otimizações. A causa interna do encerramento ainda não foi corrigida.
Não apresentar as taxas enormes que o cliente PG imprime após perder a
conexão como desempenho: ele retorna erro e declara inválidos os números.

Reprodução: `test/performance_classic.py --rows 20 --engines
schip-mysql,schip-pg --raw-ship-schema --output ...`, usando as portas de
teste. Logs em `recid-baseline-ready/`. Diretórios dentro do contêiner;
nenhum aplicativo de produção envolvido. A preparação inicial do teste de
baseline sem o diretório raiz falhou antes de executar o cenário e também
não é uma reprodução válida; considerar somente `recid-baseline-ready`.

A bateria válida usa o esquema explícito já utilizado na medição de
0.5.9-2, sem declarar novamente o identificador interno `recid` no Schip.
MariaDB/PostgreSQL conservam os esquemas dos respectivos clientes. Como
na bateria histórica, isso não torna formatos físicos e durabilidade
idênticos. O script registra códigos de saída e limpa separadamente os
bancos de referência mesmo quando uma conexão de teste se perde.

## Histórico dos gargalos investigados

Na entrada desta etapa, faixas/IN/busca pontual estavam abaixo de 2× contra
MariaDB, agregação perdia para PostgreSQL e o JOIN anulável ainda varria e
ordenava todos os candidatos. A matriz foi refeita com as portas MySQL e PG
do pacote isolado e os dois bancos de referência, conferindo os resultados
e medindo CPU por conexão. Não transferir as taxas da API nativa para a
interface SQL: são caminhos de execução e custos de protocolo diferentes.

Próximos trabalhos justificáveis pelos dados, ainda não implementados:

- Agregação em blocos ou acumuladores especializados por plano para reduzir
  o trabalho genérico por linha. Preservar NULL, precisão/overflow, slots
  apagados, atualização do mmap e cancelamento. O perfil de GROUP BY perf5
  apontou custo tanto na identificação dos grupos quanto em sql_agg_accum;
  a primeira parte foi otimizada nesta etapa, a segunda permanece.
- Entrada de protocolo com leitura antecipada controlada. My_pkt_read_step
  lê cabeçalho e corpo separadamente; as consultas pequenas já gastam parte
  substancial da CPU no kernel. É necessário medir a economia por syscall
  e validar fragmentação, TLS, pacotes múltiplos e reconexão, antes de mudar.
- Reduzir as alocações/religação dos aliases preservando cursores próprios.
  O pool eliminou reopen/mmap por consulta, mas não elimina buffers privados
  e a checagem de identidade. Compartilhar o cursor da árvore seria incorreto.

Scripts: `test/join_order_hotpath.py`, `test/join_alias_lifecycle.py`,
`test/sql_cpu_matrix.py`; evidências em `performance-2x-2026-09-27/`.
Nenhum commit ou alteração de produção nesta etapa.

Encerramento: contêiner `schip-joinorder-profile` removido após os testes,
incluindo os bancos internos das reproduções de falha. Bancos/contas de
referência descartáveis limpos; o primeiro preparo interrompido exigiu
limpeza explícita dos dois bancos de referência. Artefatos e logs preservados.
Pacote final em `build/schipmyserver_0.5.9-3~perf10_amd64.deb`. SHA-256 do
executável instalado no teste igual ao local. Executável de produção
conservou o hash anterior; quatro serviços ativos, NRestarts=0, versão0.5.9-2.

## GLPI no laboratório — investigação posterior em 27/09

Os rankings passaram de ~16 s para 57–59 ms com reordenação de JOIN. Foi
corrigida também uma colisão física entre índices de tabelas diferentes,
com mudança dos nomes persistentes dos índices (exige versões coerentes dos
consumidores). Pacote 0.5.10-1~dashboard2 instalado apenas no lab; 597/597
tabelas verificadas após reinício. F5 integral ainda não capturado.
[Resultados, validação e cuidados de migração](glpi-dashboard-2026-09-27.md).
