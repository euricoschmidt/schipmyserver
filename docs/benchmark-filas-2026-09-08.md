> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Conexões, filas e concorrência — medição de 2026-09-08

Medições novas no **subspace, pacote instalado 0.3.85**. Os números desta
página substituem as tabelas históricas para estes cenários, não para outras
cargas. Nenhuma otimização do daemon foi aplicada durante a medição.

## Ambiente e método

- Executável do `.deb`: `/usr/sbin/schipmyserverd`, SHA-256
  `d99a7daf8369d1dd09e6c6e613403b1e62745851aa6e53fdac0117e7403cb163`.
- Bibliotecas privadas instaladas em `/usr/lib/schip`; `dpkg -V
  schipmyserver` sem divergências. O executável local coincide com o instalado,
  mas a `libschip.so` do pacote local de mesma versão difere da instalada.
  Estes resultados caracterizam **o conjunto instalado**, cujos
  hashes foram preservados (referência interna).
- Linux `6.12.100+deb13-amd64`, Intel Core i7-9700, oito núcleos/CPUs online,
  aproximadamente 64 GB de RAM.
  Host com serviços de produção ativos; não é uma máquina exclusivamente dedicada
  ao benchmark. Carga média observada no início: aproximadamente 0,9.
- Instâncias auxiliares, bancos em `/tmp/schip-queue-20260908`, portas separadas
  por ensaio. Serviço de produção não reiniciado: PID 166816 no início e no fim.
- TCP loopback, sem TLS, autenticação de bootstrap com senha. Sem ativar
  `SCHIPMY_SYNC_ON_COMMIT`; não é benchmark de commits duráveis.
- CPU do servidor: soma de `utime+stime` de pai e workers, em `/proc/PID/stat`.
  Instrumentação do cliente C delimita especificamente a fase de escrita.
  A medida de CPU da execução completa também está preservada, separadamente.
  `CLK_TCK=100`: resolução de 10 ms por processo, relevante para rajadas curtas.
- Memória: RSS e PSS por `/proc/PID/smaps_rollup`, somados nos processos do
  servidor. PSS evita contar páginas compartilhadas integralmente várias vezes.
  Não inclui buffers de socket do kernel, nem memória dos clientes.
- Escrita e rajadas: três repetições por configuração. Tabelas de vazão mostram
  medianas; tabelas de latência mostram medianas dos p99 de cada repetição.
  Os extremos e cada amostra permanecem nos dados brutos.

Foram concluídos **119 cenários distintos**, incluindo 66 execuções do teste C.
Os dados brutos (referência interna) contêm 135 registros:
incluem pilotos substituídos por repetições corrigidas. O
resumo (referência interna) considera a última conclusão de
cada identificador, conforme `test/queue_summary.py`.

## Sessões abertas

Todas as sessões abaixo autenticaram. Em cada ensaio, 100 sessões distribuídas
pelo conjunto foram verificadas depois da abertura: COM_PING no MySQL e
`SELECT 1` no PostgreSQL. Isso não demonstra execução simultânea de consultas
em todas as sessões.

| Protocolo | Workers | Sessões autenticadas | Aumento de PSS | PSS incremental por sessão |
|---|---:|---:|---:|---:|
| MySQL | 1 | 4.000/4.000 | 115,9 MiB | 29,7 KiB |
| MySQL | 8 | 4.000/4.000 | 119,3 MiB | 30,6 KiB |
| MySQL | 1 | 8.000/8.000 | 231,3 MiB | 29,6 KiB |
| MySQL | 8 | 8.000/8.000 | 234,8 MiB | 30,1 KiB |
| PostgreSQL | 1 | 4.000/4.000 | 143,9 MiB | 36,8 KiB |
| PostgreSQL | 8 | 4.000/4.000 | 144,3 MiB | 36,9 KiB |

Também passaram os ensaios MySQL de 500 sessões com 1 e 8 workers.
**8.000 é capacidade demonstrada, não o máximo determinado por exaustão.**
O estado-base de uma struct não representa o consumo integral da conexão.
O incremento inclui páginas carregadas pela autenticação e buffers retidos.
As sessões PostgreSQL selecionam o banco temporário `teste`; as MySQL não
selecionam banco. A diferença não deve ser atribuída exclusivamente ao protocolo.

