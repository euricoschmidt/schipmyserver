<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Otimização de conexões — 2026-09-08

**Atualização posterior:** as falhas de `pg_dump` registradas nesta medição
foram [corrigidas e revalidadas](correcao-pgdump-2026-09-08.md). Os resultados
e hashes abaixo identificam a versão medida antes dessa correção.
As otimizações e correções foram depois incluídas no pacote normal
[0.3.86, instalado no subspace e observium](atualizacao-0.3.86.md).
O [ensaio posterior de deleção concorrente](delecao-concorrente-20m-2026-09-08.md)
usa 20 milhões de registros e inclui threads e múltiplos processos clientes.
O [diagnóstico de CPU alta no Observium em 09/09](diagnostico-observium-2026-09-09.md)
identificou varreduras de DELETE com IN grande, reproduzidas também no binário
0.3.85 anterior às alterações de conexões. Esse caso foi depois
[corrigido na 0.3.87 e validado no Observium](correcao-in-grande-2026-09-09.md).

A implementação reduz o custo das sessões ociosas e elimina a espera bloqueante
de rede durante a autenticação. Mantém processos prefork, o modelo de transações,
as políticas de autenticação e a execução SQL síncrona de cada worker.

## Implementação

- **Autenticação por passos:** MySQL, PostgreSQL, troca de mecanismo de senha,
  SCRAM e negociação TLS devolvem o controle ao epoll quando falta entrada ou
  espaço de saída. Um cliente que abandona o handshake não prende as outras
  sessões do worker.
- **Admissão limitada:** até 256 handshakes pendentes por worker, com prazo
  monotônico absoluto de 10 segundos, sem renovação a cada fragmento. Uma lista
  ordenada verifica os vencimentos sem percorrer as sessões autenticadas.
- **Distribuição:** com vários workers, o listener usa `EPOLLEXCLUSIVE` e é
  removido/reinserido depois de cada aceite. Esse revezamento evita concentrar
  pools persistentes no primeiro worker. Custa duas operações de epoll por
  aceite, sem timer nem mutex compartilhado. Com um único worker, aceita lotes
  de até 32, sem esse custo de rotação.
- **Memória sob demanda:** buffers iniciais de entrada/saída de 256 bytes e de
  rede de 512 bytes; o crescimento normal continua disponível conforme o uso.
  A tabela compartilhada de sessões passa de 256 para 16384 posições, com
  páginas alocadas quando usadas e procura iniciada pelo identificador da sessão.
- **Clientes lentos:** durante o despacho SQL, bytes que não podem mais sair
  pelo socket vão para um arquivo temporário sem nome. Depois da consulta, o
  epoll drena a resposta usando o buffer de rede existente. O caminho rápido
  não abre arquivo. Fechar a conexão descarta o excedente e libera o descritor.
- **Menos varreduras:** o caminho sem transações esperando não percorre toda a
  lista de sessões. Esperas já liberadas também são tratadas depois dos eventos,
  sem depender de o epoll atingir um timeout.
- **Fila de escuta:** padrão 4096, configurável por `SCHIPMY_BACKLOG` entre
  1 e 65535, sujeito ao limite do kernel. Falta de descritores/memória suspende
  novas aceitações por 100 ms para evitar repetição ocupada.

O executável passou de 884744 para 889144 bytes: acréscimo de 4400 bytes
(aproximadamente 0,5%). Não há nova biblioteca de runtime.

## Medição

Comparação com a [medição anterior do pacote 0.3.85](benchmark-filas-2026-09-08.md).
Servidor subspace, i7-9700 de oito núcleos, mesma máquina, mesmos clientes e
mesmas bibliotecas privadas do pacote instalado. Os executáveis de comparação
foram instalados por `.deb` em caminhos separados sob `/opt`; cada cenário usa
portas e diretório de banco próprios em `/tmp`. O serviço de produção não foi
substituído nem reiniciado.

CPU é a soma de usuário+sistema de supervisor e workers em `/proc/PID/stat`.
Memória é o incremento de PSS, somado por processo, após autenticar as sessões.
Isso não inclui memória de sockets no kernel. Resultados de escrita e rajadas
usam três repetições; o ensaio de consultas intensivas em CPU é um diagnóstico
de distribuição, não uma estimativa estatística universal de desempenho.

### Memória e admissão

