> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# Benchmarks após as mudanças das engines — 27/09/2026

## Ambiente e versão

Medições executadas em `root@subspace`, Intel Core i7-9700, oito núcleos,
aproximadamente 64 GiB de RAM, Debian, kernel 6.12.107+deb13-amd64.
Aplicativos existentes continuam ativos; não é um host dedicado ao benchmark.

SchipMyServer **0.5.9-2**, já instalado por `.deb`. SHA-256 do executável e
de libschip, libschipbase e libschiptree instalados conferidos contra os
artefatos locais: iguais. A simulação do build não indicou recompilação de
objetos das engines; os alvos `release` das bibliotecas também incluem
publicação, portanto seu retorno de `make -q` sozinho não indica fonte novo.
Nenhum fonte das engines foi enviado nem compilado no servidor.

Clientes SQL embarcado/API nativa recompilados localmente e instalados pelo
pacote auxiliar `schipmyserver-benchmarks_0.5.9-2+bench20260927_amd64.deb`.
Usam `LD_LIBRARY_PATH=/usr/lib/schip` para consumir as bibliotecas
do pacote instalado, sem usar as bibliotecas de desenvolvimento do host.

## Mudanças consideradas

- Escolha de índices por amostragem e seletividade, incluindo concorrência
  entre BETWEENs, limites redundantes e sondas fracionárias conservadoras.
- Índices textuais/prefixos, collation Unicode e caminho de leitura textual.
- Acumuladores de agregação dimensionados pelo plano, precisão ampliada
  de agregados e correções de aliases, NULL e IN.
- JOIN com ORDER BY/LIMIT elegível conserva apenas LIMIT+OFFSET candidatos
  para a ordenação; ainda pode percorrer todos os candidatos do JOIN.
- Busca de limites na árvore com chaves duplicadas e supressão do aviso
  esperado de slots apagados no logger padrão.

As matrizes de correção anteriores não foram repetidas integralmente:
esta rodada mede desempenho dos pacotes atuais. Referências de implementação:
[faixas concorrentes](otimizacao-between-concorrente-2026-09-27.md),
[agregados](correcao-agregados-largos-2026-09-27.md),
[JOIN top-N](correcao-redcap-join-topn-2026-09-27.md) e
[slots apagados](correcao-log-registros-apagados-2026-09-27.md).

## Método e limites

Clientes existentes `bench`, `benchpg`, `benchsq`, `benchmssql.py`,
`benchemb` e `benchnative`. Cargas de 20 mil e 100 mil linhas, três
repetições, mediana. Bancos novos `rebench_20260927`, sem substituir
bancos de aplicativos. O benchmark histórico de 22/09 foi preservado
em previous-20260922 (referência interna).

O cliente C e o TDS retornam contagens de trabalho/linhas; o resumo só deve
usar execuções completas sem erro. Isso não é uma comparação integral de
todos os valores das linhas retornadas. A medição específica de CPU usa
fixtures iguais e compara os resultados de cada execução entre engines.
O SELECT pontual da bateria clássica consulta o índice de `itemid` com
LIMIT 1; não é uma prova de lookup por chave primária única. O caso `pk`
da medição de CPU e o sysbench usam a chave primária `id`.

Os intervalos de leituras do benchmark histórico são curtos, alguns de
milissegundos. Variações pequenas não provam regressão. Dados novos,
fragmentação, carga concorrente e configuração podem diferir entre datas;
a comparação histórica não substitui um A/B isolado de versões.

CPU total de cada bateria: `cpu.stat` do cgroup do serviço, incluindo
preparo e outros clientes ativos. Não é CPU exclusiva por consulta.
Casos específicos: `/proc/PID/stat`, resolução de 0,01 s; backend dedicado
para PostgreSQL/SchipDB via PG, processo do serviço inteiro para MariaDB.
Não equiparar RSS/cgroup antes e depois a pico de memória da consulta.

No preflight do sysbench, as tabelas históricas tinham intervalos distintos:
SchipDB `id=50001..60000`, MariaDB `id=1..10000`, ambas com 10 mil linhas.
Usar `--table-size=10000` nas duas procuraria chaves ausentes no SchipDB.
Não foram reutilizadas. A nova fixture tem IDs explícitos de 1 a 10 mil,
mesmos textos de 119/59 caracteres e esquema equivalente nos dois bancos.
São três rodadas de dez segundos por ponto, uma/oito threads, TCP/socket,
seed fixo e `--db-ps-mode=disable`; só leituras. Isso não prova que o estado
das tabelas em setembro/22 era igual ao observado neste preflight.