## Backlog e rajadas

Com todos os workers ocupados por handshakes incompletos, foram feitas 700
tentativas TCP concorrentes. Tanto com 1 como com 8 workers:

- 513 conexões TCP completaram em até dois segundos;
- 187 atingiram o prazo do cliente;
- `ss -ltn` mostrou `Recv-Q=513`, `Send-Q=512`.

O ensaio confirma a fila compartilhada daquele listener. Não há multiplicação
de seu backlog pelo número de workers. O `somaxconn` do host era 4096.
Conexão TCP estabelecida aqui não significa autenticação SQL concluída.

Com autenticação normal, todas as **19.968 tentativas** das 36 rajadas
concluíram, dentro do prazo de 15 segundos:

| Protocolo | Workers | 128 clientes: p99 | 512 clientes: p99 | 1.024 clientes: p99 |
|---|---:|---:|---:|---:|
| MySQL | 1 | 11,5 ms | 47,9 ms | 1.064,9 ms |
| MySQL | 8 | 9,3 ms | 37,5 ms | 1.061,7 ms |
| PostgreSQL | 1 | 14,5 ms | 56,0 ms | 1.083,9 ms |
| PostgreSQL | 8 | 10,7 ms | 42,6 ms | 1.061,8 ms |

A latência vai da tentativa de conexão à autenticação completa e inclui o
agendamento do cliente Python/asyncio. Estes números não são uma determinação
da vazão máxima do servidor. A mudança de patamar em 1.024 clientes é
compatível com saturação da entrada/retransmissões; não houve captura de
pacotes para atribuir individualmente cada atraso.

Um processo separado manteve uma sessão MySQL autenticada e enviou pings
durante as rajadas, evitando confundir bloqueio do event loop do gerador com
latência da sonda. Maior ping observado nas rajadas de 1.024 clientes:

| Rajada | 1 worker | 8 workers |
|---|---:|---:|
| MySQL | 88,9 ms | 74,2 ms |
| PostgreSQL | 103,7 ms | 83,1 ms |

## Clientes lentos e observabilidade

- **Handshake incompleto:** manter um por worker durante 700 ms atrasou uma
  sessão autenticada por aproximadamente 702 ms, nos dois protocolos, com
  1 e 8 workers. Fechar os clientes incompletos liberou o atendimento.
- **Timeout real:** com um worker e um cliente MySQL que não respondeu ao
  handshake, o ping de uma sessão já autenticada levou **10.130 ms**.
  Esse ensaio verifica um cliente silencioso, não o prazo total sob envio lento
  de fragmentos.
- **Leitor lento:** em um worker, um cliente pediu 1.024 linhas de 64 KiB e
  parou de consumir a resposta, com buffer de recepção reduzido. Outra sessão
  permaneceu sem resposta durante a janela de 700 ms. O ping terminou em
  **907 ms**, após abortar o socket do leitor. A CPU do servidor não avançou
  na janela de espera, dentro da resolução da medição. Confirma bloqueio de
  atendimento por saída; não foi necessário esperar indefinidamente.
- **PROCESSLIST:** 300 sessões MySQL autenticadas, somente **256 visíveis**.
  Portanto, essa capacidade de observação é menor que a capacidade de conexão.

## Escrita concorrente no mesmo banco

Cliente C `test/concurrency.c`: cada cliente insere chaves disjuntas e atualiza
uma linha compartilhada. Há campos VARCHAR, exercitando o caminho de escrita
atômica. A confirmação mais longa executou 4.000 pares INSERT/UPDATE por
cliente, três vezes por configuração, em bancos novos.

| Workers | 2 clientes | 8 clientes | 32 clientes |
|---|---:|---:|---:|
| 1 | **46.885/s** | **49.810/s** | **51.602/s** |
| 4 | 12.646/s | 22.760/s | 37.716/s |
| 8 | 12.257/s | 14.228/s | 34.741/s |

**3.408.000 escritas** nessa série longa; nenhuma recusa, perda de INSERT ou
incremento perdido. As 33 execuções passaram nas quatro verificações do teste.
As 33 execuções preliminares de 400 pares também passaram, mas seus números de
vazão são mais sensíveis à duração curta e à sondagem de término a cada 20 ms.

Com oito clientes, o custo mediano de CPU por mil escritas foi:

| Workers | CPU por mil escritas | Faixa de vazão nas três repetições |
|---|---:|---:|
| 1 | 19,5 ms | 49.043–50.616/s |
| 4 | 21,3 ms | 19.553–27.714/s |
| 8 | 23,6 ms | 13.447–14.419/s |

Há uma perda de vazão muito maior que o aumento de CPU por operação. Isso
restringe as hipóteses, mas não identifica sozinho o mecanismo da espera.

Fixando **somente o servidor e seus workers no núcleo 0**, com oito clientes:

| Workers | Afinidade livre | Mesmo núcleo |
|---|---:|---:|
| 4 | 22.760/s | **43.677/s** |
| 8 | 14.228/s | **41.405/s** |

O cliente permaneceu com afinidade livre. O ganho demonstra sensibilidade à
colocação/agendamento, sem provar que tráfego de coerência seja a única causa.
Um worker livre ainda foi mais rápido nesta carga.

## Integridade de leituras durante transações

A fase adicional do teste original alterna transferências entre duas contas,
mantendo a soma esperada em 1000, com pausa de 2 ms dentro da transação.
As 33 execuções acumularam **85.200 leituras**, das quais **41 observaram soma
incorreta** — por exemplo, 999. Nenhuma dessas ocorrências foi com um worker.

Isso é uma anomalia de leitura parcial observada nesta versão, separada das
verificações de perda/recusa de escrita. O teste antigo reporta essa métrica
sem fazê-la reprovar o processo; por isso código de saída zero não deve ser
interpretado como ausência de problemas de isolamento. A série longa mede
somente escrita; não repete essa fase.

## Consequências para a otimização

1. **Rajadas e clientes lentos:** há evidência para limitar o trabalho de
   aceitação por rodada, tornar handshake assíncrono com prazo total e permitir
   suspender a saída de resultados. Aumentar backlog isoladamente não corrige
   o bloqueio de sessões já autenticadas.
2. **Escrita concentrada num banco:** experimentar menos workers ou afinidade
   com a carga real. Não extrapolar o resultado para leitura pesada, vários
   bancos ou commits duráveis. A distribuição do trabalho merece investigação
   antes de aumentar o pool.
3. **Observabilidade:** ampliar PROCESSLIST e distinguir sessões aceitas,
   autenticando, prontas e esperando transação. O teto atual de 256 oculta parte
   das sessões em uma carga que o servidor já suporta.
4. **Integridade:** reproduzir e corrigir a leitura parcial independentemente
   de qualquer ganho de desempenho.

## Reprodução e limites do ensaio

Compilar `make build/concurrency build/idlefan` e copiar os clientes, juntamente
com `test/queue_bench.py` e `test/queue_pg_bench.py`, para um diretório novo no
host que tem o `.deb` instalado. Executar sequencialmente, nunca junto com
outra bateria usando as mesmas portas:

```sh
python3 queue_bench.py write
python3 queue_bench.py write-long
python3 queue_bench.py connections
python3 queue_pg_bench.py
python3 queue_bench.py slow-reader
```

O roteiro usa `/usr/sbin/schipmyserverd`, cria bancos em subdiretórios próprios,
limpa variáveis SCHIP/LD herdadas do servidor e encerra apenas suas instâncias.
Os dados temporários são preservados para inspeção. Exige Python 3.11+, acesso
a `/proc/PID/smaps_rollup`, `taskset`, `ss` e descritores suficientes. A variante
PostgreSQL usa a mesma infraestrutura e uma sonda MySQL independente.

Para resumir o JSONL, usar `python3 test/queue_summary.py caminho/results.jsonl`.

O primeiro piloto esgotou portas efêmeras do cliente ao reutilizar um único
destino (`EADDRNOTAVAIL`). Foi corrigido usando porta distinta por ensaio e
repetindo a bateria; o erro não foi contado como limite do servidor. Também
foram corrigidos preparos de banco ausentes nos testes novos de PostgreSQL e
leitor lento antes de aceitar seus resultados.

Não foram medidos nesta bateria: TLS/SCRAM, rede remota, socket Unix, limite
absoluto de descritores/memória, commits duráveis ou mistura representativa de
consultas de produção. Não houve reinstalação do pacote nem alteração de
configuração do serviço de produção.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