| Cenário | Antes | Depois |
|---|---:|---:|
| PSS adicional, 8000 MySQL, 1 worker | 231,30 MiB | 24,91 MiB (**−89,2%**) |
| PSS adicional, 8000 MySQL, 8 workers | 234,78 MiB | 28,23 MiB (**−88,0%**) |
| PSS adicional, 4000 PostgreSQL, 8 workers | 144,27 MiB | 68,87 MiB (**−52,3%**) |
| CPU para autenticar 8000 MySQL, 8 workers | 1,06 s | 0,33 s (**−68,9%**) |
| Rajada de 1024 MySQL, 8 workers, mediana do p99 | 1061,68 ms | 108,98 ms |
| Rajada de 1024 PostgreSQL, 8 workers, mediana do p99 | 1061,81 ms | 106,72 ms |
| Maior ping da sessão existente nessas rajadas MySQL | 74,20 ms | 0,22 ms |
| Maior ping da sessão existente nessas rajadas PostgreSQL | 83,13 ms | 0,19 ms |
| Conexões TCP em até 2 s no ensaio de fila, 1 worker | 513/700 | 700/700 |
| Sessões visíveis, com 300 autenticadas | 256 | 300 |

As 36 rajadas finais autenticaram **19968/19968 conexões**, sem erro.
O ensaio adicional sustentou **16000 sessões MySQL autenticadas e visíveis**
tanto com um worker quanto com oito. Incremento de PSS: 49,33 MiB e 52,60 MiB,
respectivamente; com oito workers, exatamente 2000 sessões em cada um.
Esse é o volume validado, não uma afirmação de capacidade máxima universal.

No ensaio de cliente que deixa de ler uma resposta, o ping da outra sessão
deixou de ficar retido até desconectar o leitor. A regressão mais rigorosa
recebeu e conferiu integralmente 64 MiB em cada combinação MySQL/PostgreSQL
e claro/TLS; o ping concorrente ficou entre 33 e 40 ms enquanto a consulta
ainda produzia a resposta. Isso não significa que consultas SQL caras se
tornaram assíncronas.

### Distribuição e escrita

Com 32 sessões executando a mesma consulta intensiva em CPU, cinco vezes cada,
a distribuição anterior foi `[5,6,0,0,1,0,9,11]`; a final foi
`[4,4,4,4,4,4,4,4]`. O tempo caiu de **12,73 s para 5,95 s**, com CPU total
de 36,81 s para 37,46 s. Com um worker, o mesmo ensaio ficou praticamente
igual: 36,51 s antes e 36,55 s depois. O ganho vem de usar os núcleos, não de
reduzir o trabalho da consulta. Não há migração de uma sessão já aceita.

Usar apenas `EPOLLEXCLUSIVE`, sem revezar a posição, havia concentrado as
oito sessões de um pool em um único worker. Esse comportamento não integra
a solução final. O teste de distribuição cobre MySQL TCP, Unix e PostgreSQL.

Escritas por segundo, mediana de três execuções de 4000 INSERTs e 4000 UPDATEs
por cliente, sem a fase separada de leitura transacional:

| Workers | Clientes | Antes | Depois |
|---:|---:|---:|---:|
| 1 | 2 | 46885 | 46860 |
| 1 | 8 | 49810 | 49787 |
| 1 | 32 | 51602 | 51625 |
| 4 | 2 | 12646 | 31871 |
| 4 | 8 | 22760 | 38397 |
| 4 | 32 | 37716 | 49035 |
| 8 | 2 | 12257 | 30643 |
| 8 | 8 | 14228 | 26339 |
| 8 | 32 | 34741 | 47405 |

Incluindo as seis execuções com afinidade em um núcleo, foram **3408000
escritas**, sem perda de incremento, linha ausente ou escrita recusada.
O resultado com um worker foi preservado. Com vários workers houve melhora
nas medianas, mas também variabilidade: oito workers/dois clientes variaram
de 10913 a 33203 escritas/s. Não se deve prometer esse ganho para toda carga.
O [resumo bruto](benchmarks/2026-09-08-queue-optimized/summary.txt) inclui
intervalos e CPU por 1000 escritas.

## Compatibilidade e limites

`make queuecheck` verifica prazo sob tráfego contínuo, cliente silencioso,
handshake TLS fragmentado, admissão saturada, distribuição nos três listeners
e respostas completas de 64 MiB em MySQL/PostgreSQL, com e sem TLS. Confere cada
byte, término da resposta, reutilização da sessão e liberação do arquivo,
mantendo uma segunda sessão no mesmo worker.