## Durabilidade

| Banco | Configuração observada |
|---|---|
| SchipDB | Sem garantia equivalente a fsync por commit |
| MariaDB 11.8.6 | innodb_flush_log_at_trx_commit=1; sync_binlog=0 |
| PostgreSQL 17.11 | synchronous_commit=on; **fsync=off** |
| SQLite | WAL/synchronous=OFF e DELETE/synchronous=FULL, em arquivos separados |

Configurações globais dos serviços preservadas. Ganhos de escrita contra
MariaDB durável ou SQLite FULL incluem a diferença de durabilidade;
não devem ser apresentados como vantagem pura da engine. SQLite e a API
nativa são embarcados e não pagam o mesmo custo dos protocolos de rede.

## Evidências

[Tabelas completas](benchmarks/2026-09-27/results.md),
resumo estruturado (referência interna),
logs e métricas (referência interna),
hashes locais (referência interna).

A conta histórica `teste` foi recusada pelo protocolo PG do SchipDB na
primeira tentativa; os logs de falha foram preservados. Essas tentativas
não constituem medidas de desempenho. A repetição usa conta temporária
restrita ao banco desta rodada.

O primeiro ensaio TDS usou o esquema comum MySQL/PG. A série
`schip-tds-canonical` usa o esquema próprio criado por `benchmssql.py -c`,
em outro banco novo, para alinhar a comparação com o histórico TDS.
Os logs de ambas as séries são preservados; as tabelas finais usam a série
canônica. Não confundir TDS do SchipDB com o SQL Server da Microsoft.

## Reprodução

Os roteiros datados em `scripts/rebench-*.py` executam os clientes existentes,
registram códigos de saída e salvam logs/métricas sem credenciais. A etapa
`extra` aguarda o PID da primeira bateria e cria a conta temporária do PG.
Depois dela, `rebench-concurrency-20260927.py` mede o TDS canônico e sysbench.
Os nomes de bancos são exclusivos da rodada; os roteiros abortam se já
existirem, em vez de sobrescrever bases anteriores. Os clientes nativos são
empacotados com `scripts/package-bench-20260927.sh` após compilar localmente.
`scripts/summarize-rebench-20260927.py` produz as tabelas a partir dos logs.

## Resultados

### Bateria clássica: ganhos e limites

100 mil linhas, comparação com os logs de 22/09, MySQL/TCP:

| Operação | 22/09 (op/s) | Atual (op/s) | Variação |
|---|---:|---:|---:|
| INSERT autocommit | 26.824 | 35.980 | +34,1% |
| INSERT em transação | 27.340 | 36.464 | +33,4% |
| SELECT faixa | 6.116 | 8.598 | +40,6% |
| JOIN filtro 1ª | 9.039 | 11.517 | +27,4% |
| JOIN filtro 2ª | 9.865 | 12.225 | +23,9% |
| ROLLBACK | 27.162 | 37.058 | +36,4% |
| SELECT pontual | 37.092 | 36.175 | −2,5% |

Por socket, o SELECT pontual ficou em 51.041 contra 55.104 op/s (−7,4%).
As durações curtas dessas leituras e o ambiente compartilhado impedem
atribuir isoladamente essas diferenças a regressão de código.

Na mesma rodada, MariaDB/MySQL TCP entregou 19.331 SELECTs pontuais/s,
5.517 faixas/s e 7.981/7.933 JOINs/s. PostgreSQL real entregou 16.546
pontuais/s; no protocolo PG, SchipDB entregou 24.020/s. As tabelas completas
separam protocolos e incluem as duas durabilidades do SQLite.

O SQL embarcado do SchipDB entregou 530.689 SELECTs pontuais/s,
184.949 INSERTs autocommit/s e 193.766 INSERTs transacionais/s.
A API nativa entregou 7.354.853 pontuais/s. Esses números demonstram
a distância entre os caminhos da API, SQL e protocolos; não se deve usar
a razão como custo exato do parser, pois as cargas nativas também diferem.

TDS canônico: INSERT autocommit ficou em 21.887 contra 24.666 op/s
(−11,3%); rollback em 23.213 contra 26.206 (−11,4%). Faixas melhoraram
para 4.298 contra 3.264 (+31,7%). A repetição com o esquema canônico
mantém o sinal observado na primeira rodada de TDS. Merece perfil
específico, sem presumir que a causa seja a árvore ou a engine de escrita.

### CPU: onde ainda existe oportunidade

36 combinações de caso/banco, resultados iguais conferidos a cada execução.
Medianas normalizadas por consulta (16.384 linhas):

| Caso | SchipDB via PG | PostgreSQL | MariaDB |
|---|---:|---:|---:|
| PK | 29 µs | 54 µs | 38 µs |
| BETWEEN largo antes do estreito | 42 µs | 85 µs | 51 µs |
| SUM(v) | 770 µs | 660 µs | 1.950 µs |
| GROUP BY de dois grupos | 1.900 µs | 1.500 µs | 4.100 µs |

A engine não vence todos os casos: o PostgreSQL usa menos CPU em SUM
e GROUP BY nesse recorte. O principal achado é o JOIN com ordem/LIMIT:

```sql
SELECT a.id,b.v
FROM cpu_t a JOIN cpu_t b ON b.id=a.id
ORDER BY b.v DESC LIMIT 1;
```

O SchipDB explica `ALL`, 16.384 linhas, `Using filesort; nested-loop join`.
O PostgreSQL usa `Index Scan Backward` em `cpu_kv` e lookup na PK; MariaDB
também começa por `b` no índice ordenado e faz `eq_ref` na outra tabela.
Ambos podem parar cedo. O heap top-N do SchipDB limita memória de ordenação,
mas não escolhe esse acesso antecipado. Esse é um alvo concreto de melhoria
do planejamento/execução, preservando a correção de aliases, NULL, ordem e
empates; não há evidência aqui para recomendar mexer no mutex da árvore.

Confirmação isolada, três lotes de **1.000** execuções por banco, resultados
idênticos e conclusão zero:

| Banco | CPU por lote (mediana) | CPU por consulta |
|---|---:|---:|
| SchipDB via PG | 6,27 s | 6.270 µs |
| PostgreSQL | 0,12 s | 120 µs |
| MariaDB | 0,05 s | 50 µs |

São valores aproximados, especialmente o MariaDB, cujo lote representa
cinco ticks do contador. O tamanho da diferença e os planos concordam;
não depende de uma comparação de escritas com durabilidades distintas.
Evidência: cpu-join-confirm.json (referência interna).

### Leitura concorrente com chaves existentes

Mediana de três rodadas, 10 segundos cada, sem prepared statements:

| Transporte | Threads | SchipDB QPS | MariaDB QPS |
|---|---:|---:|---:|
| TCP | 1 | 38.447 | 24.596 |
| TCP | 8 | 238.484 | 162.034 |
| Socket | 1 | 53.715 | 27.657 |
| Socket | 8 | 317.627 | 197.712 |

O SchipDB mantém vantagem nesse recorte: cerca de 1,56× em TCP/1 thread
e 1,47× em TCP/8. Não há base para declarar uma regressão de lookup apenas
pela pequena queda na bateria clássica curta. Tampouco é uma prova A/B
contra a versão anterior; os intervalos das três rodadas estão nas tabelas
completas. A validade das chaves foi conferida antes dos ensaios.

### Execuções incompletas

SQLite DELETE/FULL, 100 mil linhas: limite de 1.800 s atingido, retorno 124,
sem bateria completa. Resultado excluído das tabelas; não é zero op/s nem
erro SQL demonstrado. FULL com 20 mil linhas concluiu em 236,66 s, e WAL/OFF
com 100 mil concluiu em 9,08 s. Não foram relaxadas garantias para esconder
o timeout. A causa precisa da piora de duração não foi isolada nesta rodada.

SQL Server oficial está ativo, pacote `16.0.4295.3-1`, porta 1433.
Não foi medido: falta uma credencial válida/configuração de acesso para
o benchmark, cujo caminho foi solicitado ao usuário. Resultados do endpoint
TDS 1416 são do SchipDB e não preenchem essa lacuna.

## Encerramento

51 execuções registradas no harness: 48 concluídas com código zero;
duas tentativas iniciais de autenticação PG, posteriormente repetidas com
sucesso, e o timeout SQLite acima. A confirmação isolada do JOIN também
concluiu com zero. Não são 51 suítes independentes de conformidade SQL.

Bancos temporários, conta temporária e concessão adicional ao usuário
MariaDB removidos, bem como arquivos SQLite e dados dos testes nativos.
O pacote auxiliar foi removido para não prender a próxima atualização
à dependência exata 0.5.9-2. Pacote local e logs permanecem disponíveis.
SchipMyServer, MariaDB, PostgreSQL e SQL Server continuam ativos,
NRestarts=0; configurações de durabilidade conferidas ao final e preservadas.
Comprovação da limpeza (referência interna).