Também foram executadas as suítes de SQL, protocolo PostgreSQL, autenticação,
TLS, SCRAM, políticas de conta, prepared statements, schema/status entre
workers, enquadramento parcial, espera de transações e drenagem de shutdown.
SQL: 784 verificações; PostgreSQL: 264; autenticação: 243; prepared statements:
72; políticas PG: 7; schema/status compartilhados: 25/13; espera local/remota
de transação: 5/3; transações pelo protocolo: 49; pacotes parciais: 16;
TLS/PG TLS/concorrência TLS: 7/5/4; shutdown: 7. Essas verificações passaram,
assim como SCRAM e a regressão nova executada no pacote instalado isoladamente.

**Ressalva reproduzida:** `pgdumpselectcheck` falha porque `pg_dump` termina
com sinal 11, tanto no executável anterior quanto no final, localmente e no
subspace com as mesmas bibliotecas. Os [logs do anterior](benchmarks/2026-09-08-queue-optimized/pgdumpselect-baseline.log)
e [do final](benchmarks/2026-09-08-queue-optimized/pgdumpselect-final.log) estão
preservados. Portanto, a validação não é descrita como “todas as suítes verdes”.

- A execução SQL continua síncrona. Consulta cara e I/O de arquivo lento ainda
  ocupam o worker; não há intercalamento de consultas dentro do mesmo processo.
- O prazo do handshake é verificado no retorno ao laço de eventos, sem
  interromper uma consulta que já está executando.
- Arquivos temporários trocam espera de rede por armazenamento. Não há teto
  próprio de tamanho: muitos clientes lentos podem consumir disco e cache do
  sistema. Falha de gravação encerra a conexão; não entrega uma resposta como
  se estivesse completa. Isso preserva RAM do processo, mas não elimina o custo
  dos dados pendentes para a máquina.
- O teto de 16384 é de observabilidade, não de aceitação. Acima dele, algumas
  sessões deixam de aparecer em PROCESSLIST e não podem ser localizadas por
  KILL. O limite de descritores de 65536 por processo ainda inclui listeners,
  bancos, arquivos temporários e demais descritores.
- Mais workers não garantem mais escrita por segundo: as disputas no mesmo
  banco e linha continuam existindo. O padrão de workers não foi alterado.
- A falha de segmentação do cliente `pg_dump` em `pgdumpselectcheck` também
  foi reproduzida com o executável anterior. Não foi atribuída nem corrigida
  por esta mudança. A anomalia de leituras transacionais já registrada no
  benchmark anterior também não é declarada resolvida.

## Reprodução

`make queuecheck` usa o binário compilado e cria instâncias locais isoladas.
Para o benchmark real, instalar um pacote isolado e executar os scripts com
`QUEUE_SERVER` apontando para o seu executável. `test/queue_bench.py` aceita
os modos `connections`, `capacity`, `write-long` e `slow-reader`;
`test/queue_pg_bench.py` mede o startup PostgreSQL;
`test/queue_parallel_bench.py` mede consultas intensivas em CPU e publica a
distribuição das sessões. Executar as baterias sequencialmente, não em paralelo
na mesma máquina. Os clientes C `concurrency` e `idlefan` devem estar junto dos
scripts. `QUEUE_RESULTS` permite escolher o JSONL de saída.
O [gerador do pacote isolado](benchmarks/2026-09-08-queue-optimized/package-isolated.py)
recebe executável, diretório das bibliotecas e caminho do `.deb` como argumentos;
não instala serviço nem substitui arquivos da produção.

Resultados: [JSONL final](benchmarks/2026-09-08-queue-optimized/results.jsonl),
[regressão no pacote](benchmarks/2026-09-08-queue-optimized/regression.log),
[diagnóstico anterior de paralelismo](benchmarks/2026-09-08-queue-optimized/baseline-parallel.jsonl)
e [hashes do servidor e bibliotecas](benchmarks/2026-09-08-queue-optimized/server-hashes.txt).
Os [veredictos das suítes e hashes dos scripts](benchmarks/2026-09-08-queue-optimized/validation.json)
completam o registro.
Executável final: `ed30465a3684e618131e04cee138ea49aacdba138dbcca50e44cb264c0acb867`.
Pacote de validação: `build/schipmyserver-queue-bench_0.3.85+queue3_amd64.deb`,
instalado em `/opt/schipmyserver-queue-bench`. Não substitui o serviço.
Ao final desses testes isolados, `dpkg -V` dos pacotes não encontrou alterações e o serviço de
produção continuava ativo com PID 166816, o mesmo registrado antes dos testes.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

