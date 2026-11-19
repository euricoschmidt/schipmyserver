<!-- Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.
Documentacao proprietaria e confidencial. -->

# Fleet — cluster multi-master da SchipDB

A compatibilidade com tabelas sem chave e Pt/Lt, o modo de identidade e as
condicoes de implantacao estao em [release-0.5.17.md](release-0.5.17.md).
As restricoes e formatos descritos no diario abaixo sao historicos.

13/10/2026. Substituiu o desenho anterior, já removido do código (diagnóstico
em [fleet-fase0.md](fleet-fase0.md)): ele tirava um retrato do banco inteiro
por transação, decidia cada uma numa rodada de consenso própria e disputava
uma posição global — 3,7 TPS contra 122 do Galera no ensaio de 11/10. Em
15/10 o código antigo (módulo `libfleet.so`) saiu inteiro e este passou a ser
o único Fleet: `SCHIPMY_FLEET`, estado em `fleet.estado`.

**Extração do módulo (17/10/2026).** Os fontes do agente, transporte e cópia
estão agora em `lib/libschip/fleet/`, com o teste branco em
`lib/libschip/test/fleet_protocolo.c`. O SDK fornece `libschipfleet.a` e o
header público `dbfleet.h`; o servidor os consome sem mudar protocolo,
configuração, estado ou callbacks. `make fleetprotocheck` continua disponível
aqui e encaminha ao teste da libschip. Os caminhos `src/fleet.c` e
`src/fleet_copia.inc` no diário abaixo são históricos. O contrato e o build
do módulo estão em `lib/libschip/manual/FLEET.md`. Esta etapa não integra
escritas C diretas ao cluster nem muda `Tdb_commit` por si só.

**Transações C explícitas (segunda etapa, 17/10/2026).** O módulo acrescenta
`Fleet_trans_liga` e `fleet/fleettrans.c`. O handle associado usa
`Tdb_begin/write/rewrite/delete/commit/rollback`; o provedor opcional do núcleo
coordena o commit com o mesmo agente. O consumidor é controlado pre-fork,
com um handle/canal por processo e callbacks de leitor, transação aberta e
BF. O servidor SQL mantém seu caminho existente.

**Clientes C independentes (terceira etapa, 17/10/2026).**
`SCHIPMY_FLEET_LOCAL=/caminho/absoluto/fleet.sock` escolhe o endpoint local;
na implementação atual, ele é habilitado por padrão em `<raiz>/fleet.sock`,
reservando até oito vagas locais conforme a quantidade de workers SQL.
Programas separados, do mesmo UID e na mesma raiz, usam
`Fleet_cliente_abre/fecha` da libschip. O módulo coordena leitores SQL, BF,
barreira de cópia, durabilidade e revogação de handles por DROP de banco.
Morte com transação aberta exige cópia. Reiniciar o nó exige fechar os
clientes que ainda mantêm seus arquivos mapeados. O contrato completo está
em `lib/libschip/manual/FLEET.md`; `make fleetlocalcheck` exercita esse caminho
com executáveis SDK independentes e servidores SQL normais, incluindo
240 commits concorrentes, DDL, reinício e recuperação. Também roda com
`SCHIPMY_SYNC_ON_COMMIT=1`.

`make fleetccheck` verifica escrita C/SQL nos três nós, inclusive texto longo,
savepoint, rollback, PK alterada, conflito, partição, replay e esquema antigo.
`make fleettranscheck` verifica falhas nas fronteiras de decisão, sem permitir
rollback/close de resultado desconhecido. O contrato está no manual do
módulo; apenas tabelas já elegíveis para writeset participam.

**Espera causal C (quarta etapa, 17/10/2026).** `Fleet_trans_posicao` publica
a posição do último commit C confirmado e `Fleet_trans_espera` aguarda sua
aplicação em outro nó, fora de transação e com prazo. Timeout não invalida o
nó; canal perdido, divergência e handle antigo não prometem sucesso. A
barreira pode preceder uma leitura SQL no destino; acesso C direto continua
dependendo das travas do motor. O contrato está no manual da libschip.

**Hospedeiro nativo (quinta etapa, 17/10/2026).** O SDK fornece `schipfleetd`:
supervisor, agente e endpoint local para aplicações C, sem iniciar servidor
SQL. São até 64 clientes, com bancos/esquemas previamente provisionados.
DDL exige outro hospedeiro com executor adequado; DDL recebida pelo
schipfleetd invalida o nó. `Fleet_no_trava` impede dois hospedeiros na mesma
raiz e o protocolo local versão 2 transmite a marca de concorrência aos
clientes C. `make fleethostcheck` valida três nós, escrita C concorrente,
posição causal, parada limpa, queda/recuperação e cancelamento da cópia.
O pacote libschip instala o executável e o manual de uso.

**Associação automática (sexta etapa, 17/10/2026).** `Tdb_open` detecta o
registro `fleet.local` publicado pelo agente e associa programas C existentes
ao mesmo agente do servidor. O runtime fornece `libschipfleet_auto.so`,
carregado sob demanda pela libschip compartilhada. Os argumentos e o
inicializador de layout do programa são preservados. Escritas Tdb isoladas
recebem transações implícitas; grupos explícitos conservam seus limites.
`Tdb_close` libera a associação. Raízes comuns seguem locais; raízes Fleet
recusam abertura quando não conseguem associar, inclusive com daemon parado.
Binários estáticos precisam de religação e acessos diretos Tflat/mmap não
são interceptados. `make fleetautocheck` verifica o caminho sem API Fleet no
cliente, escrita simultânea C/SQL nos três nós e indisponibilidade do agente
ou módulo. Contrato completo no manual da libschip.

## Versão funcional implantada (18/10/2026)

A fase de otimizações foi encerrada. A versão funcional `0.5.16+schip1`
foi implantada primeiro no schip e depois no subspace, com backups frios
verificados, experimentos desligados e validação dos serviços, SQL e dados.
Fleet permanece desativado nos bancos de produção, conforme a configuração
anterior; esta atualização não modifica a topologia nem a durabilidade local.
Pacotes, inventário dos consumidores, reversão e procedimento estão em
[release-0.5.16.md](release-0.5.16.md). As rodadas de desempenho abaixo são
histórico e não constituem pendências para o funcionamento do Fleet.

## Situação funcional (17/10/2026)

Esta seção é o resumo. A seção "Estado", mais abaixo, é o diário em ordem de data.

**O que existe** (commits `0e7d537` no schipmyserver e `85d82d6` na libschip):

- *Replicação e consenso:*
  - escrita em qualquer nó, pelas três portas (MySQL, PG e MSSQL);
  - certificação de writeset lógico na ordem do líder eleito;
  - BF abort;
  - DDL em ordem total, com barreira por banco;
  - CREATE e DROP DATABASE replicados.
- *Falhas e volta de nó:*
  - troca de líder com pré-votação;
  - partição de rede;
  - volta de nó pelo estado (IST);
  - volta automática por cópia (SST), com o doador continuando membro do consenso;
  - reinício total do cluster.
- *Transação grande:* até `FLEET_TX_MAX` (1 GiB), enviada em fragmentos de até 1 MiB.
- *Operação:*
  - controle de fluxo;
  - estado do cluster por SQL (`SHOW STATUS LIKE 'fleet_%'`, com `fleet_pronto`, que equivale ao "Synced" do Galera);
  - rastro por posição para diagnóstico (`SCHIPMY_FLEET_RASTRO`).

**Como foi verificado:**

- *Testes locais de 3 nós, todos passando:*
  - `fleet_local`
  - `fleet_falha`
  - `fleet_particao`
  - `fleet_divergente`
  - `fleet_dialetos`
  - `fleet_copia`
  - `fleet_grande`
  - `fleet_decisao_tardia`
  - `fleet_reinicio`
  - `make fleetprotocheck`
- *Teste longo no cluster de teste* (subspace a/b e schip c, pkg36, em `/opt/fleet-fase0`):
  - carga: Zabbix 7.4 real, transferências com invariante de soma e sysbench;
  - falhas em rodízio: parada limpa, `kill -9` em seguidor, `kill -9` no líder, partição de 90 s e reinício total;
  - em 17/10, o ciclo completo passou limpo: 15 conferências seguidas sem divergência e os três prontos em 5 s depois de cada falha;
  - o Zabbix só registrou quedas de conexão nos instantes das falhas e se reconectou sozinho.
- *Divergências:* as duas que o teste longo encontrou estão explicadas e corrigidas (ver "O que o teste longo achou" e "Reinício total" abaixo). A nota que faltou num nó às 20:08 de 16/10 vinha do fechamento com decisão pendente.

**Em aberto:**

- *Revisão externa* do código de 15 a 17/10: volta por cópia, fragmentos, `Fleet_abandona`, estado `FLT4`, barreira de DDL por banco. Pedida e ainda não feita. As três revisões anteriores acharam defeitos reais.
- *Teste longo:* falta tempo acumulado. A meta é de 2 a 3 dias seguidos sem nenhuma conferência falhar.
- *Controle de fluxo × doador:* com o cluster parado por um nó lento, nenhum doador consegue esvaziar as transações locais. Não há conserto; ficou menos provável depois do índice no desfazer da libschip.
- *Instalação do esquema numa transação única:* o `server.sql` do Zabbix, por exemplo, leva cerca de 10 min pelo cluster, e enquanto isso as leituras nas mesmas tabelas esperam até o prazo de trava (1205).

**Antes de produção:**

- O Fleet replica o servidor inteiro e não existe lista de bancos replicados. A instância de produção tem bancos que o Fleet recusaria (tabelas sem chave única: REDCap e outros) ou não veria (apps que gravam direto pela libschip). Ver "Fleet na produção do subspace".
- Faltam 3 votos: o 3º nó ou um árbitro sem dados.
- O caminho mais curto é uma instância dedicada só para o Zabbix, com porta, unidade e diretório próprios, em 3 nós.
- Situação hoje:
  - a produção está na `0.5.16~fase0.22`, com o Fleet desligado;
  - nada desta fase foi empacotado nem instalado.

## Meta e referência

- Escrita aceita em **qualquer nó**; leitura local.
- Comparação cluster contra cluster com MariaDB + Galera 4.23, 3 nós, mesma
  divisão de núcleos (a e b no subspace com 3 núcleos cada, c no schip). Meta
  ≥ 2× o Galera. Referência medida: [fleet-fase0.md](fleet-fase0.md), seção
  "Referência de cluster".
- Desligado: custo zero (nenhum ponto de chamada ativo, como hoje).

| Galera, melhor ponto | relaxado | durável |
|---|---:|---:|
| point_select (dist) | 188.057 | — |
| read_only (dist) | 6.763 | — |
| write_only | 11.404 | 5.611 |
| read_write | 4.092 | 1.789 |

O nó isolado já faz mais que isso (relaxado write_only 26.335; durável com o
log de refazer 19.960). O que o cluster pode perder é o que custa o protocolo.

## Modelo (o do Galera, com ordem por líder)

1. A transação roda LOCAL, com as travas de linha da escrita paralela.
2. No COMMIT o nó monta o **writeset lógico**: por linha alterada, a operação
   (insert/update/delete), a identidade lógica (valor da chave primária,
   velho e novo) e a imagem nova (sem recid, com o conteúdo de texto longo);
   mais as **chaves de certificação** (hash de tabela + chave primária e
   únicas, velhas e novas) e `depende` = última posição global já aplicada
   no nó. As travas seguem seguras.
3. O writeset vai ao **líder**, que dá a posição global (ordem total) e
   distribui em **lotes** a todos. Lote confirmado = maioria recebeu.
4. Cada nó **certifica** cada writeset na ordem global, de forma
   determinística (todos chegam ao mesmo resultado): conflito se alguma chave
   foi escrita por writeset aceito com posição em (`depende`, posição).
5. Na origem: aceito → commit local e OK; rejeitado → rollback e 1213 (o
   mesmo código do Galera). Nos outros: aceito → **aplicação** nativa pela
   chave primária, na ordem global.
6. Aplicação que esbarra em trava de transação local: a local perderia na
   certificação de qualquer forma — se já foi enviada, espera; se ainda não,
   é **abortada à força** (BF abort, como no Galera) e o cliente recebe 1213.
7. DDL: ordem total isolada (TOI) — vai como texto na ordem global e cada nó
   o executa naquela posição, com o que veio antes já aplicado.

**Barreira causal local (correção em fontes de 19/10, ainda não implantada).**
Antes de responder a um aceite local, o agente publica sua posição. Outra
transação de escrita só inicia quando a posição aplicada alcança esse marco.
Sem isso, o próximo cliente podia observar o commit local e enviar seu writeset
com `depende` anterior a ele, conflitando com a própria escrita já confirmada.
DDL em outro banco ampliava a janela ao atrasar o aplicador global. A espera
ocorre sem manter travas do aplicador; ao alcançar o marco, o agente acorda os
workers. Não se eleva artificialmente `depende` nem se dispensa certificação,
flush ou tratamento dos conflitos reais. Leitura causal entre nós continua
sendo um contrato separado.

A memória compartilhada privada mudou. O protocolo **local** passa a v4 e
recusa módulos v3 antes do mmap; o protocolo TLS entre os nós e os dados em
disco permanecem iguais. Uma futura versão deve entregar juntos hospedeiro,
`libschipfleet.a`, `libschipfleet_auto.so` e clientes ligados estaticamente ao
módulo. Programas C que usam somente a API usual da libschip continuam sem
alteração de fonte, mas precisam carregar o novo módulo automático.

Regressão: `make fleetmultibancoddlcheck` cria três nós locais, quatro bancos
de carga, clientes MySQL/PG e bancos de manutenção descartáveis, com durabilidade
ativa e agrupamento desligado. Confere commits, rollback, réplica final e recusa
de disputa real. O teste integra o gate de empacotamento `releasecheck`.

Leitura em outro nó pode ver o estado de alguns lotes atrás (como o Galera
com `wsrep_sync_wait=0`). A API C oferece espera causal por posição;
as portas SQL não fazem essa espera automaticamente.

## Peças e processos

| Peça | Onde | Reuso |
|---|---|---|
| captura do writeset | libschip, a partir do desfazer (mesma fonte do log de refazer) | `Tdb_undo`, `Tkey_encode`, `Tvarlen` |
| aplicação nativa | libschip: localizar pela chave, gravar imagem + texto longo | `Tflat_readkey`, `Tdb_write/rewrite/delete` |
| agente Fleet | processo filho do supervisor: rede, líder/seguidor, certificação, aplicação | `fleetnet` (TLS 1.3, certificados fixados) |
| fila worker → agente | memória compartilhada + eventfd; conexão estacionada como no commit durável | `Srv_st_durav`, despertar por eventfd |
| certificação | índice em memória chave → última posição, podado abaixo do menor `depende` | novo (o `fleetcert` persiste em árvore: pesado no caminho quente) |

Tabela sem chave primária ou única não replica (o commit é recusado com erro
claro) — o Galera também exige PK para funcionar direito.

## Etapas

| Etapa | Entrega | Verificação |
|---|---|---|
| M1 | writeset lógico: captura e aplicação na libschip | aplicar em outra raiz e comparar tabela a tabela, com texto longo, delete, PK alterada |
| M2 | agente + líder fixo + lotes + certificação + resposta na origem; 3 nós locais | escrita concorrente nos 3, conteúdo idêntico no fim, conflito vira 1213 |
| M3 | BF abort, DDL em ordem total, AUTO_INCREMENT com passo/deslocamento por nó | testes de concorrência com aplicador; DDL durante carga |
| M4 | implantação no subspace + schip; sysbench distribuído contra o Galera | matriz relaxado/durável, invariantes |
| F2 | troca de líder (eleição por termo), entrada de nó (cópia + catch-up pelo log), durabilidade por maioria, controle de fluxo | injeção de falhas com processos reais (`test/fleet_falha_check.sh`) |

M1-M4 rodam com membros fixos e sem queda de nó: são o caminho de
desempenho e correção do caso normal, que é onde o desenho anterior falhou. F2 é
indispensável antes de produção.

## Estado

**M1 — pronta (13/10/2026).** `libschip/src/dbwriteset.c`: `Tdb_writeset`,
`Tdb_writeset_aplica`, `Tdb_writeset_chaves`. `make writesetcheck`
(`WS_TX=3000`): transações aleatórias num banco, writeset aplicado em outro,
tabelas idênticas byte a byte (texto longo, troca de PK, delete, insert+delete
na mesma transação, chave composta, ROLLBACK), índices = varredura, chaves de
certificação separando linhas distintas, tabela sem chave recusada.
Armadilhas do motor: toda tabela tem chave única implícita no `recid` (local
do nó, nunca identifica linha entre nós); `DbErro` devolve o que o tratador
instalado devolve; `Tvarlen_readat_buf` conta o tamanho sem o NUL.

**M2 e M4 — funcionando entre schip e subspace (13/10/2026).** Agente
`src/fleet.c` (um processo por nó), integração no servidor (COMMIT explícito
estaciona até a decisão), `scripts/fleet_no.sh` (a e b no subspace, c no
schip; agentes nos IPs reais, MySQL de teste só na VPN), `scripts/fleet_compara.sh`
(MD5 das tabelas nos três nós), `test/fleet_local_check.sh` (3 nós locais;
`ATRASO=1` sobe um nó com carga em curso; diagnóstico com `PILHA=1`). Em
todas as rodadas os três nós terminaram idênticos.

Correções que os testes forçaram: reenvio de lote perdido (frames se perdem
na partida e em queda de conexão) com retenção no líder até todos
confirmarem; contrapressão no fleetnet (derrubava a conexão com buffer TLS
acima de 128 KB); recid da origem no INSERT aplicado; trava de valor da
chave antes de localizar a linha; agente no protocolo de tabela suja (um
DISTINCT relia linha recém-apagada); aplicação em grupo (um fsync por grupo
de até 256 writesets); controle de fluxo (líder segura a ordem com um nó mais
de 2.000 posições atrás na aplicação); **BF abort** (aplicação esbarrando em
transação local sem decisão a desfaz — sem isso o controle de fluxo e as
travas locais formavam um impasse e o cluster parava). 12 workers por nó: com
3, o COMMIT esperando o cluster segurava o worker (conexões do mesmo worker
são seriais) e o teto era ~7.400 TPS.

Galera remedido na mesma rede (gcomm nos IPs reais, com TLS):
`build/fleet-bench/fase0-galera2/`. Fleet: `build/fleet-bench/fleet-resf1/`
(relaxado, antes do BF/grupo/fluxo) e `fleet-resf3/` (durável).

| relaxado, TPS | Fleet | Galera | |
|---|---:|---:|---|
| point_select 64 thr, um nó | 166.413 | 82.681 | 2,0× |
| point_select 32 thr, dist | 233.608 | 181.033 | 1,3× |
| read_only 32 thr, um nó | 4.310 | 3.410 | 1,26× |
| read_only 32 thr, dist | 4.752 | 6.645 | 0,72× |
| write_only 1 thr, um nó | 4.286 | 800 | 5,4× |
| write_only 8 thr, um nó | 12.280 | 8.089 | 1,5× |
| write_only 32 thr, dist | 15.707 | 11.815 | 1,33× |
| read_write 32 thr, um nó | 2.188 | 2.377 | 0,92× |
| read_write 32 thr, dist | 3.416 | 4.160 | 0,82× |

| durável, TPS | Fleet | Galera |
|---|---:|---:|
| write_only 64 thr, um nó | 3.836 | 5.343 |
| read_write 32 thr, um nó | 1.872 | 1.084 |
| write_only 32 thr, dist | 755 | 844 |
| read_write 64 thr, dist | 552 | 1.394 |

Onde perde e por quê: leitura distribuída — o nó do schip divide núcleos com
a produção e cada consulta do cliente no subspace paga a ida e volta até lá
(read_only no nó c: 1.939 com cliente remoto, 3.247 com cliente local);
durável distribuído — os nós a e b dividem o disco lento do subspace (2,8 ms
por fsync) e o controle de fluxo segura o cluster no ritmo dele; conexões do
mesmo worker seguem seriais (fase B da escrita paralela).

**M3 — pronta (13/10/2026, só nos 3 nós locais; ainda não implantada).**
`AUTO=1 DDL=1 sh test/fleet_local_check.sh` (também com `ATRASO=1`).

- *Autocommit replicado.* Antes, escrita sem `BEGIN` gravava só no nó local
  (divergência calada). Agora vira transação do servidor (`fleet_auto`); no
  fim do comando o writeset vai ao agente e a resposta fica **retida**
  (`Srv_st_fleet`, fora do epoll, como o commit agrupado) até a decisão:
  aceito confirma e manda o OK guardado, conflito desfaz e manda 1213. O
  pacote não é reexecutado. Em lote multi-instrução a espera é síncrona (a
  instrução seguinte depende desta). Erro, prazo de trava vencido e impasse
  desfazem a transação implícita.
- *Reexecução no BF abort (replay, como no Galera).* O BF desfazia e
  respondia 1213 a uma transação cujo writeset **já estava no cluster**,
  supondo que ela perderia a certificação; mas a trava disputada nem sempre é
  chave certificada (dois INSERTs de notas diferentes), o cluster a aceitava
  e só o nó de origem ficava sem ela. Agora o worker marca o ticket na memória
  compartilhada (`Fleet_replay_marca`) **antes** de desfazer qualquer coisa; o
  agente, ao chegar na posição dela em ordem, aplica o writeset ele mesmo e
  responde `FLEET_APLICADO` (depois de publicar `aplicada`). Só então o cliente
  recebe o OK. ~60 reexecuções por rodada do teste.
- *AUTO_INCREMENT por nó.* `Tsql_auto_passo`/`Tsql_auto_desloc` na libschip
  (fórmula do MySQL); no Fleet, passo = nós e deslocamento = nó+1, e
  `SHOW VARIABLES` mostra os valores reais. INSERTs simultâneos nos três nós
  não disputam mais o mesmo id.
- *DDL em ordem total (TOI).* O worker não executa a DDL: manda
  `FDL2`+sql_mode+dialeto+opções+texto ao agente e retém a resposta. Na certificação ela é
  sempre aceita e vira **barreira**: writeset com `depende` anterior a ela foi
  montado sobre o esquema antigo e recebe 1213. O agente de **cada** nó (o da
  origem inclusive) a executa sozinha na posição dela, pelo mesmo
  `Srv_sql_run` do cliente numa conexão sintética; a origem recebe
  `FLEET_APLICADO` ou `FLEET_DDL_ERRO` com o erro (que é o mesmo do nó sozinho).
  Vale nas três portas (ver "Fleet nas três portas"); o texto é lido no
  dialeto da porta de origem. `CREATE/DROP DATABASE` também (ver "DDL de
  banco"). Limites: no PostgreSQL e no MSSQL, DDL depois de escrita na mesma transação é
  recusada (no MySQL o commit implícito a precede, decidido pelo cluster); a
  barreira é por cluster, não por tabela.

**F2 — troca de líder e volta de nó (13/10/2026, 3 nós locais).**
`FALHA=<0|1|2> [VOLTA=1] sh test/fleet_falha_check.sh`: `kill -9` em um nó
no meio da carga; os dois que ficam seguem confirmando, terminam idênticos, a
soma se conserva e **nenhuma nota cujo cliente recebeu OK falta** (inclusive
as do morto). Com `VOLTA=1` o morto volta por cópia e os três terminam
idênticos com carga nos três. Passa para os três nós (o líder inclusive).

- *Vida dos pares.* Último quadro de cada par; morto após 1,5 s. Controle de
  fluxo só com os vivos (antes um nó caído parava o cluster). Retenção do log:
  o líder guarda até o mais lento de todos, mas um morto segura no máximo
  `FLEET_RETEM` (2M) posições atrás do vivo mais lento; seguidor guarda as
  últimas 100 mil (pode virar líder). A compactação agora libera os `ws`
  (vazavam).
- *Eleição (Raft).* Termo em todo quadro (`T` avisa líder velho). Seguidor sem
  ouvir o líder por 1 s + sorteio candidata-se (`V`/`v`); voto exige log tão
  atualizado (termo da última entrada, depois posição); quem ouviu o líder há
  pouco nega voto **sem adotar o termo** (nó isolado que volta não derruba o
  líder). Lote não mistura termos; cada entrada guarda o termo de quem a criou.
  O líder novo põe um NOP do seu termo e só conta maioria a partir dele
  (figura 8 do Raft). Ao adotar um líder, o seguidor **não** corta o log
  (ver "Revisão de 15/10"): só conflito por posição e termo substitui.
  Cada voto conta uma vez por par (`votantes`).
- *Writesets pendentes.* A origem guarda o que enviou até a decisão e reenvia
  ao líder novo; o líder recém-eleito descarta o que já está no log pelo par
  (origem, ticket). Tickets vêm de um gerador em memória compartilhada semeado
  pelo relógio: um nó reiniciado repetia tickets e o líder os descartava como
  duplicata (cliente esperando para sempre).
- *Entrada própria sem quem espere* (worker que desistiu, nó que voltou):
  o agente a aplica como remota — ninguém mais a confirmaria.
- *Parada limpa e volta.* O supervisor para os workers primeiro (eles esperam
  as decisões) e depois o agente, que esvazia a aplicação e grava
  `fleet.estado` (posição, termo, barreira de DDL, a tabela de certificação
  — sem ela a certificação do nó que volta não seria determinista —, o commit
  conhecido e a **cauda** recebida além do aplicado, que pode já estar na
  maioria). O voto fica em `fleet.voto`, gravado com fsync antes de sair e
  nunca consumido (ver "Segunda revisão"). Na volta o
  estado é consumido e o nó entra como seguidor; sem líder conhecido, pergunta
  a todos (`A`) e o líder responde `C`. Quem **caiu** acha só o marcador
  `fleet.membro`: recusa entrar (posição desconhecida) e pede cópia.
- *Cópia (SST).* Automática desde 16/10 (ver "Volta por cópia"): o nó que
  entra recebe os bancos de um doador vivo, que segue membro. Antes era à
  mão, com o doador parado — e com 3 nós e um morto o cluster ficava sem
  maioria durante a cópia. O `fleet.voto` do próprio nó continua sendo
  preservado.

**No cluster real (13/10, pacote `0.5.16~fase0.18` extraído em
`/opt/fleet-fase0/pkg18`, nada instalado):** `scripts/fleet_falha_real.sh` —
sysbench `write_only` 32 threads em b e c, `kill -9` no líder (a) aos 20 s:
12 mil TPS → 0 em 21 s, 1.986 em 22 s, 0 em 23 s, 11 mil em 24 s (cerca de
3 s sem confirmar: detecção 1,2-1,9 s + eleição + reenvio dos pendentes); o
sysbench não abortou (709 mil transações) e b e c terminaram idênticos. Volta
de a por cópia de b parado limpo (`fleet.estado` de 4,5 MB, quase tudo
tabela de certificação), carga nos três (16.289 TPS) e os três idênticos.
Desempenho sem regressão: `write_only` um nó 8 threads com semente nova,
pacote 17 11.177-11.605 contra 18 11.014-11.279 TPS; CPU do servidor por
transação 31 µs (17) contra 28-29 µs (18). `read_write` distribuído caiu de
3.398 (resf1) para ~2.000 já no pacote 17 — veio com BF/grupo/fluxo ou com o
ambiente, não com a F2; a investigar.
`KillMode=mixed` na unit (`packaging/systemd/schipmyserverd.service`) e no
`fleet_no.sh`: com o padrão o systemd mandava SIGTERM ao grupo todo e o agente
gravava o estado antes de os workers confirmarem.

Limites que ficam (a cópia com o doador membro saiu em 16/10): log
durável (queda de todos os nós ao mesmo tempo perde o que não foi aplicado),
reenvio duplicado de writeset mais velho que a retenção do líder.

**Leitura: dois desperdícios no motor (13/10 noite).** A queda do
`read_write` distribuído (3.398 → ~2.000) era do caminho de rede do cliente
até o schip: a porta MySQL de teste só existe na VPN, que hoje tem 0,68 ms de
RTT (IP real: 0,28 ms) — e o Galera, medido em seguida pelo mesmo caminho,
fazia 3.296. Isolando por nó e por tipo de consulta (CPU do servidor por
transação no nó b, `perf` com pilha DWARF), `ORDER BY` e `DISTINCT` sobre 100
linhas custavam 200-250 µs a mais que a faixa simples:
- `Tsql_sort_row` (e `Tsql_join_sort_row`) reservavam as 32 chaves de
  `SQL_MAX_ORDER`, cada uma com texto embutido de 256 bytes — ~9,5 KB por
  linha; 100 linhas moviam ~1 MB entre `realloc`, `memset` e o `qsort`
  (45% da CPU do `ORDER BY c`). Agora as chaves ficam no fim da struct e o
  vetor usa passo de só `norderby` chaves.
- A chave do `DISTINCT` fazia `Tbuf_new`/`Tbuf_close` e `Tbuf_printf` por
  linha; agora um buffer reaproveitado e montagem à mão.
Local: `ORDER BY` 4.738 → 10.000 TPS, `DISTINCT` 3.752 → 7.576. `sqlcheck`
851/851, `dialetocheck` 0 faltas/0 divergências, `observiumquerycheck` 176/176,
semi-junção ok.

| distribuído, mesmo caminho, em seguida | Galera | Fleet antes | Fleet agora |
|---|---:|---:|---:|
| read_write 8 thr | 3.243 | 1.882 | 2.494 (0,77×) |
| read_write 32 thr | 4.231 | 3.036 | 4.131 (0,98×) |
| read_only 32 thr | 6.795 | 4.510 | 8.314 (1,22×) |
| write_only 32 thr | 11.660 | 16.273 | 16.007 (1,37×) |

Atenção: as portas 3460 e 3440 do schip estão ABERTAS para a internet
(testado de fora); os servidores de teste continuam só na VPN/loopback.

**Escrita relaxada: chamadas de sistema por instrução (13/10 noite).** Perfil
inclusivo dos workers no `write_only` (perf DWARF no subspace):
`Srv_dbslot_refresh` + `Srv_database_exists` custavam ~12% (lstat + statx +
pread da geração do esquema A CADA instrução). Agora: a geração do esquema é
lida por `mmap` do `.schema.gen` (libschip `dbschema_gen.c`; o mapa é por
descritor e desfeito antes do close); e com o `flock` compartilhado do banco
mantido desde a última verificação, o banco não pode ter sido apagado nem
recriado (`DROP DATABASE` exige o exclusivo) — só a geração importa. Também:
o cache de FK guardava UMA tabela (o sysbench alterna 8: `stat` por
instrução) — agora o estado do arquivo é por banco/geração/segundo; o CHECK
fazia `snprintf`+`stat` por LINHA gravada — agora por geração/segundo; o
`AUTO_INCREMENT` abria e fechava o `.seq` por INSERT — agora descritor em
cache (invalidado pela geração; reaberto depois de `fork`, porque `flock` é
por descrição de arquivo). Mudança de FK/CHECK em outro processo aparece em até 1 s
(o `stat` do segundo seguinte — a semântica de antes); o ROLLBACK que
restaura arquivo de catálogo faz a geração andar (sem isso o cache do próprio
processo ficava com a restrição desfeita — achado pelo `sqlcheck`). Fazer a
geração andar no COMMIT de toda transação que gravou catálogo foi tentado e
desfeito: disparava nos commits internos de um `ALTER` em curso e os workers
reabriam o banco com o catálogo pela metade (2 em 5 rodadas do teste do Fleet
com DDL; 0 em 5 sem).
Escrita: um nó 8 thr ~11.100 → 12.848-13.223; distribuído 32 thr ~16.200 →
17.839-17.914 (1,54× o Galera).

**Durável: segmentos do log reciclados.** Medido no disco do subspace:
`fdatasync` depois de sobrescrever blocos já escritos 0,54 ms; depois de
append (o arquivo cresce, o journal desce junto) 1,29 ms. O log de refazer
agora reserva a posição de cada entrada por contador atômico em `redo.ctl`
(`pos[]`, controle v2) e grava com `pwrite`; o checkpoint guarda o segmento
processado como `redo.livre.<n>` (até 2) e o reaproveita no giro seguinte;
cada entrada leva o número do segmento + 1 (entrada de um uso anterior do
arquivo não casa). A reciclagem nunca atravessa reinício (a recuperação, com a
trava exclusiva, apaga os livres — senão um livre voltaria com o MESMO número
e as entradas velhas passariam por válidas); queda com o controle v1 ainda
reaplica o formato antigo. `redo_log_check` normal e `CKPT=200000` passam,
`REDO=off` continua falhando (controle), parada limpa não deixa segmento.

| durável, 32 thr, Galera medido em seguida | Galera | Fleet antes | Fleet agora |
|---|---:|---:|---:|
| write_only um nó | 5.160 | 3.974-6.253 | 7.661 (1,48×) |
| write_only distribuído | 5.113 | 2.516-2.788 | 4.802 (0,94×) |
| read_write distribuído | 3.959 | 1.212-1.557 | 2.146 (0,54×) |

**Durável, segunda rodada (13/10 noite).**
- Segmento novo sem livre para reciclar agora é PRÉ-ALOCADO com zeros de
  verdade pela thread do checkpoint antes de publicar (`fallocate` deixaria
  extents "não escritos" e convertê-los é metadado a cada entrada); o primeiro
  segmento, criado vazio pelo primeiro escritor, gira cedo (4 MB).
- Checkpoint preguiçoso (`SCHIP_REDO_SEGS`, padrão 8, como o `max_wal_size`
  do PostgreSQL): segmentos de 64 MB giram, mas só o excesso sobre 8 é
  processado e reciclado; com escrita parcial no log (`quebrado`) processa
  todos. A/B alternado (`write_only` durável distribuído): 1 segmento 3.910 e
  4.788, 8 segmentos 5.345 e 4.059 — dentro da oscilação; mantido por
  desenho, ganho não comprovado. Segmento de 1 GB só serve com pré-alocação
  (sem ela o teste inteiro rodava num arquivo crescendo: 2.216 TPS).
- Disco do subspace: Samsung 980 (NVMe de consumo, sem proteção de energia)
  em RAID1 md — cada fsync esvazia o cache dos dois; schip: Micron 5300 (SSD
  com proteção), fsync 0,13-0,22 ms.
- Custo do commit durável por transação, um cliente (`read_write`, mesma
  base, relaxado → durável): Galera 1,92 → 2,99 ms (+1,07); Fleet no LÍDER
  1,03 → 1,45 ms (+0,4); Fleet num SEGUIDOR do subspace 1,09 → 2,9-3,4 ms
  (+2); seguidor c (schip, pela VPN) 21,4 → 22,8 ms (+1,4). Linha do tempo
  (strace, mesmo relógio): decisão em 0,8 ms, `fdatasync` 0,85 ms, e o agente
  do líder aplicando o mesmo writeset com o próprio `fdatasync` ao mesmo tempo
  no mesmo disco (a e b dividem o RAID).
- Sob carga, agentes em dia (nada recebido sem certificar, nada certificado
  sem aplicar, fila do líder vazia): o limite do `read_write` durável está
  nos workers — uma transação por worker e por banco (as conexões do mesmo
  worker não se sobrepõem, e seus commits não se juntam no mesmo fsync). É a
  fase B da escrita paralela.
- Ainda por instrução: `pread` do `mysql/sets/generation.auth` (geração do
  catálogo de contas) — mesmo remédio do `.schema.gen` (mmap).

**Durável: o que NÃO resolveu e o que sobra (13/10 noite).**
- Distribuição de conexões: o ouvinte compartilhado com `EPOLLEXCLUSIVE` +
  rodízio já põe no máximo UMA conexão de cliente por worker (conferido em
  `/proc/<pid>/net/tcp` no nó a, 32 clientes, 32 workers). A serialização
  por worker não limita este teste.
- Ordem das respostas do commit agrupado: desligada só para medir (inseguro),
  `read_write` durável distribuído 2.129/2.113 com ordem contra 2.183/2.084 sem
  — não é o gargalo (experimento desfeito).
- `O_DIRECT` no log (entradas alinhadas ao `statx DIOALIGN` do segmento, 512
  bytes): o `fdatasync` caiu de 0,67 para 0,46 ms mas a escrita direta passou a
  custar 0,34 ms (antes 0,007) — 0,80 contra 0,68 ms por commit; desfeito.
  (Galera sob a mesma carga: `pwrite` 0,12 ms, `fdatasync` 0,38 ms, ~957
  flushes/s no nó a.)
- Volume escrito no subspace (nós a+b, `vmstat`), `read_write` durável
  distribuído 32 thr: Galera 18,7 MB/s a 3.955 TPS (4,7 KB/transação), Fleet
  26,2 MB/s a 2.177 TPS (12 KB/transação, 2,6×). Fontes: páginas das tabelas
  (arquivos mapeados; o kernel as desce a cada ~30 s — o InnoDB as segura no
  buffer pool pela janela do log), o log de refazer de cada nó (commits
  próprios E aplicados) e a pré-alocação de segmentos novos (os testes partem
  sempre de base nova e nunca chegam ao regime de reciclagem do checkpoint
  preguiçoso). É trabalho de motor de armazenamento: gestão das páginas sujas
  (adiar/agrupar a descida das páginas das tabelas para a janela do log).

**Durável: o gargalo era o agente, não as páginas (14/10).**
- Medição em regime aquecido (`/proc/diskstats` + `/proc/vmstat`, nós a+b):
  40 MB/s escritos, ~todo cache de páginas; o journal é desprezível. As
  tabelas desciam muito mais que o prazo de 30 s do kernel explicaria porque
  o COMMIT sincronizava toda tabela marcada suja que ele NÃO tocou (sujeira de
  rollback e da liberação adiada de slot) — `strace -k`: `Srv_trans_end` →
  `fdatasync` em dados e índices. Agora o commit coberto pelo log pula essas
  tabelas (lista livre e contagem a recuperação refaz; o rollback registra no
  log as imagens restauradas, sem fsync próprio — `test/redo_rollback_check.sh`,
  que falha sem esse registro). Volume 40 → 28 MB/s; o resto é o kernel
  regravando cada arquivo inteiro a cada ~30 s (prazo por inode) — custo fixo
  do `mmap`, não por transação. Mas o TPS NÃO mudou: o volume não era o gargalo.
- O gargalo: o agente fazia o `fdatasync` do commit da APLICAÇÃO dentro do
  próprio laço (`strace -w -c`: 18% do tempo no líder, 37% num seguidor) e
  nesse tempo não confirmava, não processava o índice de commit nem entregava
  decisões. Agora o commit da aplicação é adiado (`Tdb_sync_adiar`) e os
  descritores vão a uma thread do agente que junta os pedidos; a parada limpa
  espera ela esvaziar antes de gravar o estado.
- Dois travamentos antigos do durável, achados com o retrato novo dos workers
  (SIGUSR2 → estado de cada conexão no stderr): (1) num lote multi-instrução, a
  instrução anterior confirmava (fsync pendente) e a última, retida pelo
  cluster, perdia a retenção — o laço testava o fsync antes; (2) idem com a
  instrução seguinte esbarrando numa trava — o pacote não estacionava. Agora a
  ordem é retenção do Fleet → estacionamento → fsync, e a conclusão do fsync
  não mexe em conexão retida ou estacionada. Também: a espera síncrona do lote
  atende BF a cada volta (a transação que espera vira reexecução).

| pareado, 12 workers | Galera | Fleet |
|---|---:|---:|
| durável write_only um nó 32 thr | 4.846 | 9.442 (1,95×) |
| durável write_only distribuído 32 thr | 5.765 | 11.902 (2,06×) |
| durável read_write distribuído 32 thr | 4.008 | 3.167 (0,79×) |
| relaxado read_write distribuído 8 thr | 2.977 | 2.532 (0,85×) |
| relaxado read_write distribuído 32 thr | 3.668 | 4.630 (1,26×) |
| relaxado read_only distribuído 32 thr | 6.687 | 8.795 (1,32×) |
| relaxado write_only distribuído 32 thr | 12.183 | 18.065 (1,48×) |

**read_write: o 0,79× era oscilação; CPU por instrução e um defeito de junção (14/10 tarde).**
- O `read_write` durável distribuído a 0,79× não se repetiu: o mesmo script,
  em seguida, deu 4.458 contra 4.015 do Galera (1,11×). Medindo com um
  sysbench por nó: durável ≈ relaxado (~4.400-4.500).
- Mesma carga por nó, os dois com 3 núcleos por nó (`taskset`): Galera 4,96
  núcleos (a+b) a 3.946 TPS = 1,26 ms de CPU por transação do cluster; Fleet
  4,50 a 4.440 = 1,01 ms. Os dois batem no teto da máquina (subspace 81%
  ocupado, com o cliente). Teto da espera de leitura por tabela suja,
  medido desligando-a (inseguro, só para medir): +17% (5.300). Sem MVCC, o
  `read_write` aqui fica perto de 1,3×; o resto é CPU por instrução.
- Chamadas de sistema por instrução cortadas (nó a, `strace -c` sob carga):
  `kill(pid,0)`+`getpid` da prova de vida do dono da transação — a palavra
  guarda a marca do PRÓPRIO supervisor no modo concorrente (Tdb_trans_foreign)
  e o BEGIN testava cada transação ativa (Tlk_begin, agora um slot rotativo
  por BEGIN): 386 mil de cada em 8 s → 0; `fstat`+`pread` do
  `generation.auth` vazio (o atalho por mmap exigia 8 bytes; agora estende
  com zeros = geração 0); leitura antecipada do socket (cabeçalho e corpo num
  `read`, só após autenticação e sem TLS; bytes guardados contam em
  Srv_io_pending); despertar direcionado (worker só com leitura parada só é
  acordado quando uma tabela que ela aguarda foi limpa; o agente agora avisa
  ao terminar de aplicar — antes dependia do commit de algum worker); e o
  `epoll_ctl(MOD)` que só reafirmava `EPOLLIN`. CPU por transação 1,01 →
  0,90-0,95 ms.
- DEFEITO antigo (pkg16 já tinha): junção da tabela com ela mesma logo depois
  de outro worker crescer a tabela devolvia 0 linhas (ou SIGSEGV). O clone do
  alias (`sql_file_clone`) dividia `map` com o original, cada um com seu
  `mapped_size`; o primeiro a crescer fazia `mremap(MAYMOVE)` e o outro ficava
  com o endereço desmapeado. Agora o clone mapeia o arquivo por conta própria
  (MAP_SHARED). Achado pelo `authcheck` intermitente ("statement longo
  cancelado": o produto cartesiano "terminava" em 0,86 ms com zero linhas).
  `test/juncao_crescida_check.sh`: 12/24 sem a correção, 24/24 com.

| pareado, 12 workers (14/10 tarde) | Galera | Fleet |
|---|---:|---:|
| durável write_only um nó 32 thr | 4.870 | 9.883 (2,03×) |
| durável write_only distribuído 32 thr | 5.359 | 13.312 (2,48×) |
| durável read_write distribuído 32 thr | 4.003 | 4.451 (1,11×) |
| relaxado read_write distribuído 8 thr | 3.381 | 4.154 (1,23×) |
| relaxado read_write distribuído 32 thr | 4.273 | 5.170 (1,21×) |
| relaxado read_only distribuído 32 thr | 6.728 | 8.840 (1,31×) |
| relaxado write_only distribuído 32 thr | 11.860 | 17.947 (1,51×) |

**CPU por instrução no caminho do SELECT (14/10 noite).**
- Perfil do nó a sob `read_only` por nó: `sql_exec_select` 37% inclusivo;
  envio da resposta (TCP local, kernel) ~20% e `epoll_wait` ~6% — iguais
  para o Galera, um `write` por instrução, nenhum `read` perdido.
- Cortes (todos com o mesmo resultado, conferidos pelas suítes):
  CHAR emitido por cópia direta em `sql_emit_row` (era `Tvar_char` com
  `snprintf("%-*s")` e depois aparar — a coluna `c` CHAR(120) de toda linha
  do sysbench); o próprio `Tvar_char` sem `snprintf` (2 milhões de casos
  conferidos contra o snprintf, inclusive o retorno); comparação de texto
  PAD SPACE numa passada só (eram dois `strlen` por comparação, no qsort do
  ORDER BY); `sql_parse_cond` sem zerar os 16 KB de `native_in` (lido sempre
  até `nnative_in`); SELECT sem agregado sem zerar os 39 KB do acumulador;
  classificador de leitura do servidor com memória por texto (chave: texto,
  banco, protocolo, dialeto, geração do esquema e das ROTINAS — função do
  usuário veta; `test/leitura_tabela_check.sh` agora roda tudo duas vezes e
  tem o caso da função criada depois, que falha sem a geração das rotinas);
  `Srv_word` com pré-filtro pela primeira letra; uma busca `redcap_` guarda
  as duas reescritas do REDCap (eram três `strcasestr` por instrução).
- A/B alternado de CPU por transação (3 rodadas, durável, 12 workers):
  read_only 0,535 → 0,466 ms (−12,9%), read_write 0,927 → 0,858 (−7,4%).
- `make fuzzcheck`: 1 divergência de dado (caso 47) e 11 só de ordem —
  idênticas no build anterior (pkg18), não vêm destas mudanças.

| pareado, 12 workers (pkg22, 14/10 noite) | Galera | Fleet |
|---|---:|---:|
| durável write_only um nó 32 thr | 5.106 | 10.115 (1,98×) |
| durável write_only distribuído 32 thr | 5.814 | 13.519 (2,33×) |
| durável read_write distribuído 32 thr (após 2× write_only) | 3.992 | 3.494 (0,88×) |
| durável read_write distribuído 32 thr (base nova, A/B) | — | 5.224-5.263 (pkg18: 4.823-4.865) |
| relaxado read_write distribuído 8 thr | 3.279 | 4.000 (1,22×) |
| relaxado read_write distribuído 32 thr | 4.257 | 5.721 (1,34×) |
| relaxado read_only distribuído 32 thr | 6.634 | 9.277 (1,40×) |
| relaxado write_only distribuído 32 thr | 11.666 | 19.318 (1,66×) |

**read_write DURÁVEL logo após write_only pesado (achado: é o disco, ver abaixo).** Base nova ~5.250;
logo depois de 2× write_only (≈800 mil DELETE+INSERT): 3.494, 3.685, 5.060,
5.090, 4.162 — de −3% a −33%, variável. No relaxado o mesmo roteiro cai só 3%
(5.688 → 5.528); o disco escreve MENOS nesse trecho (não é descida de páginas
sujas: `Dirty` igual) e o `fdatasync` médio fica igual (0,44-0,47 ms, sob
strace o efeito não apareceu). O log fica com 9 segmentos (acima do limite
do checkpoint preguiçoso, 8); a rodada lenta teve uma rotação no meio, a
rápida também — correlação fraca. O Galera não sofre no mesmo roteiro. É o
que derruba o ponto do pareado (que roda rw depois dos wo).

**Teste do log consertado.** `derruba KILL` em `test/redo_log_check.sh`
mandava KILL aos workers antes do supervisor; o supervisor via um worker
morrer e REFAZIA outro, que ficava órfão com a porta (achado: um worker de
uma bateria anterior escutando na 3621 com o diretório apagado). A rodada
seguinte conversava com ele, o CREATE DATABASE falhava e o controle REDO=off
"passava" sem rodar. Agora o supervisor é congelado (SIGSTOP) antes, como em
redo_rollback_check e fleet_falha_check.

**A queda do durável após write_only é do DISCO (15/10).**
- Amostra a cada 2 s (TPS, CPU, iowait, % ocupado de cada NVMe do md2 e do
  schip) em 4 rodadas de 2× write_only + read_write: as 3 lentas (3.454,
  3.993, 3.994) têm os dois NVMe DESEQUILIBRADOS — um a 90-97% ocupado, o
  outro a 20-40%, iowait 9-20%, quedas a ~1.500 TPS quando um satura; a
  rápida (5.163) tem os dois juntos em ~75%. CPU e schip iguais. Não é
  térmico (30 °C, zero minuto acima do limite de aviso).
- Volume gravado no md2 em 2× write_only: Fleet 6,1 GB (983 mil transações,
  6,1 KB/transação somando a e b; 5,6 GB escrita explícita = log), Galera 1,8
  GB (345 mil, 5,1 KB/transação). Por transação o custo é parecido; o Fleet
  grava 3,4× mais porque faz 2,85× mais transações.
- Prova: o GALERA, depois do MESMO volume (6× write_only), cai de 3.989 para
  2.470 no read_write (−38%) com o mesmo desequilíbrio dos discos.
- Recuperação: 90 s parado e o read_write do Fleet volta a 4.981-5.184, sem
  desequilíbrio (3 de 3).
- Os SSDs (Samsung 980 1 TB, de consumo, sem DRAM) já gravaram 184 TB cada em
  ~1.500 h ligados (12% de desgaste) — boa parte desta campanha de testes.
- `scripts/fase0_cluster.sh` ganhou `PAUSA_S` (pausa antes de cada ponto,
  os dois sistemas iguais); o pareado durável passa a usar 90 s.

| pareado durável com PAUSA_S=90 (pkg22, 15/10) | Galera | Fleet |
|---|---:|---:|
| write_only um nó 32 thr | 5.200 | 10.081 (1,94×) |
| write_only distribuído 32 thr | 5.548 | 13.465 (2,43×) |
| read_write distribuído 32 thr | 4.137 | 5.150 (1,24×) |

**Leitura sem espera, etapa 1 (15/10).**
- Antes: leitura de tabela com transação alheia aberta (bit `sujo` de outro
  worker) esperava a transação inteira — e o bit também protegia a ESTRUTURA
  (árvore e páginas mapeadas): o escritor só esperava os leitores na primeira
  escrita da tabela.
- Agora há um terceiro mapa, `escrevendo`: vale só durante cada instrução de
  escrita e durante COMMIT/ROLLBACK (`Srv_escreve_tudo`, porque o desfazer
  roda com o aviso do motor desligado e o COMMIT solta as travas antes de
  devolver slots). O motor avisa de novo a cada instrução (`Tdb_touch_rearma`)
  e o escritor espera `lendo` esvaziar a cada uma (cede a CPU antes de dormir:
  a leitura simples dura dezenas de µs).
- Leitura simples (uma tabela, sem parênteses/junção/UNION — o classificador
  marca `lsimples`) de tabela só `suja`, entre instruções de outro worker,
  entra sem esperar: o motor (`sql_exec_select`, gancho `Tsql_vigia_set`)
  aceita só busca por igualdade em chave única com a linha sem trava alheia
  (`Tdb_linha_alheia` → `Tlk_linha_alheia`). Linha com trava ou chave não
  achada (apagada ou trocada por transação aberta): conflito passageiro;
  outro acesso (faixa, varredura): conflito de plano, e a memória do
  classificador para de tentar aquele texto. Conflito: nada sai, a saída é
  descartada (marca de `c->net`/`seq`) e a MESMA instrução espera como antes
  (`vigia_negado`; a reexecução não conta de novo nos limites da conta).
  Continuam estritos: `escrevendo` alheio, sujo do agente do Fleet, DDL (bit
  do banco), outra conexão do mesmo worker (o mesmo `Tdb` e a mesma
  transação) e dono fora do pool.
- No Fleet a espera da certificação (`Srv_fleet_commit`) vem antes do
  `Srv_escreve_tudo`: durante ela os leitores entram.
- `test/leitura_sem_espera_check.sh`: linha livre responde na hora; linha
  alterada/apagada/inserida/com chave trocada, faixa e varredura esperam;
  a própria transação vê o que mudou; carga com 3 escritores (a e b da mesma
  linha em duas instruções, DELETE+INSERT da mesma chave, 20% de ROLLBACK) e
  4 leitores: ~50 mil leituras, nenhuma errada. Com a checagem de trava
  desligada o mesmo teste acusa 28 mil leituras erradas e soma final errada.
- Desempenho (sysbench read_write durável, por nó, 3 rodadas alternadas):
  total −2,6% — nó c (clientes remotos, transações mais longas) +20%, a e b
  −5%: o escritor espera os leitores a cada instrução e no COMMIT. O ganho é
  de comportamento: transação longa segurada pela aplicação não trava mais a
  leitura pontual das outras linhas. Mantida por isso (decisão do usuário).

**Instalação (14/10).** 0.5.16~fase0.19 (libschip + schipmyserver) instalada em
schip e subspace, a partir da fase0.15: Fleet v1 removido, cortes de CPU do
SELECT, correção da junção da tabela com ela mesma depois de crescer em outro
worker, leitura sem espera. Antes de instalar: leitura sem espera e Fleet
local durável rodados com o binário e a lib tirados do pacote. No subspace os
serviços que usam o motor foram parados e religados; o Zabbix teve erros só na
janela da troca. O observium segue na 0.5.15. Os pacotes fase0.15 ficaram nos
dois hosts para voltar.

**Revisão de 15/10 (cinco achados no commit `086fa4a`, todos procediam).**
`make fleetprotocheck` (`test/fleet_protocolo.c`) chama as funções reais de
`fleet.c` com quadros montados, sem rede; P2, P3 e P4 falham no código
anterior. P1 e P3 também estão em `test/fleet_local_check.sh`.

- *P1 — escrita feita por SELECT não replicava.* Função armazenada com
  INSERT chamada por `SELECT f()`, `SET @x = f()` (avaliado em `myintro.c`) ou
  `EXECUTE` gravava só no nó local. Agora, com o Fleet ligado, toda instrução
  que não é sabidamente só de leitura abre a transação implícita
  (`Srv_fleet_escreve` lista as exceções: SHOW, USE, BEGIN/COMMIT, SET sem
  função…), e o SET com função a abre antes de `myintro`. Como rede de
  segurança, `Tdb_exige_transacao` faz a libschip recusar escrita em tabela de
  usuário fora de transação durante o despacho (DDL ficam de fora: vão por TOI).
- *P2 — troca de líder cortava entrada já confirmada.* `Fleet_adota` truncava
  o log acima do commit que o seguidor conhecia; a entrada podia estar na
  maioria (commit ainda não anunciado) e o líder novo, por ter votado nela,
  não a reenviaria. Agora vale a regra do Raft: `Fleet_guarda` só substitui
  quando a mesma posição chega com **outro termo** (e nunca o já
  certificado); mesma posição e termo é reenvio. O seguidor só certifica até
  `casada` — o trecho que comprovadamente coincide com o líder corrente —, e
  `A`/`R` usam `casada`.
- *P3 — writeset grande estourava o buffer do lote.* O primeiro item do lote
  pulava a checagem de tamanho; um writeset perto de 1 MiB passava de
  `FLEET_LOTE` (heap-buffer-overflow). Limite `FLEET_WS_MAX` (1 MiB − 4,1 KB,
  `_Static_assert` contra `FLEET_LOTE`): o servidor desfaz a transação e
  responde "transacao grande demais para o cluster"; o agente recusa o que
  passar do limite em vez de montar o lote.
- *P4 — voto repetido elegia.* Cada `v` incrementava o contador; um par que
  repete a resposta (reconexão) contava duas vezes. Agora é um mapa de bits
  por termo.
- *P5 — `APLICADO` da reexecução saía antes do fdatasync.* No modo durável a
  resposta à reexecução espera a geração de sincronização que cobre a posição
  (`Fleet_aguarda`, gerações `pedida`/`feita` da thread de sync). O
  confirmado-em-memória do resto (ACK de maioria antes do fsync dos
  seguidores) é o mesmo contrato do Galera e ficou como está.
- *Achado ao validar: reabertura no meio da DDL.* `AUTO=1 DDL=1` falhava às
  vezes (≈1 em 6, mais com a máquina carregada) com "falha ao recarregar banco
  'fl'" (`Tdb_err_noopen`): o worker reabria o banco enquanto o agente aplicava
  uma DDL em outro processo, com o catálogo citando um arquivo que ainda não
  existia ou já tinha saído. A janela é anterior à revisão; as correções só
  mudaram o tempo. `Srv_dbslot_refresh` agora tenta de novo por até ~0,7 s
  enquanto o banco existe, e a mensagem final leva o código e o errno (o
  texto da libschip vai só ao syslog). Sob duas séries simultâneas: 12/12
  limpas (antes, 3 falhas em 8).

**Instalação (14/10 noite).** 0.5.16~fase0.20 (libschip + schipmyserver) em
schip e subspace, por cima da fase0.19: as correções da revisão e a nova
tentativa de reabertura. Antes de instalar: Fleet local durável com AUTO e DDL
e leitura sem espera rodados com o binário e a lib tirados do pacote. No
subspace os serviços que usam o motor foram parados e religados (janela de
15 s). O observium segue na 0.5.15; os pacotes fase0.19 ficaram nos dois hosts
para voltar.

**Segunda revisão (14/10 noite, quatro achados sobre a fase0.20, todos
procediam).** Testes: `make fleetprotocheck` (estado e voto),
`test/fleet_local_check.sh` (troca de valores únicos) e
`test/fleet_divergente_check.sh` (novo); os três falham na fase0.20.

- *Troca de valores UNIQUE divergia depois de um COMMIT bem-sucedido.* O
  writeset leva o estado final de cada linha; trocar `v` de duas linhas (10↔20
  via 30) chegava como "1 vira 20" e "2 vira 10", e nenhuma ordem de
  regravação passa pelo índice único — os seguidores paravam com os valores
  velhos. `Tdb_writeset_aplica` agora aplica em duas fases: saem as linhas
  apagadas e as que mudam de chave única; depois entram as novas e as que
  mudaram, e as demais são regravadas no lugar. O estado final da origem é
  único e o que ficou de fora não mudou, então a segunda fase não colide. A
  linha que muda de chave troca de recid no seguidor (o recid é local; tabela
  com Pt/Lt não replica). Cobertos: troca, rotação de três, chave primária
  trocada e reusada, apagar e reinserir a mesma chave.
- *Nó com aplicação parada seguia atendendo.* A falha de aplicação só parava o
  avanço (e tentava de novo a cada volta do laço); o nó continuava aceitando
  escrita, que o cluster confirmava, e o cluster terminava com três estados.
  Agora a divergência é permanente (`Fleet_mem->divergente`): os workers
  recusam toda instrução com 1047/08S01 (PG 57P03), menos SHOW; o agente
  recusa writeset novo daquele nó; a parada não grava estado e a volta exige
  cópia. O nó segue no consenso (o log não diverge, só os dados).
- *A parada limpa esquecia a cauda do log.* O estado guardava só o aplicado; o
  que o nó tinha recebido além dele (e podia estar na maioria) sumia na volta
  — o mesmo erro corrigido em `Fleet_adota`, por outro caminho. O estado agora
  leva a cauda (termo, origem, ticket, writeset) e o commit conhecido; na volta
  ela entra sem estar casada com o líder (`casada` = aplicado).
- *O voto era esquecido na volta.* `fleet.voto` (nó, termo, voto) é gravado com
  fsync e rename **antes** de o voto sair e antes de pedir votos; falhando a
  gravação, o nó não vota. O arquivo leva o número do nó: numa cópia sem o
  arquivo do próprio nó (ou com o do doador) o nó se abstém — não vota nem se
  candidata — até seguir um líder, e a abstenção também vai ao arquivo.
  Limite: se o arquivo do próprio nó se perde, um termo acima do líder atual
  visto antes da perda não é recuperável; por isso a cópia o preserva.

**Instalação (14/10, 22h20).** 0.5.16~fase0.21 em schip e subspace, por cima
da fase0.20: as correções da segunda revisão. Antes de instalar, com o binário
e a lib tirados do pacote: nó divergente, Fleet local durável com AUTO e DDL,
queda e volta do líder no durável e leitura sem espera. No subspace, janela de
15 s com os serviços que usam o motor parados e religados. O observium segue
na 0.5.15; os pacotes fase0.20 ficaram nos dois hosts para voltar.

**Terceiro achado (14/10 noite, sobre a fase0.21): `SET` com função
dessincronizava o protocolo.** No nó divergente, `SET @got = fence_side()`
(função que escreve) recebia OK e a instrução seguinte falhava com "Packet
sequence number wrong". O `SET` com função é avaliado pelo `myintro`, fora do
`Srv_sql_run`: a transação implícita abria, o OK já ficava montado
(`fleet_auto_pronta`), o agente recusava o writeset e a recusa acrescentava um
ERR depois do OK — duas respostas para uma instrução. Valia para qualquer
recusa desse caminho, inclusive conflito de certificação (1213). Agora a recusa
descarta a resposta montada (volta à marca e à sequência, como no `INSERT …
RETURNING`), e no nó divergente o `SET` com função é recusado com 1047 antes de
rodar a função. `SELECT 1` e consultas a variáveis, que não tocam dado,
continuam respondendo. Coberto em `test/fleet_divergente_check.sh`.


**Instalação (14/10, 22h55).** 0.5.16~fase0.22 em schip e subspace: a correção
do `SET` com função (uma resposta só). Mesmo procedimento da fase0.21; janela
de 15 s no subspace. Os pacotes fase0.21 ficaram nos dois hosts para voltar.

**Observium (14/10, 23h04).** Também na fase0.22, vindo da 0.5.15 (pula
tudo desde 29/09: log de refazer, commit agrupado, escritores paralelos,
leitura sem espera). Janela de 49 s entre ciclos do poller, com backup a frio
dos dados antes. Mesmas contagens antes e depois; poller manual e o ciclo
agendado (29 devices) sem erro de banco. Os três hosts na mesma versão.

**Fleet nas três portas (15/10).** A replicação era só da porta MySQL. Pelas
portas PostgreSQL e MSSQL a escrita em autocommit e a DDL gravavam só no nó
de origem e respondiam OK, e o COMMIT explícito do PostgreSQL era recusado
("commit implícito com escrita ainda não replica"). Medido num cluster de 3
nós: INSERT, UPDATE e CREATE TABLE pelo PG ou pelo MSSQL ficavam só no nó 0,
sem nenhum nó acusar divergência. A proteção da primeira revisão
(`Tdb_exige_transacao`) não pegava porque, fora de uma transação do
servidor, o motor abre a dele por instrução (`sql_begin_atomic`) e confirma
localmente.

- *Motor.* Com `Tdb_exige_transacao` (worker com Fleet), `sql_begin_atomic`
  recusa: escrita sem a transação do servidor vira erro ("escrita fora de
  transacao replicada"), nunca gravação local calada.
- *Um caminho só.* O bloco do `Srv_sql_run` que manda a DDL ao agente e põe a
  escrita em autocommit numa transação do servidor passou a valer nos três
  dialetos; só o commit implícito antes da DDL e o `autocommit = 0` seguem do
  MySQL. `Srv_ddl_tipo` classifica a DDL pelo verbo (temporária e conta/banco
  ficam fora da ordem total).
- *Resposta retida* (autocommit e DDL) e *COMMIT estacionado* são os mesmos
  mecanismos da porta MySQL. O que muda por protocolo é só o fim da rodada:
  `Srv_wire.retida_fim` — o PostgreSQL manda o ReadyForQuery que a mensagem
  'Q' ficou devendo; o MySQL e o TDS fecham na própria resposta. No meio de um
  lote (`lote_segue`, marcado pelas três portas) a decisão é esperada ali,
  como já era no MySQL. O COMMIT do PG (`Pg_meta_sessao`, inclusive pelo
  protocolo estendido), o fim do bloco implícito de uma mensagem com várias
  instruções e o COMMIT do gerenciador de transações do TDS estacionam e
  são reapresentados com a decisão.
- *Lote do MSSQL retomável.* Ganhou `lote_feitas`, como o MySQL e o PG:
  estacionar no meio dele reexecutava as instruções anteriores.
- *DDL no dialeto de origem.* A entrada leva o dialeto; a conexão sintética do
  agente usa a emissão do MySQL (descartada) com a leitura do dialeto dela.
- *COPY FROM stdin.* Linha a linha em autocommit, cada linha reteria uma
  resposta no meio do CopyData. Com Fleet, as linhas vão numa transação do
  servidor confirmada pelo cluster a cada ~512 KB estimados (registro da
  tabela + linha) e no fim do COPY, esperando a decisão ali
  (`Srv_trans_end_sinc`). O que já entrou fica, como no COPY sem Fleet.
- *Commit implícito do MySQL.* Antes da DDL e no `SET autocommit = 1` era
  recusado no Fleet; agora é decidido pelo cluster ali mesmo
  (`Srv_trans_end_sinc`).

Teste: `test/fleet_dialetos_check.sh` (cliente TDS em `test/tds_sql.c`). Na
fase0.22 falha em 10 checagens — entre elas a linha de uma transação
desfeita com ROLLBACK que ficava gravada no nó 0. Fora do Fleet, achado de
passagem: o motor não tem tabela temporária em nenhuma porta (`CREATE
TEMPORARY TABLE` e `#t` do T-SQL dão erro de sintaxe).

**DDL de banco: CREATE/DROP DATABASE replicam (15/10).** Ficavam só no nó de
origem (o Galera replica). Agora entram na ordem total como a DDL de tabela,
com a opção `FLEET_DDL_BANCO`: a entrada leva o banco ALVO (que pode não
existir) e o agente de cada nó — o de origem inclusive — executa pelo mesmo
tratador da porta (`Srv_db_ddl`), sem handle de banco; o handle dele em
cache cai (`Fleet_banco_fecha`). As checagens (sintaxe, privilégio, existe,
`IF [NOT] EXISTS`) continuam na origem, antes de ir ao cluster. Vale nas três
portas: o PostgreSQL passou a tratar `CREATE/DROP DATABASE` (antes nem
chegava ao tratador), e o nome aceita aspas e colchetes.

- *DROP com o banco em uso.* Conexão com o banco aberto segura a trava
  compartilhada dele, e o DROP falhava no nó remoto — divergência. Como no
  Galera, quem atrapalha a DDL em ordem total sai: o agente pede aos workers
  do nó (`Srv_fleet_solta_pede`: nome e geração na memória compartilhada,
  `eventfd` de cada worker) que soltem o banco; o worker desfaz a transação
  aberta nele (o próximo comando recebe 1213), tira o handle da conexão e
  ninguém reabre o banco enquanto o pedido vale (`Srv_opendb` recusa). O
  agente não para o consenso esperando: devolve "tentar de novo" até todos
  atenderem; prazo de 30 s.
- *Achados de passagem.* O COMMIT da porta MySQL só ouvia o "desfeita pelo
  cluster" com banco aberto (agora também sem); a etiqueta do PostgreSQL para
  DDL era só o verbo ("CREATE") e agora leva o objeto, como lá ("CREATE
  TABLE", "DROP DATABASE", "TRUNCATE TABLE").

Coberto em `test/fleet_dialetos_check.sh`: CREATE e DROP pelas três portas, e
o DROP com conexão ociosa no banco num nó e transação aberta nele em outro.

**Regressão? A/B pkg22 × atual e medição por etapa (15/10, schip + subspace).**
`scripts/fleet_ab.sh` (A/B alternado, semente antes de cada ponto, `PAUSA_S`
no durável; CSV em `docs/fleet-ab-pkg22-pkg25-2026-10-15.csv`). pkg22 = os
melhores números registrados (ainda com o v1); pkg25 = código atual
(fase0.23 de teste: revisões, três portas, DDL de banco, medição por etapa).
Média de 2 rodadas, distribuído, 32 threads:

| ponto | pkg22 | pkg25 | |
|---|---:|---:|---:|
| relaxado write_only | 17.008 | 16.841 | −1,0% |
| relaxado read_write | 5.994 | 5.885 | −1,8% |
| relaxado read_only | 12.054 | 12.044 | −0,1% |
| durável write_only | 13.813 | 13.623 | −1,4% |
| durável read_write | 5.419 | 5.324 | −1,8% |

Perda pequena e na mesma direção nos pontos com escrita — compatível com a
leitura sem espera (−2,6% medidos quando foi mantida). O MESMO pkg22 hoje deu
write_only 17,0 mil (19,3 mil no registro de 14/10) e read_only 12,0 mil (9,3
mil): números de dias diferentes medem a máquina, não o código.

*Medição por etapa* (`fleet: etapas` no log do agente com SIGUSR2; relógio
monotônico do nó de origem; ver `fleet.h`). Média em µs, relaxado read_write
(o durável é parecido):

| nó | montagem | ida | ordem | maioria | certificação | volta | retomada | total |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| a (líder, subspace) | 2,7 | 95 | 11 | 128 | 30 | 41 | 12 | 321 |
| b (subspace) | 2,3 | 52 | 200 | 88 | 6 | 26 | 9 | 385 |
| c (schip) | 3,7 | 38 | 451 | 100 | 11 | 13 | 7 | 625 |

- *ida + volta* (worker↔agente) pesam no líder: ~136 µs de 321. Não é o pipe
  (16 µs no cluster local ocioso): é FILA — o agente é uma linha só e também
  aplica os writesets dos outros nós; o worker atende várias conexões antes
  de ler a decisão. Levar o Fleet para a libschip não tira essa fila.
- *ordem* em c é a rede até o líder no outro host; em b, o líder no mesmo
  host mas com o agente dele ocupado.
- *maioria* (~90-130 µs) também espera agente ocupado (o do seguidor confirma
  o lote entre uma aplicação e outra).
- Escala: em read_write a transação média dura ~5,4 ms (32 threads / 5,9 mil
  TPS) e o commit replicado ~0,3-0,7 ms — mesmo zerado, o ganho seria ≤ ~10%;
  o resto é o motor SQL. Em write_only (~1,9 ms por transação) o commit pesa
  mais. A alavanca no Fleet: tirar a APLICAÇÃO do laço do agente (thread
  própria), deixando o laço só com rede, ordem e decisão.

**Aplicação em thread própria do agente (15/10).** O laço do agente fazia
tudo — rede, lote, maioria, certificação, respostas e a APLICAÇÃO dos
writesets dos outros nós — e, aplicando, não lia pedidos nem confirmava
lotes (a "ida" e a "maioria" da medição por etapa eram fila). Agora o laço
entrega cada posição certificada, em ordem, a um anel indexado pela posição
(cópia da entrada; o writeset só é liberado depois de devolvido) e uma thread
(`Fleet_aplicador`) faz o trabalho no banco — grupos, DDL, reexecução, BF,
pedido de fsync —, marcando o resultado na cópia; o laço colhe pelo
`eventfd`, publica `aplicada` e responde. O laço continua o único dono do
estado do agente; os handles de banco (`Fleet_banco`) passaram a ser só da
thread. Divergência volta pela fila (`Fleet_ap_div`).

A/B pkg25 (antes) × pkg26 (thread), mesmo dia, 2 rodadas alternadas
(`docs/fleet-ab-pkg25-pkg26-2026-10-15.csv`):

| ponto | pkg25 | pkg26 | |
|---|---:|---:|---:|
| relaxado write_only | 16.922 | 17.194 | +1,6% |
| relaxado read_write | 5.902 | 5.954 | +0,9% |
| relaxado read_only | 11.946 | 11.995 | +0,4% |
| durável write_only | 13.748 | 14.441 | +5,0% |
| durável read_write | 5.339 | 5.495 | +2,9% |

Commit replicado (relaxado read_write, média por nó): a 287-320 → 240-255
µs, b 388-398 → 291-316, c 606-618 → 476-482 (≈ −20%); a ida ao agente no
líder caiu de 74-95 para 46-57 µs, a maioria de 128 para 97, a ordem nos
seguidores de ~200 para ~135 (b). A "volta" (~41 µs no líder) não mudou: é a
fila do LADO DO WORKER (várias conexões antes de ler a decisão) — a próxima
alavanca. O TPS sobe menos que a latência porque em read_write o motor SQL
domina; no durável write_only, onde o commit pesa mais, +5%.

**A "volta" do worker (15/10).** Duas mudanças: (1) o agente incrementa um
contador por worker na memória compartilhada depois de escrever cada decisão
(`Fleet_avisos`); entre um evento de cliente e outro o worker o confere —
uma leitura de memória — e lê as decisões na hora, em vez de esperar o lote
de eventos do epoll; (2) o COMMIT estacionado já decidido é retomado ali
mesmo (`Srv_retoma_prontas`, o laço que antes só rodava no fim do lote). Só
(1) não adiantava: a espera mudava da "volta" para a "retomada" (pkg27: volta
45 → 37 µs, retomada 12 → 21).

A/B pkg26 × pkg28, 2 rodadas (`docs/fleet-ab-pkg26-pkg28-2026-10-15.csv`): TPS
igual dentro do ruído (−0,3% a +0,8%). No líder, read_write: volta 37,7 →
29,5 µs, commit ~220 → ~210 µs; write_only sem mudança (volta já 14-15 µs).
O resto da volta é o worker executando a instrução de OUTRA conexão — o piso
com várias conexões por worker. Com o commit replicado em ~0,2 ms numa
transação de ~5 ms, o Fleet deixou de ser o limite: o que falta para os 2× em
read_write é CPU do motor SQL por instrução.

**Partição de rede (16/10).** Os testes de falha só matavam processo. Agora o
agente aceita, só para teste, um arquivo de controle (`SCHIPMY_FLEET_FALHAS`:
`corta <nó> ...`) que faz sumir os quadros de e para os pares cortados — sem
root nem firewall, local ou no cluster de teste. `test/fleet_particao_check.sh`:
três nós com carga nos três; líder isolado (t=3-9), seguidor isolado
(15-21), partição parcial — 0 e 1 sem se ver, 2 vendo os dois (27-33); a rede
volta depois de cada um. Invariantes: o lado minoritário não confirma
enquanto isolado; a maioria segue; no fim os três idênticos, soma conservada,
toda nota confirmada nos três, nenhum nó divergente. Achou TRÊS defeitos de
consenso, nenhum de dado (o lado minoritário nunca confirmou nada):

1. *Partição parcial parava o cluster inteiro* (2 em 6 rodadas sem nenhuma
   confirmação nos 6 s e até 5 s depois). O nó que perdeu só o líder subia o
   termo a cada prazo; o termo vazava pelo nó do meio e derrubava o líder
   vivo. Correção: **pré-votação** (Raft 9.6) — `P` pergunta se venceria, com o
   termo PROPOSTO, sem ninguém mudar de termo; só com maioria de `p` a
   candidatura acontece (`Fleet_elege`). Quem ouviu o líder há pouco nega.
2. *Writeset perdido com o mesmo líder esperava para sempre.* O pendente da
   origem só era reenviado na troca de líder; com a pré-votação o líder não
   muda, e o writeset perdido na partição (ou num buffer de conexão que caiu e
   voltou) deixava a transação esperando e segurando travas — o nó parava de
   confirmar depois que a rede voltava. Correção: **reenvio por tempo**
   (`Fleet_out_tempo`: pendente sem aparecer no log local há 1 s volta ao
   líder atual) com **deduplicação incremental** no líder (`Fleet_dup_poe`;
   antes a tabela só era montada na posse, e um reenvio com o original ainda
   na fila seria aplicado duas vezes).
3. *Dois nós sem líder se negavam o pré-voto para sempre.* "Líder vivo" era
   medido pelo prazo de eleição, que a própria pré-votação reinicia. Correção:
   `lider_ouvido` (só quadro do líder) decide; `lider_visto` segue como prazo.

Depois: 8/8 rodadas limpas, queda e volta do líder e do seguidor passando.
`make fleetprotocheck` ganhou pré-votação, voto com líder vivo e reenvio
duplicado no líder.

**Estado do cluster por SQL (16/10).** O agente publica a cada ~100 ms um
retrato na memória compartilhada (`Fleet_situacao`, lido sem trava por
contador de geração); os workers respondem em `SHOW [GLOBAL] STATUS LIKE
'fleet%'` (porta MySQL, como o `wsrep_*` do Galera) e em `SHOW fleet_status`
(porta PostgreSQL, que não tem SHOW STATUS):

| variável | |
|---|---|
| `fleet_ativo` | ON/OFF |
| `fleet_pronto` | ON só com quórum, líder conhecido, sem divergência, sem doar cópia e sem estar alcançando o cluster — o que um balanceador olha (`wsrep_ready` + "Synced") |
| `fleet_no`, `fleet_membros`, `fleet_lider`, `fleet_papel` | lider / seguidor / candidato / sem_lider |
| `fleet_quorum`, `fleet_vivos`, `fleet_vivos_lista` | visto deste nó (par vivo = quadro há menos de 1,5 s) |
| `fleet_termo`, `fleet_recebida`, `fleet_entregue`, `fleet_certificada`, `fleet_aplicada` | posições do log |
| `fleet_atraso_aplicacao` | entregue − aplicada |
| `fleet_pendentes` | writesets deste nó sem decisão |
| `fleet_conflitos`, `fleet_eleicoes` | contadores desde a partida |
| `fleet_divergente` | posição que não aplicou (0 = nada) |
| `fleet_abstem` | voto perdido, não vota até seguir um líder |
| `fleet_alcancando` | ON depois de voltar (estado, cópia) ou de doar, até chegar a 2.000 posições do commit que o líder corrente anunciou (no máximo 60 s) |
| `fleet_montando` | transações fragmentadas a meio caminho neste nó |
| `fleet_doando`, `fleet_copias` | posição da cópia que este nó está doando (0 = nenhuma); cópias doadas desde a partida |
| `fleet_commit_medio_us` | média do commit replicado desde o último SIGUSR2 |
| `fleet_retrato_ms` | idade do retrato (agente parado = número crescendo) |
| `fleet_no_<i>_aplicada` | só no líder: onde cada nó está |

*CheckQuorum* (Raft): líder que passa um prazo de eleição sem ouvir a
maioria renuncia (`Fleet_quorum_confere`). Isolado ele já não confirmava,
mas seguia se dizendo líder; agora aparece `sem_lider` e, com a
pré-votação, não sobe o termo. Coberto em `test/fleet_particao_check.sh` (o
isolado se diz fora e renuncia; a maioria pronta com o mesmo líder; depois
da volta os três prontos, mesmo líder e termo) e em
`test/fleet_dialetos_check.sh` (`SHOW fleet_status` pelo PostgreSQL).

**Volta por cópia, automática (16/10).** O nó que caiu (posição
desconhecida), divergiu ou ficou atrás do log que o líder guarda volta
sozinho, sem parar ninguém (`src/fleet_copia.inc`):

- *Quando.* Na partida, antes de abrir portas e bancos (`Fleet_entrada`, no
  supervisor): marca de membro sem `fleet.estado` (queda) ou marca
  `fleet.copia`. A marca é gravada pelo agente quando o nó diverge ou quando o
  líder avisa que já descartou o que ele pede (`'X'`); o agente sai com
  `FLEET_SAIDA_COPIA` e o supervisor se reexecuta (`execv`, os mesmos
  argumentos e ambiente — não depende do systemd). Qualquer saída do agente
  com o pool no ar faz o mesmo: sem agente nada replica. Com
  `SCHIPMY_FLEET_COPIA_AUTO=0` o divergente fica fora de serviço (como antes)
  até alguém reiniciá-lo; a marca já está lá e a volta é por cópia.
- *Doador.* O entrante sonda os pares e escolhe um pronto — seguidor antes do
  líder, o mais adiantado; `SCHIPMY_FLEET_DOADOR=<nó>` força um (o
  `wsrep_sst_donor`). O doador continua membro do consenso o tempo todo
  (recebe e confirma log, vota, pode ser o líder); para só o dado:
  barreira para transação nova (estaciona como numa trava, prazo de sempre),
  espera as abertas terminarem — inclusive as que esperam a decisão do
  cluster, que segue — até 30 s, senão recusa; congela a certificação na
  posição P e esvazia a aplicação até ela; grava o estado de P (o de uma
  parada limpa, sem cauda) e manda os bancos. Leitura segue (vê P). Fim:
  certificação e transações voltam, e ele alcança pelo próprio log. Enquanto
  doa: fora do controle de fluxo do líder (a marca vai no `'A'`; o Galera
  faz o mesmo com o "Donor/Desynced"), `fleet_pronto=OFF`, e o líder guarda o
  log a partir de P (`'S'`) até 2 min depois do fim.
- *Transporte.* A própria rede do Fleet (TLS, pares com pin): nada a
  configurar, nada em claro. Pedaços de até 1 MiB, janela de 16 MiB
  confirmada pelo entrante, trechos esparsos continuam esparsos
  (`SEEK_DATA`/`SEEK_HOLE`). Silêncio de 15 s ou conexão caída: os dois
  desistem e o entrante tenta de novo (com outro doador, se houver). Espaço
  livre é conferido antes.
- *O que vai.* Os diretórios de topo da raiz que são bancos (têm `sets/`),
  inteiros — banco vazio inclusive —, menos os arquivos de vida do motor em
  `sets/` (log de refazer, `.locks`, `.trans`, `.lck`, `.rlk`), que ele
  recria ao abrir; com os dados parados em P, o log de refazer não tem nada
  que os arquivos já não tenham. O resto da raiz (certificados, logs) fica.
- *Troca.* Recebe em `<raiz>/.fleet-copia`; no fim, os bancos antigos vão
  para `<raiz>/.fleet-anterior` (uma geração, para diagnóstico — pode ser
  apagada), os novos entram e o `fleet.estado` entra por último; a marca só
  sai depois. Queda no meio repete a cópia inteira. O `fleet.voto` é do nó e
  fica.

Um detalhe que o teste mostrou: a fila do transporte (64 MiB por par) guarda
os lotes de um nó parado e os entrega na volta — atraso pequeno se resolve
sem cópia, mesmo com o líder já tendo descartado o log. O aviso de fila
cheia, antes um por lote, passou a um por segundo com a conta.

Testes: `test/fleet_copia_check.sh` — `CASO=queda` (kill -9 no líder com
carga; ele volta sozinho enquanto a carga segue nos outros dois),
`QUEDA=2 DOADOR=0` (o líder doando), `CASO=atraso` (`SCHIPMY_FLEET_RETEM`
pequeno e writesets de 8 KB para passar da fila: o líder avisa, o nó
reinicia e recebe cópia). Nos três: cluster confirmando durante a cópia, os
três idênticos, soma conservada, nenhuma nota confirmada faltando, banco
vazio copiado, `fleet_pronto=ON` no que voltou. `fleet_divergente_check.sh`
cobre as duas formas (manual com a marca, e reinício na hora);
`fleet_falha_check.sh VOLTA=1` volta por cópia em vez da cópia à mão.
Locais, cópias de 2 a 5 s, com 4.700 a 7.400 transações confirmadas pelo
cluster durante cada uma.

No cluster de teste (pkg29–31 em `/opt/fleet-fase0`, nada instalado;
sysbench `write_only` 16 threads só em a e b por 120 s; kill -9 em c aos 15 s,
c sobe de novo aos 25 s com os dados velhos): c pediu cópia a b, 69 arquivos e
173 MB pela rede do Fleet em 2,8 s, voltou com `fleet_pronto=ON` e as oito
tabelas iguais nos três (`fleet_compara.sh`). O TPS por segundo mostrou dois
defeitos, corrigidos:

- *Quem alcança segurava o cluster.* Ao fim da cópia, o doador (≈45 mil
  posições atrás) e o que voltou entravam de novo no controle de fluxo, e o
  líder parava até cada um chegar a 2.000 posições: 801 e 666 TPS. Agora o nó
  que alcança — depois de doar ou ao voltar pelo estado — fica fora do
  controle de fluxo até chegar a `FLEET_FC` de um índice de commit mais novo
  que o do começo, no máximo 60 s (`Fleet_fora_do_fluxo`, a marca no `'A'`).
- *Conexão contava como sinal de vida.* `Fleet_par_evento` marcava o par vivo
  ao conectar; o entrante conecta só para se copiar, e o líder o contava vivo
  com a aplicação de antes da queda — 250 mil posições atrás —, parando o
  cluster por 1,5 s (0 TPS). Agora só quadro de agente conta.

Depois das duas: 15.803 TPS de média nos 120 s (pkg29: 15.495), mínimo de
9.663 TPS durante a cópia (os clientes do doador esperando ~3 s) e nenhum
segundo em zero, fora a detecção do nó morto (1,5 s), que já existia.


**Teste longo com aplicação real (16/10; em 17/10 no pkg36, uma falha a cada 20 min).** `scripts/fleet_longo.sh`
(com `fleet_longo_carga.py` e `fleet_longo_confere.py`), no subspace, sobre o
cluster de teste (`fleet_no.sh` ganhou `FLEET_PG` e `FLEET_FALHAS`; pkg31,
nada instalado, tudo em `/opt/fleet-fase0/soak`):

- um Zabbix 7.4 de teste (o binário do pacote, outra configuração: porta
  10061 só em 127.0.0.1, banco `zabbix` no nó a pela porta PG) monitorando o
  próprio subspace — descoberta, histórico, tendências, eventos, limpeza;
- um escritor com invariantes nos três nós (transferências entre 100 contas
  e uma nota por transação; cada OK do COMMIT registrado);
- sysbench `oltp_read_write` em ritmo baixo nos três nós;
- conferência a cada 10 min, com as cargas sintéticas paradas: estado do
  Fleet dos três, cada tabela de `sbtest`, `longo` e `zabbix` igual nos
  três (soma de MD5 por linha; no Zabbix, que segue gravando, até 6
  tentativas, e histórico/tendências só com mais de 10 min), soma dos
  saldos e toda nota confirmada presente nos três;
- uma falha a cada `FALHA_MIN` (padrão 2 h; 20 min desde 17/10), em rodízio:
  parada limpa de c, kill -9 em b, kill -9 no líder, partição do nó a (o do
  Zabbix) por 90 s, reinício total.

Resultado em `/opt/fleet-fase0/soak/longo.log` (uma linha por evento).

*Achado na instalação: transação acima de ~1 MiB.* O `server.sql` oficial do
Zabbix carrega os dados numa transação só (111 MB de alterações) e,
sem ela, ainda tem `INSERT`s de várias linhas de até 25 MB cada: o Fleet
recusa os dois (limite `FLEET_WS_MAX`, um quadro do transporte), limpo e
igual nos três nós, mas a instalação não passa pelo cluster. O Galera aceita
(`wsrep_max_ws_size` padrão de 2 GB). O teste longo foi provisionado como
semente: o esquema carregado num nó sem cluster (466 s, sem erro), copiado
para os três (`fleet-semente-zbx`). Na operação do Zabbix o limite também
pode morder (ligar um template grande a muitos hosts).

Dois defeitos fora do Fleet apareceram no caminho (registrados à parte): com
`-d mysql` (o padrão dos nós de teste), `CREATE TABLE banco.t` qualificado e
consultas ao `information_schema` sem banco escolhido falham com "Unknown
database 'mysql'"; e a porta PG trata `information_schema.x` como outro
banco ("banco qualificado ... difere do banco selecionado") — o Zabbix de
produção registra o mesmo erro na partida. Os dois foram corrigidos em 17/10
(`test/sem_banco_check.sh`): o `-d` que não é banco é ignorado, como no
MySQL, e instrução qualificada roda no banco que nomeia.

**Transação grande (16/10).** O limite era o de uma entrada do log (~1 MiB,
um quadro do transporte); o `server.sql` do Zabbix não instalava pelo
cluster. Agora o limite é de 1 GiB (`FLEET_TX_MAX`; o Galera tem 2 GB de
`wsrep_max_ws_size`), e o transporte não mudou:

- *Fragmentos.* Writeset acima de `FLEET_WS_MAX` sai do agente de origem em
  fragmentos (`FFR1`: transação, índice, total de fragmentos, tamanho
  inteiro, pedaço), cada um uma entrada comum do log com ticket próprio
  derivado da transação — a deduplicação do líder vale para cada um. Quadros
  seguem com até 1 MiB e os batimentos não esperam atrás de um quadro de
  100 MB (o que derrubaria líder por silêncio).
- *Janela na origem.* No máximo 16 fragmentos enviados e ainda não vistos no
  log local: todos de uma vez estouravam a fila do transporte (64 MiB). Sem
  progresso em 1 s, reenvia só os que faltam; na troca de líder a origem
  confere pelo próprio log o que já está lá (cada entrada guarda transação e
  índice do fragmento, mesmo depois de o pedaço ser solto) — sem isso a
  janela travava com os fragmentos que o líder novo descarta como repetidos.
- *Montagem determinística.* Cada nó junta os pedaços NA ORDEM DO LOG,
  durante a certificação, direto no lugar num buffer do tamanho total: o
  fragmento que completa é o mesmo em todos, e nele a transação é
  certificada e aplicada inteira (`Fleet_frag_junta`; o pedaço segue no log
  para quem pedir reenvio). Repetido é ignorado; incompleta além de
  `FLEET_JANELA` posições (origem que caiu no meio) sai pela posição — igual
  em todos. A transação recusada (1213) não deixa nada.
- *Persistência.* Montagem a meio caminho vai no `fleet.estado` (formato
  `FLT3`; o `FLT2` anterior continua lido): sem ela, o nó que volta perderia
  os pedaços já certificados e divergiria. Vale para a cópia também.
- *Memória.* Origem: o writeset no worker e no agente (os buffers voltam ao
  tamanho normal depois); cada nó: os pedaços no log até aplicados e o
  inteiro até aplicar. `fleet_montando` mostra quantas estão a meio caminho.
- *Otimista, como no Galera.* Uma transação que leva segundos para ir perde
  a certificação se a carga mexer nas mesmas linhas no meio-tempo.

Testes: `test/fleet_grande_check.sh` (com carga pequena contínua nos três:
100 MB num seguidor; `INSERT` de várias linhas de 5 MB em autocommit; kill
-9 no líder durante o envio de 120 MB — atravessa e chega inteira; parada
limpa com montagem a meio caminho, rede do nó cortada para ela não terminar
antes — gravada no estado e completada na volta; transação grande sobre
linhas quentes — 1213 e nada dela em nó nenhum; no fim os três idênticos,
soma conservada, nenhuma confirmação perdida). `make fleetprotocheck` ganhou
a montagem: fora de ordem, repetido, outra origem, estado, expiração,
pedaço inválido.

**O que o teste longo achou na primeira noite (16/10).** Com o Zabbix de
teste rodando, instalar o Zabbix original num segundo banco pelo cluster
(agora possível) e as falhas em rodízio:

- *Barreira de DDL global.* Cada DDL era barreira para TODOS os bancos:
  writeset montado antes dela levava 1213. As centenas de CREATE da
  instalação derrubaram 184 mil transações do Zabbix do outro banco. Uma
  transação do Fleet é de um banco só: a barreira passou a ser por banco,
  como uma chave da tabela de certificação (podada e gravada com ela). DDL
  que cita nome qualificado (`outro.t`, fora de strings) segue global, por
  segurança. `fleet_local_check.sh`: 150 CREATE noutro banco, nenhuma das
  inserções deste com 1213 (o binário anterior: 804).
- *Cliente PostgreSQL pendurado depois de um descarte.* Quando o laço
  descarta um pacote estacionado — impasse (1213, que o BF abort produz o
  tempo todo) ou prazo de trava vencido (1205) —, saía o erro e faltava o
  `ReadyForQuery` que a mensagem 'Q' deve; e com `trans_espera` ligado o
  próprio `Pg_send_ready` se calava. A libpq esperava para sempre, dona do
  que tinha aberto: três conexões do Zabbix por 2 h e meia, segurando
  travas e tabelas sujas (as conferências estouravam com 1205). Não é do
  Fleet — qualquer cliente PG com espera de trava vencida —, mas o BF o
  tornava frequente. Agora o descarte limpa as marcas de espera, manda o
  erro e fecha a rodada (`Srv_descarta_estacionado`, `Srv_wire.retida_fim`;
  a mensagem 'Q' estacionada registra o 'Z' que deve). `test/pg_descarte_check.sh`
  (sem Fleet, prazo de 2 s): o binário anterior não processava mais nada
  depois do 1205.
- *DDL qualificada sem banco corrente.* `CREATE TABLE b.t` sem `USE` dá 1046
  com o Fleet: a DDL replicada vai no banco corrente. Fora do Fleet funciona.
  Corrigido em 17/10 junto com a conexão sem banco corrente
  (`fleet_local_check.sh`: DDL e escrita qualificadas sem USE replicam).
- *Doador que não consegue doar.* Com o cluster parado pelo líder (as
  conexões penduradas acima seguravam a aplicação), as transações locais do
  único doador possível nunca terminavam, e ele recusou a cópia por 50 min
  (88 tentativas de 30 s); o nó morto só voltou quando o cluster andou.
  Consequência dos defeitos acima, mas mostra que o prazo de dreno do doador
  depende de o cluster estar andando.
- *Pronto antes de alcançar.* O nó que voltava pelo estado dizia
  `fleet_pronto=ON` logo ao adotar o líder, ainda atrás — às vezes atrás do
  que o líder guarda, e então reiniciava para receber cópia segundos depois
  (o teste de transação grande pegou: conferência no meio do reinício).
  Agora `fleet_pronto` só liga depois de alcançar o commit que o líder
  CORRENTE anunciou (o "Synced" do Galera; `fleet_alcancando`) — o mesmo
  critério que já o tirava do controle de fluxo, sem confiar no commit
  gravado no estado, que pode ser velho.

- *Desfazer quadrático na libschip (ligações pai-filho).* Com a instalação
  do Zabbix passando pelo cluster, os seguidores levaram mais de meia hora
  aplicando a transação de 111 MB — e o controle de fluxo parou o cluster
  inteiro esse tempo. `perf` na thread de aplicação: 99,7% em
  `Tdb_link_put`, no laço de `Tdb_linkundo_add` que procurava a imagem
  repetida percorrendo TODA a lista do desfazer (desde o último savepoint;
  a carga pela porta PG num nó só tinha savepoint por instrução e escapava;
  a aplicação é uma transação só). Índice de espalhamento sobre a lista
  (`dbschip.c`, interno, sem ABI). Instalação do Zabbix num cluster local:
  180 s e os outros dois aplicaram em 5 s.
- *Controle de fluxo x doador.* Com o cluster parado pelo controle de fluxo
  (um nó aplicando devagar), nenhum doador consegue esvaziar as transações
  locais (elas esperam o cluster) — um nó que caia nessa hora só volta
  depois que a aplicação lenta terminar. Pendente.

**Rastro por posição (diagnóstico, 17/10).** `SCHIPMY_FLEET_RASTRO=<diretório>`
(e `FLEET_RASTRO` no `fleet_no.sh`): agente e workers acrescentam a
`<diretório>/rastro.txt` uma linha por evento — hora (ms), pid, tipo e quatro
números, ticket sempre o 2º em hexa: certificação (R remota aceita, L própria
aceita, X conflito, D DDL), reexecução (P), grupo aplicado (A), cópia doada
congelada/fim (F/f), volta pelo estado (E); no worker, writeset enviado (W),
commit local aceito (K), outra decisão (N). Aberto pelo supervisor antes dos
forks; desligado custa um teste de ponteiro. Ligado no teste longo (pkg35),
para que uma divergência como a da nota perdida diga em que nó e passo a
transação sumiu. ~1 GB/dia por nó com a carga do teste longo.

**Reinício total: divergência e cluster que não voltava (17/10).** O teste
longo, com rastro ligado, divergiu de novo logo depois da falha "reinício
total" (os três param limpos em sequência e voltam): duas notas confirmadas
faltando num nó e a soma dos saldos errada NOS TRÊS (atualização perdida
num nó, espalhada pela imagem absoluta da linha). O rastro mostrou decisões
de certificação iguais em todos os nós, então o defeito não estava no
consenso. Reproduzido em `test/fleet_reinicio_check.sh`, que achou dois:

- *Conexão fechando com COMMIT sem decisão.* `Srv_wconn_free` tirava a
  conexão da lista e só então esperava a decisão — que só é entregue a
  conexões da lista: 60 s de espera inútil com o worker inteiro preso,
  depois o desfazer de uma transação que o cluster podia ter aceito (a
  origem ficava sem ela). Na parada, o supervisor manda SIGKILL ao worker
  bem antes dos 60 s, e o desfazer morre junto: a escrita sem confirmação
  fica nos arquivos (o motor não desfaz transação de processo morto). Na
  volta o agente aplicava a transação aceita e esbarrava na linha que já
  estava lá (chave duplicada, nó DIVERGENTE). Agora a decisão é resolvida
  com a conexão ainda na lista, sem espera: o worker pede ao agente que
  esqueça o pendente (`Fleet_abandona`); o laço do agente é um só — ou o
  ticket ainda não foi certificado (sai da lista e, se aceito, o agente o
  aplica como entrada própria sem worker; a resposta é `FLEET_ABANDONADA`,
  e o worker desfaz), ou já foi (a decisão chegou antes; aceita, o worker
  confirma). Milissegundos.
- *Log perdido na parada.* O estado da parada limpa só levava a cauda além
  do aplicado: quem voltava líder tinha o log começando depois da própria
  posição, e quem tinha parado antes (o reinício é em sequência) precisava
  de cópia. Dois assim, e o único nó pronto sozinho não tinha maioria para
  doar — o cluster não voltava. Agora o estado (`FLT4`) leva também o
  histórico já aplicado que está em memória (até `FLEET_RETEM_SEG`), e o
  líder reenvia o trecho a quem ficou atrás (o IST do Galera). `FLT2` e
  `FLT3` continuam sendo lidos.

`fleet_reinicio_check.sh` (três reinícios totais com carga): antes, o
primeiro já deixava um nó DIVERGENTE e o cluster sem voltar; agora os três
voltam em ~16 s cada, idênticos, soma conservada, toda nota confirmada nos
três.

**Teste longo no pkg36 (17/10).** O cluster de teste foi refeito com as
correções acima, com o rastro ligado e uma falha a cada 20 min. O ciclo
inteiro passou limpo: parada limpa de c, `kill -9` em b, `kill -9` no líder,
partição do nó a por 90 s e reinício total. Foram 15 conferências seguidas sem
divergência, com 17 a 21 mil notas novas conferidas em cada uma, 217 tabelas
iguais nos três e soma conservada. Depois de cada falha, os três ficaram
prontos em 5 s. O log do Zabbix de teste tem 82 linhas de erro de banco, e
todas são quedas de conexão nos instantes das falhas: 51 "database is down",
30 "server closed the connection" e 1 rollback. Ele se reconectou sozinho em
todas.

A divergência de 16/10, às 20:08 (pkg32), foi dada como explicada. Uma nota
confirmada pelo nó c faltava no b quando c terminou de doar a cópia. A causa
são os dois defeitos acima: o fechamento com decisão pendente, em que o
SIGKILL deixava escrita sem commit, e o COMMIT aceito descartado pelo prazo de
trava. Isso não reproduziu mais, e a evidência foi apagada.

## Desempenho Fleet/Galera — 17/10/2026

Medição SQL com sysbench 1.0.20 e prepared statements, em instâncias isoladas
nos hosts `subspace` e `schip`. Três nós por motor: a/b no i7-9700, com três
CPUs cada, e c no i7-6700, com seis CPUs lógicas; gerador nas duas CPUs
restantes de subspace. MariaDB 11.8.6/Galera 4.23, InnoDB com buffer de 4 GiB,
redo de 1 GiB, sem binlog e isolamento READ COMMITTED. Fleet com 32 workers
por nó. Os hosts também atendem produção: os resultados descrevem este
ambiente, não a capacidade máxima dos motores.

Oito tabelas de 100 mil linhas, IDs explícitos de 1 a 100000 (`--auto-inc=off`),
conteúdo inicial idêntico nos dois motores. Leituras e escritas usam a
distribuição padrão do sysbench, inclusive suas chaves mais disputadas.
Cada ponto tem 5 s de aquecimento e 20 s medidos, alternando a ordem dos
motores. No perfil durável há 90 s de repouso antes de cada ponto devido à
variação de sincronização dos SSDs. Escrita e carga mista distribuídas com
32 clientes têm três repetições; os demais pontos têm uma.

Perfis: relaxado = Fleet `SCHIPMY_SYNC_ON_COMMIT=0` e MariaDB
`innodb_flush_log_at_trx_commit=2`; durável = valores 1 nos dois. São as
configurações nativas medidas, não uma demonstração de garantias idênticas
em falhas. CPU é a soma de utime/stime dos processos dos três nós em
`/proc/PID/stat`, por transação concluída, conferida contra os cgroups.

A matriz principal tem 72 pontos. Foram conferidos os estados dos três nós
antes/depois de cada ponto, contagens, faixa/soma dos IDs e SHA-256 do
conteúdo ordenado de cada tabela nos três nós. Todas as verificações
passaram. A preparação inicial com auto-incremento foi descartada: os IDs
do Galera eram esparsos e a carga não preservava o número de linhas.
Somente `results-explicit` e seus CSVs derivados são resultados válidos.

Os scripts reproduzíveis ficam em `scripts/fleet_galera_bench.py`,
`scripts/fleet_bench_host.py`, `scripts/fleet_bench_profile.py` e
`scripts/fleet_bench_summary.py`. Dados brutos, auditoria e perfis desta
execução ficam em `build/fleet-bench/20261017-auto/`; nos hosts, em
`/opt/fleet-fase0/bench-20261017-auto`. A matriz usa seis aplicadores Galera
por nó. Uma rodada adicional com 32 aplicadores mede separadamente o efeito
do controle de fluxo observado na escrita durável.

Resultados da matriz principal, mediana de três repetições, 32 clientes
distribuídos; TPS são transações completas, não statements:

| Perfil / carga | Fleet TPS | Galera TPS (6 aplicadores) | Fleet/Galera |
|---|---:|---:|---:|
| Relaxado / escrita | 19499 | 11855 | 1,64 |
| Relaxado / mista | 5547 | 4217 | 1,32 |
| Durável / escrita | 14340 | 4689 | 3,06 |
| Durável / mista | 5213 | 3985 | 1,31 |

Na escrita durável o Galera com seis aplicadores ficou cerca de 58% do
intervalo em controle de fluxo. O fator 3,06 não deve ser apresentado como
vantagem geral: a referência com 32 aplicadores aparece separadamente abaixo.
Na rodada adicional, também com três repetições, mesmos limites de CPU,
dados e opções duráveis, o Galera com **32 aplicadores por nó** atingiu:

| Carga distribuída / 32 clientes | Fleet TPS (matriz) | Galera TPS (rodada adicional) | Fleet/Galera | p95 Fleet/Galera, ms | CPU Fleet/Galera, ms/transação |
|---|---:|---:|---:|---:|---:|
| Escrita durável | 14340 | 9704 | 1,48 | 3,07 / 5,77 | 0,446 / 0,738 |
| Mista durável | 5213 | 4029 | 1,29 | 10,27 / 11,24 | 1,248 / 1,914 |

As faixas do Galera foram 9581–9828 TPS na escrita e 4002–4080 na mista.
Essa rodada foi posterior à matriz, não um novo conjunto de pares alternados;
ela mostra que ajustar os aplicadores praticamente dobra a referência de
escrita. Não foi medido Galera com 32 aplicadores no perfil relaxado. Todas
as seis medições adicionais passaram na conferência de estados e a rodada
terminou com IDs, contagens e conteúdo iguais nos três nós. Frente a essa
referência ajustada, Fleet consumiu cerca de 40% menos CPU por transação de
escrita e 35% menos na mista. Os arquivos `durable-comparison.csv` e
`supplement/galera-appliers32/audit.json` registram essa comparação.
No nó a, o tempo de controle de fluxo do Galera caiu de aproximadamente
11,6 s por ponto de 20 s para 0,26–0,47 s com 32 aplicadores.

No relaxado, Fleet gastou 0,353/1,144 ms de CPU por transação de escrita/mista,
contra 0,681/1,868 ms do Galera. A escrita durável distribuída com **oito**
clientes foi desfavorável: Fleet 2879 TPS, Galera 4073 TPS; p95 de
4,18/2,61 ms, respectivamente. Esse ponto teve uma repetição por motor.
Na rodada posterior com perf, o Fleet com oito clientes atingiu 5548 TPS e
p95 de 3,36 ms. Essa rodada não é um par comparável ao Galera e não substitui
a matriz; revela variação suficiente para exigir novas repetições antes de
atribuir a perda ao protocolo. Investigar o estado dos SSDs e as esperas de
sincronização é parte dessa reprodução.

Leituras distribuídas com 32 clientes: point-select 234155/184059 consultas/s
e read-only 9357/6870 transações/s (Fleet/Galera). O gerador consumiu cerca de
95% das suas duas CPUs no point-select do Fleet: não é uma medição do teto
do servidor. Esses pontos também têm uma repetição.

Perf foi coletado em rodadas separadas da matriz, 99 Hz, pilhas DWARF,
sem amostras perdidas nos relatórios. Os perfis não medem o caminho C direto.
Prioridades para a próxima fase, ainda sem alterar o motor:

1. Instrumentar o tempo entre a decisão Fleet e o fim do commit durável,
   incluindo espera de redo, sincronização e tamanho dos grupos. Com oito
   clientes, a média das etapas até retomar após a certificação foi 0,119 ms
   no nó a; com 32, 0,422 ms. Esse contador termina **antes** do commit local
   e não explica sozinho a latência SQL. Já existem aplicação em grupos e
   sincronização agrupada em `Fleet_aplica_grupo`/`Fleet_sinc_pede`.
2. Evitar reconstruir e analisar SQL a cada execução preparada. Em
   `src/mystmt.c`, `My_stmt_bind` expande parâmetros para texto e chama
   novamente `exec`; o buffer é reutilizado, mas não há plano compilado
   reutilizado nesse caminho. Medir um cache de planos com invalidação DDL.
3. Medir coleta de chaves, emissão de linhas e alocações. No perfil relaxado
   misto de a/b, `Tkey_gather` tem 5,57% de CPU própria; `sql_exec_select`
   aparece com 21,46% inclusivos. Percentuais inclusivos sobrepõem seus
   descendentes. TLS/crypto somam aproximadamente 3% próprios nesse perfil,
   portanto não são a primeira prioridade.

O próximo ciclo deve repetir os pontos afetados e as verificações de dados,
além das suítes Fleet pertinentes. Reduzir sincronizações exige preservar
as garantias de confirmação e testar falhas, não apenas aumentar TPS.

Ao encerrar, as seis instâncias do comparativo ficaram paradas, os serviços
de produção permaneceram ativos e o teste longo foi restaurado. A última
conferência foi OK: 217 tabelas iguais, soma 100000, três nós prontos na
posição 969214 e Zabbix gravando novamente. O helper de restauração verifica
os nós antes de reativar as cargas; `fleet_longo.sh iniciar` sozinho só
inicia as cargas.

## Investigação da espera durável — 17/10/2026

O primeiro experimento troca somente a espera por commits anteriores em
`Srv_dur_fim`: o controle consulta a marca e faz `usleep(20)`; a variante
usa uma palavra de evento compartilhada e `FUTEX_WAIT`/`FUTEX_WAKE`.
A condição para responder continua sendo a conclusão da sincronização e
a ausência de commits anteriores pendentes. Não reduz nem adia o requisito
de durabilidade. O caminho anterior continua sendo o padrão;
`SCHIPMY_DUR_FUTEX=1` ativa o experimento.

`SCHIPMY_DUR_PERFIL=1` acrescenta contadores opcionais no caminho síncrono:
`sync_sinc` mede `Srv_dur_desce`, incluindo o sincronizador compartilhado;
`ordem_sinc` mede a espera pelos outros workers em `Srv_dur_fim`.
O retrato do worker por SIGUSR2 imprime e zera contagem, tempo acumulado,
máximo e quantidade de commits que precisaram esperar. Não inclui a fila
da thread de commit assíncrono nem todo o tempo de execução SQL.
Esses contadores ficam desligados por padrão.

O roteiro `scripts/fleet_bench_dur_order.py` compara os dois caminhos com o
mesmo binário e bibliotecas empacotados, 8/32 clientes distribuídos e três
pares por concorrência, alternando a ordem. Mantém 90 s de repouso, 5 s de
aquecimento e 20 s de medição. Os contadores são zerados depois do aquecimento
e lidos depois da coleta de CPU; os dois caminhos usam a instrumentação.
`scripts/fleet_bench_dur_summary.py` audita os 12 pontos, os estados dos nós,
CPU por processo/cgroup, conteúdo, contagens/IDs e os diagnósticos de cada
worker antes de gerar o resumo.
O Galera de teste fica parado neste A/B; os nós do teste longo Fleet ficam
ociosos, com suas cargas pausadas. Na matriz anterior os dois motores de
teste permaneciam ativos e eram medidos alternadamente. Portanto os valores
absolutos desta rodada não substituem a comparação anterior com Galera;
a comparação controlada aqui é entre polling e futex.

`make durordercheck` testa a ordem de confirmação com polling e futex:
um gancho local de teste retém o `fdatasync` do primeiro banco e observa
o término do `fdatasync` do segundo, em outro worker. A segunda resposta
deve continuar retida até liberar a primeira. O teste usa transações
explícitas, confere as linhas e verifica que a espera síncrona foi exercitada.

**Resultado do A/B, 17:13–17:39.** Os 12 pontos passaram na auditoria de
estados, CPU por processo/cgroup, contagens, IDs, conteúdo e diagnóstico dos
workers. Não houve mensagens de erro de fsync nem de prazo da ordem durável
nos journals das instâncias medidas. Medianas de três repetições:

| Clientes distribuídos | Polling TPS | Futex TPS | Futex/polling | p95 polling/futex, ms | CPU polling/futex, ms/transação |
|---|---:|---:|---:|---:|---:|
| 8 | 6886 | 6783 | 0,985 | 1,86 / 1,86 | 0,445 / 0,444 |
| 32 | 14260 | 14219 | 0,997 | 3,43 / 3,25 | 0,475 / 0,467 |

Os fatores de TPS dos pares individuais foram 0,9984/0,9732/0,9908 com
oito clientes e 0,9878/1,0334/0,9972 com 32. A redução mediana de CPU com
32 clientes foi 1,8%, mas não apareceu uniformemente nos pares. Os hosts
continuaram compartilhados, sem fixar frequências de CPU ou estado dos SSDs.
Não há ganho de throughput que justifique ativar a mudança por padrão.

A espera pela ordem caiu de 9,68 para 1,26 µs com oito clientes e de 84,53
para 41,26 µs com 32. São médias por chamada síncrona, ponderadas pelas
contagens dos três nós e das três repetições, incluindo chamadas sem espera.
No mesmo caminho, `Srv_dur_desce` levou aproximadamente 599/617 µs com oito
clientes e 752/727 µs com 32, polling/futex. A notificação elimina parte da
espera, mas o custo dominante medido continua na sincronização; não equivale
a uma redução igual na latência SQL completa.

**Decisão:** manter `SCHIPMY_DUR_FUTEX` desligado por padrão, disponível para
experimentos; manter a instrumentação e o teste de ordem. O próximo alvo
deste caminho é medir quantos fdatasync efetivos cobrem cada grupo de commits
e a formação desses grupos, antes de alterar sua política. A queda anterior
com oito clientes não reapareceu aqui; as diferenças de ambiente descritas
acima impedem atribuir essa mudança absoluta de TPS ao novo código.

Validação funcional com futex ativado: Fleet local durável, falha de nó,
dois reinícios completos com carga, redo após queda e rollback após queda.
O controle negativo `REDO=off` falhou com perda de notas e reaparecimento de
remoções, como exigido. `make durordercheck` passou com polling e futex.
O pacote foi apenas extraído nas instâncias de teste; produção não recebeu
instalação nem mudança de configuração.

Dados locais: `build/fleet-bench/20261017-dur-order/`; resumo e auditoria em
`dur-order-20261017/summary.csv` e `audit.json`. O subdiretório `runner-source`
preserva os scripts executados, e `packages` os dois pacotes usados. Binário
medido: SHA-256 `e4d028817e206e97abc99b8c9e299702f4a895312c36355b8c53fa3ba06070f1`.

Restauração final, 17:40: os três nós do comparativo ficaram parados com
resultado de serviço `success`; o teste longo voltou e sua conferência foi
OK, com 217 tabelas iguais, 15282 notas novas conferidas, soma 100000 e três
nós prontos na posição 1000343. O Zabbix voltou a gravar, sem aumentar a
contagem de erros do seu log nesta rodada.

## Grupos de aplicação e cobertura do flush — 17/10/2026

`SCHIP_FLEET_SYNC_STATS=1` liga no agente da libschip contadores monotônicos
de grupos aplicados, writesets, pedidos de sincronização, descritores,
lotes da thread e chamadas ao gancho de flush. SIGUSR2 imprime
`fleet: grupos_sync`; o histograma usa faixas 1, 2, 3–4, 5–8, ..., 129–256.
Contam grupos aplicados com sucesso, não tentativas desfeitas.

No servidor, `SCHIPMY_DUR_PERFIL=1` também registra, separadamente para SQL
e agente, pedidos ao sincronizador compartilhado, `fdatasync` reais,
pedidos cobertos por outro flush, esperas, erros e fallback de registro.
O worker 0 imprime `sincronizador sql` e `sincronizador agente` no retrato.
Esses contadores são monotônicos; a coleta calcula diferenças antes/depois.
Os `fdatasync` diretos do checkpoint e de outros caminhos ficam fora deste
contador de commit. Todos os diagnósticos continuam desligados por padrão.

Diagnóstico em subspace/schip, política anterior preservada, uma amostra de
20 s por concorrência, após 90 s de repouso e 5 s de aquecimento:

| Clientes | Pedidos por fdatasync real | Pedidos cobertos | Writesets por grupo remoto | Grupos de um writeset | fdatasync de commit por transação SQL, três nós |
|---|---:|---:|---:|---:|---:|
| 8 | 1,57 | 36,4% | 1,21 | 83,5% | 1,261 |
| 32 | 2,39 | 58,2% | 2,68 | 47,0% | 0,573 |

A thread do agente reuniu 1,69/2,01 descritores por chamada ao gancho, com
8/32 clientes. No agente, só 4,8%/16,3% dos pedidos foram cobertos por outro
flush; no SQL, 67,3%/73,8%. As duas amostras passaram na conferência de dados,
estados, CPU e identidades dos contadores (`pedidos = reais + cobertos`, sem
erros ou fallback). O último intervalo do histograma teve apenas 2 de 225928
grupos e 8 de 209531: não aponta o teto de 256 como gargalo.
Dados: `build/fleet-bench/20261017-sync-groups/`; scripts
`fleet_bench_sync_groups.py` e `fleet_bench_sync_summary.py` em `scripts/`.

### Candidato: marco capturado antes da fila

O gancho antigo captura o relógio do sincronizador quando a thread vai
descer o arquivo. As escritas já tinham terminado antes de entrar na fila;
se outro processo sincronizou o log nesse intervalo, o marco tardio pode
impedir reaproveitar esse flush. O candidato leva o marco junto do descritor
desde a entrada da fila e usa o maior marco de cada arquivo no lote.
Não acrescenta espera artificial e não permite usar um flush anterior às
escritas que o pedido precisa cobrir.

A API opcional da libschip é `Fleet_sinc_gancho(marco, desce)`, configurada
antes do primeiro pedido de sincronização. `marco()` retorna um identificador
monotônico depois das escritas; `desce(fd, marco)` retorna 0 somente quando
essas escritas estão duráveis, ou um errno. Marcos maiores precisam cobrir
os menores do mesmo arquivo. O callback pode executar na thread ou no
fallback do agente. O registro retorna 0 ou -1 com errno (`EINVAL` para par
incompleto, `EBUSY` após iniciar a sincronização). `NULL/NULL` seleciona o
gancho antigo. Não muda estruturas públicas, protocolo nem formato em disco.

No schipmyserver, `SCHIPMY_FLEET_SYNC_TICKET=1` ativa o candidato; o padrão
continua anterior durante a avaliação. Programas C existentes continuam
usando o comportamento anterior sem configurar esse novo gancho.
`make fleetsyncqueuecheck` testa a fila real: dois pedidos do mesmo arquivo
precisam usar o marco mais recente, outro arquivo permanece separado, e um
erro de flush precisa ser propagado. Também verifica a configuração dos
callbacks e sua imutabilidade depois de iniciar a thread.

O A/B usa `scripts/fleet_bench_sync_ticket.py`, o mesmo binário para os dois
caminhos, oito/32 clientes e três pares alternados por concorrência, com os
controles de dados e durabilidade das rodadas anteriores.

Os dois hosts usam o executável privado de SHA-256
`2e8318b1830d4f58711c2744bf900ca0dac98c42d03ca58f3295d39250d3219c`;
as duas variantes mantêm o mesmo diagnóstico ativo. Não houve instalação de
pacotes nem alteração dos serviços de produção. Fontes, pacotes, retratos e
resultados ficam em `build/fleet-bench/20261017-sync-ticket/`.

Validação do candidato: `fleetsyncqueuecheck` (legado, marcos e EIO),
`fleet_local`, `fleet_falha`, `fleet_reinicio` com duas voltas completas e
`fleet_decisao_tardia`, todos duráveis e com o candidato ligado. Depois do
deploy do A/B, o cache da opção de diagnóstico passou a usar acessos atômicos,
evitando corrida na primeira chamada por threads distintas. O build final
passou novamente em `durordercheck`, `fleetsyncqueuecheck`, `fleet_local`
durável com commit agrupado desligado e diagnóstico ligado, e `make deb`
(21 pacotes e consumidor externo). `source/` preserva o código medido;
`source-final/` registra essa correção posterior do diagnóstico.

### Resultado do A/B do marco antecipado

Doze pontos concluídos em subspace/schip, três pares por concorrência,
alternando a ordem das variantes. Medianas, controle → candidato:

| Clientes | TPS | p95 (ms) | CPU (ms/tx, três nós) | fdatasync de commit/tx, três nós |
|---|---:|---:|---:|---:|
| 8 | 6655 → 6426 (−3,4%) | 1,89 → 1,89 | 0,464 → 0,467 | 1,297 → 1,282 (−1,2%) |
| 32 | 14440 → 14185 (−1,8%) | 3,02 → 3,19 | 0,481 → 0,476 | 0,643 → 0,626 (−2,7%) |

As razões candidato/controle de TPS por par foram
`0,9438 / 1,0525 / 0,9351` com oito clientes e
`0,9745 / 0,9823 / 0,9967` com 32. Há ruído de tempo de parede neste
ambiente; os resultados não demonstram ganho de vazão. A economia de I/O
com 32 clientes apareceu nos três pares, mas variou de 0,6% a 13,5%.
Os percentuais da tabela comparam medianas, não a mediana das razões.

No agente, a fração de pedidos cobertos subiu de 4,6% para 17,0% com oito
clientes e de 16,3% para 34,2% com 32. Porém os descritores por chamada ao
gancho caíram de 1,65 para 1,53 e de 2,15 para 1,88; a cobertura no SQL caiu
de 66,8% para 62,9% e de 70,7% para 69,6%. Melhor cobertura no agente,
isoladamente, não representou uma redução proporcional no trabalho global.

**Decisão:** manter `SCHIPMY_FLEET_SYNC_TICKET` desligado por padrão,
disponível para experimentos. O resultado não justifica ativação geral nem
altera a comparação anterior com o Galera. O próximo alvo é o custo e o
agrupamento das chamadas de flush e a retomada dos workers, medindo sempre
I/O total, CPU e latência juntos.

A auditoria conferiu 72 estados de nós, CPU por processo contra cgroup,
contagens/IDs e conteúdo das oito tabelas nos três nós em cada ponto.
As identidades dos contadores passaram sem erros de sincronização nem
fallback; os journals privados também não apresentaram falha de fdatasync
ou erro de I/O. Conflitos SQL são contabilizados separadamente pela carga.
`sync-ticket-20261017/results.csv` contém as rodadas;
`summary.csv` e `audit.json`, no mesmo diretório de resultados, guardam
medianas, razões por par e os deltas por nó. O auditor é
`scripts/fleet_bench_sync_summary.py <diretório-extraído> --ticket`.

Ao encerrar, os três nós antigos e as quatro cargas do teste longo foram
restaurados; a conferência passou em 217 tabelas e 13457 novas notas
confirmadas, soma 100000, três nós prontos e atraso de aplicação zero.
Os serviços de produção permaneceram ativos nos dois hosts; os seis nós
privados de benchmark ficaram parados. Comprovantes em `restoration.json`
e `restored-soak-check.log` no diretório de artefatos.

## Janela da fila de flush — 17/10/2026

Este experimento atua no agrupamento dos descritores, depois de o
marco antecipado ter aumentado a cobertura sem melhorar a vazão. A opção
da libschip `SCHIP_FLEET_SYNC_JANELA_US` aceita de 0 a 1000 microssegundos;
ausente ou 0 preserva a retirada imediata da fila. Valores inválidos geram
um aviso e deixam a janela desligada. A configuração ocorre no início do
agente, antes da thread de sincronização.

Com a opção ligada, a thread aguarda a janela antes de retirar o lote,
soltando a trava para novos pedidos entrarem. A fila permanece não vazia;
barreiras, parada limpa e respostas por geração continuam esperando seu
flush. Não muda a condição de durabilidade nem o protocolo. `nanosleep`
pode exceder o prazo solicitado devido ao escalonamento. Com
`SCHIP_FLEET_SYNC_STATS=1`, `grupos_sync` inclui `janelas` e `janela_ns`,
permitindo medir a espera efetiva, além de descritores, chamadas e I/O.

`make fleetsyncqueuecheck` cobre seis modos: gancho antigo, marco antecipado,
EIO e suas combinações com a janela. Verifica também limites/configurações
inválidas, retenção da geração enquanto o flush está bloqueado, maior marco
do mesmo arquivo e separação entre arquivos. As suítes duráveis
`fleet_local`, `fleet_falha`, `fleet_reinicio` com duas voltas e
`fleet_decisao_tardia` passaram com janela de 25 microssegundos.
`fleetautocheck` durável também passou, incluindo escrita conjunta C/SQL,
detecção por `Tdb_open` e retomada após indisponibilidade do agente.
`fleethostcheck` durável passou no cluster de programas C com `schipfleetd`,
incluindo parada limpa e preservação da marca ao cancelar uma cópia.

O A/B usa `scripts/fleet_bench_sync_window.py`: mesmo binário nas duas
variantes, janela 0/25 microssegundos, marco antecipado e futex experimental
desligados, oito/32 clientes, três pares alternados. Mantém a distribuição,
CPUs, aquecimento, repouso dos SSDs e conferências das rodadas anteriores.
O auditor aceita `scripts/fleet_bench_sync_summary.py <diretório> --window`;
também verifica que os contadores da janela correspondem à variante.
Artefatos: `build/fleet-bench/20261017-sync-window/`.

### Resultado da janela de 25 microssegundos

Doze pontos concluídos nos mesmos hosts e com o mesmo executável nas duas
variantes, SHA-256
`244cb16d9cb37709e478c8c63fb4bdb06fc362f0e23644c6ca85feacd2f89094`.
Medianas de três repetições, janela 0 → 25 microssegundos:

| Clientes | TPS | p95 (ms) | CPU (ms/tx, três nós) | fdatasync de commit/tx, três nós |
|---|---:|---:|---:|---:|
| 8 | 6814 → 6395 (−6,2%) | 1,86 → 1,89 | 0,442 → 0,457 (+3,4%) | 1,265 → 1,172 (−7,3%) |
| 32 | 14409 → 14512 (+0,7%) | 3,07 → 3,02 | 0,478 → 0,467 (−2,2%) | 0,640 → 0,578 (−9,7%) |

Os percentuais comparam medianas. As razões de TPS candidato/controle por
par foram `0,9578 / 0,9385 / 0,9531` com oito clientes e
`1,0072 / 1,0089 / 1,0118` com 32. A diferença pequena de TPS com 32
clientes não demonstra ganho relevante de vazão neste ambiente. As chamadas
reais de `fdatasync` por transação caíram nos três pares de cada concorrência;
os contadores registram chamadas reais de `fdatasync`, não operações ou
bytes físicos do dispositivo, e excluem os flushes diretos do checkpoint.

A quantidade de descritores por chamada ao gancho subiu de 1,70 para 2,34
com oito clientes e de 2,16 para 2,87 com 32. A cobertura dos pedidos do
SQL caiu de 66,7% para 49,0% e de 70,7% para 66,5%; no agente subiu de
4,7% para 8,7% e de 16,8% para 22,6%. Houve maior agrupamento no agente,
mas também transferência de parte dos flushes para o SQL.

A espera média efetiva foi 77,9/85,6 microssegundos com oito/32 clientes.
As unidades dos dois hosts tinham `TimerSlackNSec=50000` (50 microssegundos),
coerente com a diferença entre a janela solicitada e a espera observada.
A folga foi preservada durante todo o A/B. Os arquivos `timer-slack-*.log`
e os contadores `janelas`/`janela_ns` guardam essa evidência.

**Decisão:** manter `SCHIP_FLEET_SYNC_JANELA_US=0` por padrão. A redução de
chamadas foi consistente, mas oito clientes perderam vazão nos três pares
e usaram mais CPU por transação; com 32 o ganho de vazão foi pequeno.
A opção permanece experimental para avaliar agrupamento e custo de flush.
Não houve instalação de pacotes nem alteração dos serviços de produção.

O auditor passou em 72 estados de nós, CPU por processo contra cgroup,
contagens/IDs e conteúdo das oito tabelas nos três nós a cada ponto.
As identidades dos contadores e a ativação da janela por variante passaram
sem erros de sincronização nem fallback; os journals privados não mostraram
falha de fdatasync ou erro de I/O. Os conflitos SQL estão contabilizados à
parte na carga. `sync-window-20261017/results.csv`, `summary.csv` e
`audit.json` preservam rodadas, medianas, razões por par e deltas por nó;
`source/`, `local-tests/`, pacotes e runners preservam a reprodução.

Depois da restauração das quatro cargas e dos três nós antigos, a conferência
do teste longo passou em 217 tabelas e 2564 novas notas confirmadas, soma
100000 e atraso de aplicação zero. Os serviços de produção permaneceram
ativos nos dois hosts; os seis nós privados de benchmark ficaram parados.
`verify-restoration.py` validou esses estados, o encerramento do A/B com
sucesso, o hash do pacote medido, os journals e a auditoria; o resultado
está em `restoration.json` no diretório de artefatos.

## Combinação de janela e marco antecipado — 17/10/2026

A janela isolada aumentou o lote, mas transferiu parte dos flushes ao SQL.
O marco antecipado isolado aumentou a cobertura sem melhorar a vazão. Este
experimento combina ambos: o marco é capturado depois das escritas e antes
da espera da janela, permitindo reaproveitar um flush do SQL que termine
nesse intervalo. Ao reunir pedidos do mesmo arquivo, continua valendo o
maior marco de todas as escritas do lote.

`scripts/fleet_bench_sync_combo.py` compara o padrão anterior (janela 0,
marco antecipado desligado) com janela de 25 microssegundos e
`SCHIPMY_FLEET_SYNC_TICKET=1`. O futex experimental continua desligado. Usa
o executável já validado da etapa da janela, com SHA-256
`244cb16d9cb37709e478c8c63fb4bdb06fc362f0e23644c6ca85feacd2f89094`,
nos dois hosts e nas duas variantes; não houve mudança adicional nos
fontes C nem instalação de pacotes. A espera efetiva continua sendo medida.

São 12 pontos, oito/32 clientes, três pares alternados, mesma distribuição
de CPU, repouso de 90 s, aquecimento de 5 s e medição de 20 s. O arquivo
`metadata.json` registra os argumentos completos de cada variante. O
auditor `scripts/fleet_bench_sync_summary.py <diretório> --combo` verifica
esse mapeamento, além das identidades dos contadores, janela ativa apenas
no candidato, dados, estados e CPU. Artefatos em
`build/fleet-bench/20261017-sync-combo/`.

Com as duas opções ligadas, passaram `fleetsyncqueuecheck`, `fleet_local`,
`fleet_falha`, dois reinícios completos em `fleet_reinicio`,
`fleet_decisao_tardia` nas portas MySQL e PostgreSQL e `fleetautocheck`
durável com escrita conjunta C/SQL e associação por `Tdb_open`.

### Resultado da combinação

Doze pontos concluídos e auditados. Medianas de três repetições,
controle → combinação:

| Clientes | TPS | p95 (ms) | CPU (ms/tx, três nós) | fdatasync de commit/tx, três nós |
|---|---:|---:|---:|---:|
| 8 | 6215 → 5814 (−6,5%) | 2,00 → 2,07 | 0,491 → 0,498 (+1,4%) | 1,326 → 1,169 (−11,9%) |
| 32 | 14961 → 14636 (−2,2%) | 2,91 → 3,07 | 0,454 → 0,466 (+2,5%) | 0,615 → 0,552 (−10,2%) |

Os percentuais comparam medianas. Razões de TPS por par:
`0,9148 / 0,9355 / 0,9502` com oito clientes e
`1,0012 / 0,9567 / 0,9783` com 32. Com oito, o controle variou de 6434
para 5721 TPS ao longo da sessão, acompanhado de aumento de CPU/tx; a causa
dessa variação não foi determinada. A combinação perdeu vazão nos três
pares de oito clientes. Com 32, as diferenças não demonstram ganho estável.
As razões de CPU/tx foram `1,0306 / 1,0144 / 1,0075` e
`0,9881 / 1,0478 / 0,9977`, respectivamente: com 32, o resultado por par
também variou, apesar da diferença entre medianas.

As chamadas reais de `fdatasync` por transação caíram em todos os pares.
Isso não mede bytes nem operações físicas do dispositivo e exclui os
flushes diretos do checkpoint. A cobertura dos pedidos do agente subiu de
4,9% para 44,9% com oito clientes e de 16,8% para 48,2% com 32. Porém a
cobertura no SQL caiu de 63,5% para 34,4% e de 71,7% para 64,3%.
Os descritores por chamada ao gancho subiram apenas de 1,65 para 1,82 e de
2,34 para 2,56. A combinação conservou a economia global de chamadas, mas
transferiu trabalho de sincronização ao SQL.

Os perfis dos workers confirmam esse custo com oito clientes: a mediana
do tempo médio de parede na sincronização síncrona subiu de 646,8 para
724,5 microssegundos; a espera pela ordem de confirmação ficou em
10,4/7,7 microssegundos. Com 32, esses valores foram 776,9/768,3 e
93,2/90,4 microssegundos. São médias por chamada dos caminhos síncronos,
não tempo de CPU nem latência total da transação. Os retratos verificaram
os 32 workers de cada nó, com futex experimental desligado.
`summarize-workers.py` e `worker-summary.json` preservam esse cálculo.

**Decisão:** manter janela e marco antecipado desligados por padrão.
A economia de chamadas não se converteu em ganho de vazão e trouxe custo
ao caminho do SQL com oito clientes. Esta combinação não justifica
ativação geral. O próximo teste deve atuar no agrupamento dos commits do
SQL e no bloqueio dos workers, em vez de ampliar a espera do agente.

O auditor passou em 72 estados, dados das oito tabelas nos três nós a cada
ponto, CPU por processo contra cgroup e identidades dos contadores, sem
erros de sincronização ou fallback. Os journals privados não apresentaram
falha de fdatasync ou erro de I/O. `sync-combo-20261017/results.csv`,
`summary.csv`, `audit.json` e `worker-summary.json` guardam os resultados.

Na retomada, o Zabbix de teste ficou em `failed/timeout` após sua parada;
o script antigo `iniciar` retornava sucesso mesmo sem recriar essa unidade.
Ela foi reiniciada, com coleta nova confirmada. A rotina `restore_soak`
do benchmark foi corrigida depois da medição: limpa estados de falha antes
da retomada e exige as quatro cargas ativas, reiniciando as que falharem.
Os runners executados permanecem preservados; `runner-final/` contém essa
correção posterior, que não altera os dados do A/B.

Depois dessa correção operacional, a conferência do teste longo passou em
217 tabelas e 24922 novas notas confirmadas, soma 100000 e atraso de
aplicação zero nos três nós. As quatro cargas e os serviços de produção
ficaram ativos, com os seis nós privados de benchmark parados. O verificador
`verify-restoration.py` confirmou esses estados, pacote medido, encerramento
do A/B e auditoria; comprovantes em `restoration.json` e
`restored-soak-check.log`.

### Pool SQL: 32 contra 2 workers por nó

O A/B seguinte usa `scripts/fleet_bench_sync_workers.py`: mesmo servidor e
libschip privados da etapa anterior, `-w 32` contra `-w 2`, janela, marco
antecipado e futex experimentais desligados. Permanecem as afinidades
de CPU, commits duráveis, oito tabelas de 100 mil linhas, escrita distribuída,
8/32 clientes, três pares alternados, aquecimento de 5 s, medição de 20 s e
recuperação dos SSDs de 90 s por ponto. Os serviços de produção permanecem
ativos; somente as cargas do cluster de teste antigo são pausadas.

O objetivo é verificar se mais conexões por worker permitem aproveitar o
commit assíncrono agrupado já existente. Com uma única conexão, o servidor
sincroniza no próprio laço; com várias, pode entregar o flush à thread e
continuar atendendo outras conexões. Reduzir o pool também limita o
paralelismo de execução SQL, portanto a economia de sincronização precisa
ser avaliada junto com vazão, CPU por transação e latência.

O coletor confere os filhos contra o `-w` do processo mestre. O auditor
`fleet_bench_sync_summary.py --workers` exige todos os IDs e os dois
relatórios por worker, além das verificações de dados, estados e contadores
das etapas anteriores. Os tempos `sync_sinc`/`ordem_sinc` medem somente
os caminhos síncronos; a redução do número dessas chamadas não mede o
tempo das transações que passam pelo caminho assíncrono.

#### Resultado do pool SQL (17–18/10/2026)

Artefatos em `build/fleet-bench/20261017-sync-workers/`; o diretório mantém
a data de início. `workers0` significa 32 workers por nó e `workers1`, dois.
São configurações explícitas do benchmark: o padrão do servidor continua
sendo o número de CPUs online quando `-w` não é informado.

Medianas de três amostras, sempre na ordem **32 workers → 2 workers**:

| Clientes | TPS | p95 (ms) | CPU do cluster (ms/tx) | fdatasync reais do coordenador/tx |
|---|---:|---:|---:|---:|
| 8 | 6808 → 6974 (+2,4%) | 1,86 → 1,86 | 0,443814 → 0,445958 (+0,5%) | 1,2647 → 1,2867 (+1,7%) |
| 32 | 14318 → 12534 (−12,5%) | 3,25 → 6,91 | 0,468982 → 0,426407 (−9,1%) | 0,6451 → 0,9458 (+46,6%) |

A CPU soma os três nós e inclui os processos e threads do serviço; foi
conferida contra o cgroup. A última coluna soma chamadas reais registradas
pelo coordenador compartilhado SQL/agente nos três nós, divididas pelas
transações SQL concluídas. Não representa todas as chamadas de I/O do
cluster ou dos demais serviços dos hosts.

Com oito clientes, as razões pareadas de TPS foram
`1,1109 / 1,0200 / 1,0273`. O primeiro controle foi mais lento
(5912 TPS, CPU 0,526841 ms/tx); os seguintes ficaram em 6837/6808 TPS e
0,443814/0,441478 ms/tx. A causa dessa variação não foi determinada.
O ganho das medianas de 2,4% fica dentro do ruído de tempo de parede
registrado para este ambiente; não demonstra vantagem do pool menor.

Com 32 clientes, as três razões de TPS ficaram abaixo de um:
`0,8625 / 0,9146 / 0,8754`. A CPU por transação caiu em todos os pares
(`0,9159 / 0,8989 / 0,8945`), mas o p95 mais que dobrou e as chamadas
reais de sincronização por transação aumentaram em todos eles
(`1,4670 / 1,6131 / 1,4448`). O agrupamento do agente piorou: a mediana de
writesets por grupo caiu de 2,21 para 1,24. A cobertura de pedidos pelo
coordenador caiu de 70,5% para 64,1% no SQL e de 17,0% para 9,6% no agente.

Os perfis confirmam a mudança de caminho: com 32 clientes, as chamadas
de sincronização síncrona por transação SQL caíram de 0,9403 para 0,000016;
com oito, de 1,0 para 0,4304. Isso indica uso do caminho assíncrono,
não mede seu tempo nem demonstra melhora do agrupamento global.
`summarize-workers.py` e `worker-summary.json` preservam esses cálculos.

**Decisão:** não reduzir o pool para dois workers como otimização geral.
A economia de CPU sob concorrência veio com perda de vazão, maior latência
e pior aproveitamento da sincronização compartilhada. O próximo candidato
é um pool intermediário por nó, acompanhando o orçamento de CPU do teste
(3/3/6), mantendo os experimentos de sincronização desligados.

O teste existente `make durordercheck` passou nas duas opções de espera.
A auditoria dos 12 pontos passou em 72 estados, contagens, IDs e hashes
das oito tabelas nos três nós, perfis de todos os workers e identidades
dos contadores, sem erro de sincronização ou fallback. Os journals privados
não apresentaram falhas de sincronização ou de I/O.

O runner terminou com sucesso, retomou as quatro cargas e a coleta nova
do Zabbix foi confirmada. A conferência final passou em 217 tabelas,
2815 notas novas, soma 100000 e atraso de aplicação zero nos três nós.
Os serviços de produção e as quatro cargas ficaram ativos, com os seis
nós privados Fleet/Galera parados. `verify-restoration.py` confirmou esses
estados, pacotes medidos e auditoria; comprovantes em `restoration.json`,
`restored-soak-check.log` e `sync-workers-20261017/audit.json`.

### Pool SQL conforme o orçamento de CPU: 3/3/6

O ensaio seguinte usa `scripts/fleet_bench_sync_pool.py`, com o mesmo
servidor e libschip privados das etapas anteriores. Compara 32 workers
por nó com 3/3/6 nos nós a/b/c, respectivamente; as afinidades continuam
0–2, 3–5 e 0–5. O argumento `--worker-count 0` do coletor de benchmark
seleciona esse orçamento fixado em `NODES`; não altera o padrão do servidor.
O manifesto registra explicitamente os workers esperados por nó e variante.

Permanecem commits duráveis, janela, marco antecipado e futex desligados,
escrita distribuída, oito tabelas de 100 mil linhas, 8/32 clientes,
três pares alternados, aquecimento de 5 s, medição de 20 s e recuperação
dos SSDs de 90 s. O auditor `fleet_bench_sync_summary.py --pool` confere
os perfis de todos os workers, estados, conteúdo, CPU e contadores.
O objetivo é preservar mais paralelismo SQL que o pool de dois workers
e verificar se isso evita a perda de agrupamento e vazão da etapa anterior.

#### Resultado do pool 3/3/6 (18/10/2026)

Artefatos em `build/fleet-bench/20261018-sync-pool/`, com pacotes, runners,
fontes e perfis preservados. `pool0` significa 32 workers por nó;
`pool1` significa 3/3/6. Medianas de três amostras, na ordem
**32 por nó → 3/3/6**:

| Clientes | TPS | p95 (ms) | CPU do cluster (ms/tx) | fdatasync reais do coordenador/tx |
|---|---:|---:|---:|---:|
| 8 | 6355 → 6291 (−1,0%) | 1,96 → 1,93 | 0,480892 → 0,485408 (+0,9%) | 1,3117 → 1,3199 (+0,6%) |
| 32 | 13789 → 14087 (+2,2%) | 3,49 → 3,49 | 0,477009 → 0,453025 (−5,0%) | 0,5895 → 0,7176 (+21,7%) |

A CPU soma os três nós e foi conferida contra o cgroup. A última coluna
conta chamadas reais do coordenador compartilhado SQL/agente por transação
SQL concluída nos três nós; não é o total de I/O do cluster.

Com oito clientes, as razões pareadas de TPS foram
`1,0330 / 0,9698 / 1,0318` e de CPU por transação,
`0,9694 / 1,0474 / 0,9699`. Não há ganho consistente. Os tempos médios
do caminho síncrono ficaram em 643,6/640,4 microssegundos por chamada;
ambos os perfis registraram uma chamada síncrona por transação SQL.

Com 32 clientes, as razões de TPS foram `1,0272 / 1,0024 / 1,0215`,
todas dentro do ruído de tempo de parede documentado neste ambiente.
A redução de CPU apareceu nos três pares (`0,9460 / 0,9646 / 0,9067`),
mas as chamadas reais de sincronização por transação aumentaram em todos
eles (`1,2382 / 1,2068 / 1,2139`). A mediana de writesets por grupo caiu
de 2,64 para 1,74. A cobertura no coordenador SQL caiu de 72,7% para
64,5%, enquanto a do agente ficou em 16,3%/18,0%.

As chamadas pelo caminho síncrono por transação SQL caíram de 0,9638 para
0,0574 com 32 clientes. Os tempos desse caminho não medem o trabalho da
fila assíncrona, que passou a atender a maior parte dos commits.
`summarize-workers.py` e `worker-summary.json` registram essa distinção.

**Decisão:** preservar 3/3/6 como perfil explícito para avaliação, sem
adotá-lo como otimização geral nem alterar o padrão do servidor. O pool
preservou a vazão e a mediana do p95, com economia modesta de CPU sob
32 clientes, mas aumentou as sincronizações por transação. Não houve
ganho de vazão demonstrado. O próximo alvo é medir a fila de commits
assíncronos: formação dos lotes, tempo de flush e liberação das respostas,
antes de alterar novamente o agrupamento.

O teste existente de decisão tardia passou em modo durável pelas portas
MySQL e PostgreSQL, com confirmação após o prazo de trava, linhas iguais
nos três nós e nenhuma trava presa. A auditoria dos 12 pontos passou
em 72 estados, hashes, contagens e IDs, perfis de todos os workers,
CPU e identidades dos contadores, sem erro de sincronização ou fallback.
Os journals privados não apresentaram falhas de sincronização ou de I/O.

O A/B terminou com sucesso e retomou as quatro cargas do teste longo,
com coleta nova do Zabbix confirmada. A conferência final passou em
217 tabelas e 6990 notas novas, soma 100000 e atraso zero nos três nós.
O contador cumulativo de erros de banco do Zabbix permaneceu em 232,
como antes do ensaio. Os serviços de produção e as cargas ficaram ativos,
com os seis nós privados Fleet/Galera parados. `verify-restoration.py`
confirmou os 17 estados, o encerramento do runner, a auditoria e os hashes
do servidor e da libschip extraídos dos pacotes arquivados contra os runtimes
dos dois hosts. Comprovantes em `restoration.json` e `restored-soak-check.log`.

### Instrumentação da fila de commits assíncronos

`SCHIPMY_DUR_FILA_PERFIL=1` habilita contadores e relógios da fila por
worker; o padrão é desligado. O retrato por `SIGUSR2` emite uma linha
`fila_duravel worker N ...`. Os contadores novos são cumulativos e
atômicos, sem zeragem no retrato. Os máximos são desde o início do worker,
não máximos calculáveis por subtração entre duas amostras. As identidades
exatas entre contadores exigem fila drenada nos dois retratos.

Os trechos medidos são:

- `fila_ns`: da inserção sob o mutex até a retirada do lote pela thread;
- `preparo_ns`: por lote, da retirada até entrar em `Tdb_paralelo`, incluindo
  afinidade, identificação e deduplicação dos arquivos;
- `flush_ns`: por lote, tempo em `Tdb_paralelo` e no coordenador de
  sincronização, incluindo esperas e pedidos cobertos por flush anterior;
- `exec_jobs_ns`: soma, por pedido, da retirada do lote até fechar seus
  descritores e publicar o término do trabalho;
- `retorno_ns`: do término na thread até o laço retirar a barreira de
  durabilidade, incluindo despertar, escalonamento e ordem de confirmação;
- `ordem_ns`: parcela sobreposta a `retorno_ns`, desde a primeira observação
  de um pedido pronto na cabeça esperando um commit anterior de outro worker;
- `vida_ns`: da inserção até a retirada da barreira, com a identidade
  `vida_ns = fila_ns + exec_jobs_ns + retorno_ns` quando a fila está drenada.

Esses tempos não incluem a certificação Fleet anterior ao enfileiramento
nem o envio posterior dos bytes ao cliente. `respostas` conta pedidos
liberados para o flush do protocolo; `retidos_fleet` e `retidos_trava`
contam os que continuam retidos por outro estado da conexão.
`descartados` inclui pedidos substituídos por outro mais novo da mesma
conexão ou cuja conexão caiu; não significa perda de um commit confirmado.

`enfileirados`, `jobs`, `prontos` e `retirados` devem coincidir após drenar.
`lotes`, `solteiros` e `lote_max` descrevem a formação dos lotes;
`descritores`/`arquivos` mostram o trabalho antes/depois da deduplicação.
`excedentes` conta descritores além do limite de arquivos únicos do lote,
sincronizados diretamente durante o preparo; deve ser zero neste ensaio.
`erros` conta pedidos com falha de sincronização/identificação de arquivo.

`make durqueuecheck` exercita duas conexões por worker, retém o primeiro
flush e termina outro fora de ordem, nos modos polling e futex. Verifica
a ordem das respostas, os contadores, a decomposição dos tempos e a espera
observada pela ordem. `make durordercheck` preserva a cobertura síncrona.

O ensaio `scripts/fleet_bench_queue.py` compara somente o perfil desligado
e ligado, usando o mesmo binário e pool 3/3/6. Mantém commits duráveis,
oito tabelas de 100 mil linhas, escrita distribuída, 8/32 clientes e três
pares alternados com os mesmos tempos de aquecimento, medição e recuperação
dos SSDs. O auditor exige ausência de registros novos com o perfil desligado
e um registro completo por worker quando ligado. Os fontes atuais usam
SDK e pacotes separados: os quatro pacotes foram extraídos em diretórios
privados nos hosts, sem instalação ou alteração dos serviços de produção.

#### Resultado da instrumentação (18/10/2026)

Artefatos em `build/fleet-bench/20261018-sync-queue/`; `queue0`/`queue1`
significam perfil desligado/ligado. O servidor medido tem SHA-256
`7707c3837b84f38578a854ea2f4e11bd1470471547c1cba1cde42c87cba8febe`.
São comparações do custo de ativação no mesmo binário, sem atribuir diferenças
em relação às etapas anteriores à instrumentação ou ao empacotamento.

Medianas de três amostras, na ordem **desligado → ligado**:

| Clientes | TPS | p95 (ms) | CPU do cluster (ms/tx) | fdatasync reais do coordenador/tx |
|---|---:|---:|---:|---:|
| 8 | 6720 → 6345 (−5,6%) | 1,89 → 1,96 | 0,446744 → 0,478824 (+7,2%) | 1,2709 → 1,3133 (+3,3%) |
| 32 | 14332 → 14096 (−1,6%) | 3,49 → 3,49 | 0,465472 → 0,460501 (−1,1%) | 0,7569 → 0,7619 (+0,7%) |

Com oito clientes, as razões pareadas de TPS foram
`0,9795 / 0,9441 / 0,9225`; as de CPU, `1,0284 / 1,0718 / 1,0960`.
O controle melhorou de 6515 para 6720 e 6864 TPS, enquanto o perfil ligado
ficou em 6381/6345/6332. Não houve pedidos novos na fila durante os três
intervalos medidos: os contadores não nulos vinham do aquecimento.
Essa carga não estima custo por pedido da fila ativa. A causa da variação
não foi isolada; as diferenças de TPS ficaram dentro do ruído documentado.

Com 32 clientes, as razões de TPS foram `1,0027 / 0,9751 / 0,9734`, de
CPU `0,9982 / 0,9919 / 0,9657` e de sincronizações por transação
`1,0066 / 1,0302 / 0,9670`. Não apareceu regressão clara com fila ativa;
isso não demonstra custo nulo nem ganho de desempenho da coleta.

O perfil instrumentado com 32 clientes registrou, na mediana, 0,9405 pedido
assíncrono por transação SQL. Medianas das médias por amostra:

| Medida | Valor |
|---|---:|
| Pedidos por lote | 1,160 |
| Lotes com um único pedido | 85,3% |
| Espera na fila, por pedido | 264,0 µs |
| Execução, por pedido | 547,4 µs |
| Retorno à retirada da barreira, por pedido | 67,5 µs |
| Vida do pedido na fila | 880,8 µs |
| Preparo, por lote | 1,16 µs |
| Flush/coordenador, por lote | 529,1 µs |
| Pedidos observados esperando ordem na cabeça | 36,2% |
| Espera observada por pedido bloqueado pela ordem | 101,7 µs |

As medianas das parcelas são calculadas separadamente; a identidade dos
tempos foi conferida em cada intervalo. São tempos de parede, não CPU.
Execução por pedido e flush por lote têm populações diferentes: os pedidos
do mesmo lote compartilham o trabalho de sincronização.

**Parecer:** dentro da fila, o custo se concentra na execução/flush e na
espera pela thread, com lotes predominantemente unitários. O preparo é
pequeno; a retirada final da barreira tem participação menor. Os dados
justificam investigar formação dos lotes e custo de flush antes de mudar
novamente a espera pela ordem. Não medem o tempo anterior de certificação
Fleet nem a latência completa do cliente. A coleta continua opcional e
desligada por padrão; esta etapa não altera o algoritmo de confirmação.

Passaram `durordercheck`, `durqueuecheck`, integração C/SQL automática e
decisão tardia Fleet pelas portas MySQL/PostgreSQL. O pacote exato passou
no teste de ordem assíncrona em ambos os hosts, com polling e futex.
Em `schip`, PyMySQL foi disponibilizado somente no diretório privado do
teste, sem instalação no sistema. O empacotamento validou dependências ELF
e um consumidor externo do SDK.

A auditoria passou nos 12 pontos e 72 estados, perfis de todos os workers,
dados das oito tabelas nos três nós, CPU, contadores e decomposição dos
tempos. Não houve erro de sincronização, fallback ou excedente de arquivos
nos intervalos. Os journals privados não apresentaram falhas de I/O.
`sync-queue-20261018/queue-summary.json` contém os tempos e
`summary.csv`/`audit.json`, as demais verificações.

O runner terminou com sucesso e retomou as quatro cargas. A conferência
final passou em 217 tabelas e 14918 notas novas, soma 100000 e atraso zero.
O Zabbix de teste registrou uma consulta ao histórico em transação abortada
na partida, elevando o contador cumulativo de 232 para 233. A causa inicial
da transação abortada não foi identificada; a coleta nova foi confirmada
e a conferência final passou. O episódio ocorreu no cluster antigo, com
seu pacote anterior, separado das instâncias instrumentadas; evidência em
`zabbix-restart.log`.

Os serviços de produção e as quatro cargas ficaram ativos; os seis nós
privados de benchmark, parados. `verify-restoration.py` confirmou os 17
estados, o encerramento do runner, os pacotes medidos, os testes remotos
e a auditoria. Comprovantes em `restoration.json`, `remote-tests-*.log`
e `restored-soak-check.log`.

### Experimento de writeback antes da fila

`SCHIPMY_DUR_WRITEBACK=1` solicita ao Linux o início do writeback dos
descritores duplicados do commit antes de inserir o pedido na fila SQL
assíncrona. O padrão é desligado. Usa `sync_file_range(fd, 0, 0,
SYNC_FILE_RANGE_WRITE)`, sem as flags de espera; a chamada ainda pode
bloquear por pressão na fila de I/O do kernel. Trata-se de uma sugestão
de writeback, sem garantia de durabilidade. O `fdatasync` normal, a senha
global e as barreiras de confirmação continuam obrigatórios e inalterados,
inclusive quando a sugestão falha. Referência:
[Linux man-pages: sync_file_range](https://man7.org/linux/man-pages/man2/sync_file_range.2.html).

A opção só atua no caminho que entrega o commit à thread assíncrona.
Não afeta a sincronização síncrona nem a aplicação remota no agente Fleet;
não muda a ABI pública, o formato do banco ou o protocolo do cluster.
Com `SCHIPMY_DUR_FILA_PERFIL=1`, o retrato também informa
`writeback_jobs`, `writeback_pedidos` (por descritor), `writeback_erros`
e `writeback_ns`. Esse tempo ocorre antes da entrada na fila e fica fora
de `vida_ns`; a identidade dos tempos anteriores permanece válida.
Erro de sugestão é contabilizado separadamente de erro do flush obrigatório.

`make durwritebackcheck` verifica a ordem de confirmação nos modos polling
e futex, com writeback normal e com `EOPNOTSUPP` forçado em todas as
sugestões. O gancho exige offset/tamanho zero e somente a flag WRITE.
Mesmo com o segundo `fdatasync` concluído, a segunda resposta deve esperar
o primeiro. As duas linhas e os contadores são conferidos ao terminar.

`scripts/fleet_bench_writeback.py` compara a opção 0/1 no mesmo pacote,
com perfil de fila ligado em ambos, pool 3/3/6, escrita distribuída,
8/32 clientes e três pares alternados. São 90 s de recuperação dos SSDs,
5 s de aquecimento e 20 s de medição por ponto. Exige o cluster antigo e
suas cargas inativos na partida e preserva esse estado ao terminar.
Usa apenas os nós privados do benchmark, sem instalar pacotes.
`fleet_bench_sync_summary.py --writeback` audita estados, dados, CPU e
contadores; `fleet_bench_queue_summary.py --writeback` resume a fila.

#### Resultado do writeback antecipado (18/10/2026)

Ensaio concluído em `root@subspace` e `root@schip`: 12 pontos, três pares
alternados por concorrência, mesmo binário e mesmas bibliotecas nas duas
variantes. Os quatro pacotes foram extraídos em `pkg-writeback`, sem
instalação. Binário medido SHA-256:
`486c9c615876a2f83b2db5a3d5fa91ca1ca94449ee4ce4204145c6d93b10d04f`.
Fontes, pacotes, journals, perfis e verificadores estão preservados em
`build/fleet-bench/20261018-sync-writeback/`.

Medianas; CPU dos processos dos servidores por transação SQL:

| Clientes | Medida | Writeback 0 | Writeback 1 | Variação |
|---|---|---:|---:|---:|
| 8 | TPS | 6374,88 | 6319,29 | −0,9% |
| 8 | CPU ms/tx | 0,478215 | 0,477803 | −0,1% |
| 8 | p95 ms | 1,93 | 1,89 | |
| 32 | TPS | 13849,87 | 13369,65 | −3,5% |
| 32 | CPU ms/tx | 0,479655 | 0,488035 | +1,7% |
| 32 | p95 ms | 3,62 | 3,62 | |
| 32 | fdatasync real/tx, cluster | 0,780257 | 0,781212 | +0,1% |

Com 32 clientes, razões pareadas ligado/desligado de TPS:
`0,9695 / 0,9614 / 0,9702`; de CPU/tx:
`1,0255 / 1,0278 / 0,9820`. Todas as repetições ficaram abaixo do controle
em vazão, mas a diferença é menor que o ruído conhecido de ±8% do tempo
de parede deste ambiente. CPU teve sinais mistos entre pares. Esses dados
não quantificam uma regressão definitiva; tampouco demonstram benefício.

As três medições de 8 clientes com a opção ligada tiveram zero pedidos
assíncronos. Os controles tiveram `0 / 0 / 35308` pedidos. A ocupação do
caminho assíncrono foi diferente no terceiro par; não atribuir as pequenas
variações de TPS/CPU nessa concorrência ao custo da sugestão. Tempos da
fila sem pedidos não possuem média; os tempos do controle de 8 clientes
no resumo vêm somente do intervalo não vazio.

Com 32 clientes, a fila foi exercitada em todos os seis pontos, com cerca
de 0,94 pedido por transação SQL. Medianas das médias por intervalo:

| Medida | Writeback 0 | Writeback 1 |
|---|---:|---:|
| Sugestão antes da fila, µs/pedido | 0 | 12,62 |
| Pedidos por lote | 1,155 | 1,219 |
| Lotes unitários | 85,6% | 80,0% |
| Espera na fila, µs/pedido | 257,0 | 299,7 |
| Execução, µs/pedido | 551,3 | 611,8 |
| Retorno, µs/pedido | 68,2 | 75,2 |
| Vida na fila, µs/pedido | 878,3 | 987,2 |
| Flush/coordenador, µs/lote | 533,7 | 589,9 |

As medianas das parcelas são independentes. A identidade dos tempos fecha
em cada intervalo; `writeback_ns` é anterior à fila, fora de `vida_ns`.
Foram 752121 sugestões nos três intervalos ativos de 32 clientes, sem erro.
Apesar dos lotes maiores, não houve redução observada de flush por lote
ou de vida na fila. Não se mediu a causa física no dispositivo de armazenamento.

**Decisão:** manter `SCHIPMY_DUR_WRITEBACK=0` como padrão. A opção fica
disponível para ensaios em outros dispositivos/cargas; esta medição não
justifica ativá-la no perfil geral nem no perfil 3/3/6.

Passaram build, empacotamento com dependências ELF e consumidor externo do
SDK, ordem síncrona, fila com a opção desligada, writeback normal e falha
forçada, integração C/SQL automática e decisão tardia Fleet nas portas
MySQL/PostgreSQL. Recuperação após queda passou com o pacote exato;
o controle `REDO=off` falhou como exigido, perdendo notas confirmadas e
restaurando linhas removidas. Nos dois hosts, o pacote medido passou nos
quatro casos de ordem: polling/futex × writeback normal/`EOPNOTSUPP`.

A auditoria confirmou 12 pontos, 72 estados, dados iguais nas oito tabelas
de 100 mil linhas dos três nós, CPU, contadores e decomposição dos tempos
em todos os workers. Sem falhas de flush, excedentes ou erros de sugestão
nos intervalos normais; journals privados sem os erros de I/O pesquisados.
O runner encerrou com sucesso. `verify.py` confirmou os 17 estados finais:
produção ativa, seis nós privados parados, cluster antigo e quatro cargas
inativos, preservando o estado encontrado no início desta etapa.
Comprovantes: `verification.json`, `remote-tests-*.log`,
`sync-writeback-20261018/{summary.csv,audit.json,queue-summary.json}`.

### Afinidade: hipótese descartada antes de otimizar

Uma instrumentação temporária comparou a máscara efetiva da thread de
flush com a máscara inicial do worker. O controle já usava a máscara
completa nos três nós: três CPUs em a/b e seis em c. O código explica esse
comportamento: `Srv_trans_cpu_de` devolve `-1` quando `Tdb_concorrente` está
ativo, preservando o paralelismo dos escritores; portanto, a thread não
é fixada ao núcleo da última transação nesse perfil.

O primeiro par chegou a ser medido e conferido, mas não fornece um A/B
válido de afinidade: a opção experimental não mudou a máscara efetiva.
O runner foi interrompido deliberadamente durante a partida do segundo
par; seu `finally` encerrou os nós privados e preservou o cluster antigo
parado. A opção e o diagnóstico temporários foram retirados dos fontes.
Fontes, pacote e retratos do protótipo foram preservados em
`build/fleet-bench/20261018-sync-cpu/`, com status de interrupção 143.
Não interpretar os dois pontos como ganho/regressão de desempenho.

### Tempos do coordenador de sincronização

`SCHIPMY_SINC_TEMPOS=1`, junto de `SCHIPMY_DUR_PERFIL=1`, habilita a
decomposição do tempo em `Srv_sinc_arquivo`. Padrão desligado. O retrato
`sincronizador sql|agente` conserva os sete contadores anteriores e agrega:

- `medidos`: chamadas concluídas com a nova coleta habilitada;
- `chamadas_ns`: tempo completo dessas chamadas, incluindo identificação
  do arquivo, cobertura, espera, flush e publicação do término;
- `espera_ns`: tempo acumulado nas tentativas de `FUTEX_WAIT` pelo arquivo;
- `futex_chamadas`: quantidade dessas tentativas, incluindo retornos
  imediatos, interrupções e expiração do prazo.

`ns` continua medindo os `fdatasync` reais. Com a coleta ligada e as
chamadas drenadas, `medidos = pedidos` e
`chamadas_ns >= ns + espera_ns`. O restante é calculado por subtração;
inclui identificação, atomicos, disputas pelo registro, wake e overhead
da própria coleta. Não mede exclusivamente CPU. Os tempos são somas de
parede por chamada, com possível sobreposição entre processos: não são
latência do cliente nem tempo serial do nó. Retratos em voo podem não
fechar as identidades; a coleta não zera os cumulativos.

Com a opção desligada, os quatro campos novos ficam zerados. O algoritmo
de sincronização, erros retornados, cobertura, relógio e barreiras são
os mesmos. O retrato é emitido em um único write por linha para evitar
intercalação entre workers; não altera ABI pública, banco ou protocolo.

`make synctimecheck` mantém o flush de d1 retido, termina o de d2 e lança
um terceiro commit em d1 por outro worker. Confere espera real pelo mesmo
arquivo, pelo menos 80 ms contabilizados, ordem de respostas, três linhas
confirmadas e identidades dos tempos em polling/futex. Os testes anteriores
continuam cobrindo a coleta desligada.

`scripts/fleet_bench_timing.py` compara coleta 0/1 com o mesmo pacote,
pool 3/3/6, escrita distribuída, 32 clientes e três pares alternados:
seis pontos, 90 s de recuperação dos SSDs, 5 s de aquecimento e 20 s de
medição. Writeback, janela e marco antecipado ficam desligados. A
concorrência foi escolhida por exercitar a fila consistentemente nas
etapas anteriores. `fleet_bench_sync_summary.py --timing` audita estados,
dados, CPU e contadores; `fleet_bench_queue_summary.py --timing` resume a
fila e `fleet_bench_timing_summary.py` decompõe o coordenador por papel.
O cluster antigo e suas cargas permanecem inativos, conforme encontrados.

#### Resultado dos tempos do coordenador (18/10/2026)

Concluídos os seis pontos em `root@subspace`/`root@schip`, três pares com
32 clientes e pool 3/3/6. Pacotes privados, mesmo binário/bibliotecas nas
duas variantes; SHA-256 do servidor:
`cdb1c0b6012e58792000d832df1100e4725b4a8b3bee237c507b5c906eae08d4`.
Fontes, pacotes, logs e auditores em
`build/fleet-bench/20261018-sync-timing/`.

Medianas da coleta desligada/ligada:

| Medida | Desligada | Ligada |
|---|---:|---:|
| TPS | 14318,18 | 14244,42 |
| CPU dos servidores, ms/tx | 0,473838 | 0,464747 |
| p95, ms | 3,62 | 3,55 |
| fdatasync real/tx, cluster | 0,766148 | 0,771117 |

Razões pareadas ligado/desligado de TPS:
`1,0003 / 0,9859 / 0,9977`; de CPU/tx:
`0,9581 / 1,0104 / 0,9941`; de fdatasync/tx:
`1,0307 / 1,0065 / 1,0167`. A variação de TPS é pequena diante do ruído
conhecido de ±8% do tempo de parede. CPU teve sinais mistos, e a contagem
de flushes por transação subiu nos três pares. Não tratar as diferenças
como ganho nem como prova de custo nulo da instrumentação; ela permanece
opcional, desligada por padrão.

Decomposição dos intervalos instrumentados, somando os três nós por papel.
Medianas das médias por amostra:

| Medida | SQL | Agente |
|---|---:|---:|
| Tempo completo, µs/chamada | 501,54 | 337,77 |
| fdatasync, µs/flush real | 345,14 | 175,32 |
| Espera em futex, µs/chamada | 371,76 | 186,32 |
| Restante, µs/chamada | 4,82 | 4,95 |
| Parcela em fdatasync | 25,03% | 43,37% |
| Parcela em futex | 74,03% | 55,16% |
| Parcela restante | 0,96% | 1,47% |
| Chamadas que encontraram flush em curso | 74,88% | 35,62% |
| Chamadas cobertas por flush de outro | 63,93% | 16,39% |

São tempos de parede acumulados de chamadas sobrepostas, não CPU nem
frações da latência SQL completa. As medianas são calculadas separadamente.
A espera inclui aguardar I/O útil iniciado por outro processo e o
escalonamento de quem espera; não é tempo que possa ser eliminado sem
preservar a cobertura das escritas. O restante também não é exclusivamente
CPU. As identidades dos tempos fecharam em cada intervalo.

O perfil por nó mostra heterogeneidade importante:

| Nó/host | fdatasync SQL, µs/flush | fdatasync agente, µs/flush |
|---|---:|---:|
| a / subspace | 546,82 | 546,61 |
| b / subspace | 532,85 | 537,12 |
| c / schip | 109,51 | 93,53 |

a/b compartilham `/dev/md2`, ext4; c usa `/dev/md1`, ext4. Esses tempos
incluem a chamada de sistema e seu escalonamento neste arranjo com duas
instâncias no mesmo host; não são um benchmark isolado dos dispositivos
nem identificam por si a causa da diferença.

Há ainda um limite inferior inferível dos contadores: como `esperas`
conta cada chamada uma única vez, pelo menos `max(0, esperas - cobertos)`
chamadas esperaram e depois precisaram executar seu próprio flush.
Na mediana, isso corresponde a 10,94% de todas as chamadas SQL (14,62%
das que esperaram) e 19,23% das chamadas do agente (54,00% das que
esperaram). É um limite inferior, não uma contagem direta dessa interseção.

**Parecer:** o próximo alvo é entender as esperas que ainda exigem novo
flush, a formação/cobertura dos lotes entre SQL e agente e o custo observado
do flush no subspace. O preparo/lookup não aparece como custo predominante.
Esses dados não autorizam relaxar o marco pós-escrita nem a confirmação
durável. A hipótese de afinidade foi descartada; nenhuma mudança de
política de flush foi promovida nesta etapa.

Passaram build, empacotamento com dependências ELF e consumidor externo do
SDK, ordem síncrona, fila com coleta desligada, novo teste de espera pelo
mesmo arquivo e pacote exato. Integração C/SQL automática e decisão tardia
Fleet passaram com a coleta ligada. Recuperação após queda passou; o
controle `REDO=off` falhou como exigido. Em cada host, o pacote medido
passou em polling/futex com a coleta desligada/ligada: oito casos remotos.

A auditoria confirmou seis pontos, 36 estados, dados iguais nas oito
tabelas de 100 mil linhas dos três nós, CPU, todos os workers e as
identidades do coordenador. Sem erros de sincronização, fallback direto
ou excedentes nos intervalos; journals privados sem os erros de I/O
pesquisados. O runner encerrou com sucesso. `verify.py` confirmou os 17
estados finais: produção ativa, seis nós privados parados, cluster antigo
e quatro cargas preservados inativos. Comprovantes em `verification.json`,
`remote-tests-*.log` e
`sync-timing-20261018/{summary.csv,audit.json,queue-summary.json,timing-summary.json}`.

### Desfecho das esperas e marco pós-escrita SQL/agente

O retrato do coordenador agora registra diretamente o desfecho de cada
chamada que encontrou flush em curso:

- `esperou_real`: esperou e terminou executando um flush próprio;
- `esperou_coberto`: esperou e terminou coberta por flush de outro;
- `esperou_erro`: esperou e terminou com erro;
- `espera_real_ns`, `espera_coberta_ns`, `espera_erro_ns`: tempos acumulados
  em futex das chamadas de cada categoria, com `SCHIPMY_SINC_TEMPOS=1`.

Uma chamada conta uma vez, mesmo se esperar vários flushes. A categoria é
o desfecho final; seu tempo inclui todas as tentativas de espera, não
somente a última. Os contadores de desfecho usam `SCHIPMY_DUR_PERFIL=1`;
com a coleta de tempos desligada, os três tempos novos ficam zerados.
Após drenar: `esperas = esperou_real + esperou_coberto + esperou_erro` e
`espera_ns = espera_real_ns + espera_coberta_ns + espera_erro_ns`.
Também valem `esperou_real <= reais` e `esperou_coberto <= cobertos`.
São contagens exatas; o limite inferior do ensaio anterior continua válido
para aqueles arquivos históricos que não continham essa classificação.

O candidato `SCHIPMY_SINC_POS_ESCRITA=1` captura o marco SQL logo depois
de `Tdb_commit` e `Tdb_sync_lista`, antes de soltar o dono e despertar
outros workers. Leva o marco à fila e ao fallback síncrono. Assim, um
flush iniciado depois das escritas, mas antes de o pedido chegar à thread,
pode ser reaproveitado. Zero é um marco válido, não um sinal de ausência.

A mesma opção configura no agente o gancho existente `Fleet_sinc_gancho`,
que captura o marco após as escritas, antes da fila do agente. O A/B testa
essa combinação SQL/agente; não atribui eventual resultado a apenas uma
das partes. `SCHIPMY_FLEET_SYNC_TICKET` continua disponível para configurar
isoladamente o comportamento anterior do agente.

O padrão da nova opção é desligado. Não acrescenta janela nem pausa,
e mantém a exigência `concluido > marco`, o erro grudado por arquivo,
a deduplicação pelo maior marco e a ordem de confirmação dos commits.
Não muda ABI pública, formato em disco ou protocolo; programas C que
usam o agente do servidor continuam funcionando sem alterações.

`make syncpostwritecheck` retém o primeiro dup do redo entre as escritas
e a fila, enquanto outro worker escreve e sincroniza o mesmo arquivo.
No controle, são dois flushes reais do redo; com o candidato, um. As duas
linhas e a ordem de resposta precisam ser preservadas. Um terceiro caso
injeta EIO no flush: ambos os commits devem ser recusados, sem reutilizar
o flush falho. O teste de espera com três commits, polling/futex e candidato
ligado confirma ainda o caso oposto: flush iniciado antes das novas
escritas continua insuficiente e exige outro flush.

`scripts/fleet_bench_postwrite.py` compara opção 0/1 no mesmo pacote,
pool 3/3/6, 32 clientes e três pares alternados, mantendo a coleta de fila,
tempos e desfechos ligada em ambos. São 90 s de recuperação dos SSDs,
5 s de aquecimento e 20 s de medição por ponto. Writeback, janela e a
opção isolada do agente ficam desligados. Os auditores de sincronização,
fila e tempos aceitam `--postwrite`; conferem seis pontos, dados, estados,
CPU e todas as identidades, incluindo a nova classificação das esperas.

#### Resultado do marco pós-escrita e dos desfechos (18/10/2026)

Seis pontos concluídos em `root@subspace`/`root@schip`, com 32 clientes,
pool 3/3/6 e três pares alternados. Binário/bibliotecas idênticos entre
variantes, extraídos em `pkg-postwrite`, sem instalação. SHA-256 do servidor:
`d119d42f6c18a48abe71d07e2848bc8876ea16d3af3772bca7260d2401802916`.
Fontes, pacotes, perfis e auditores em
`build/fleet-bench/20261018-sync-postwrite/`.

Medianas, controle → candidato:

| Medida | Controle | Candidato | Variação |
|---|---:|---:|---:|
| TPS | 14284,88 | 14096,22 | −1,3% |
| CPU dos servidores, ms/tx | 0,468153 | 0,482628 | +3,1% |
| p95, ms | 3,62 | 3,68 | |
| fdatasync real/tx, cluster | 0,757483 | 0,737825 | −2,6% |

Razões pareadas candidato/controle de TPS:
`1,0169 / 0,9925 / 0,9732`; de CPU/tx:
`0,9888 / 1,0098 / 1,0357`; de fdatasync/tx:
`0,9781 / 0,9766 / 0,9600`. As chamadas reais por transação caíram em todos
os pares. Isso mede chamadas de sistema, não quantidade de I/O físico no
dispositivo. TPS variou em sentidos diferentes, dentro do ruído conhecido
de ±8% do tempo de parede. Não houve ganho de vazão demonstrado; a CPU
também não melhorou consistentemente.

A classificação direta confirmou onde ocorre o reaproveitamento:

| Medida | SQL controle | SQL candidato | Agente controle | Agente candidato |
|---|---:|---:|---:|---:|
| Esperas que terminam em flush próprio | 15,37% | 15,31% | 53,20% | 23,63% |
| Esperas que terminam cobertas | 84,63% | 84,69% | 46,80% | 76,37% |
| Parcela do tempo em futex que termina em flush próprio | 5,74% | 5,84% | 22,80% | 7,23% |
| Todas as chamadas cobertas por outro flush | 64,29% | 63,60% | 16,77% | 33,19% |
| Flushes reais por transação SQL | 0,310910 | 0,317664 | 0,446573 | 0,418027 |

As duas primeiras linhas usam as chamadas que esperaram como denominador.
O restante do tempo de espera pertence às chamadas cobertas; sem erros
nestes intervalos. Medianas são calculadas separadamente. No SQL, a maior
parte da espera já termina aproveitando flush de outro processo, e apenas
cerca de 6% do tempo em futex pertence às chamadas que acabam fazendo
flush próprio. Não considerar toda a espera como trabalho desperdiçado.

O agente teve melhora no reaproveitamento, mas passou a fazer mais chamadas
ao coordenador: 0,536569 → 0,627458 por transação SQL. O tempo médio por
chamada caiu de 340,79 para 297,78 µs; já o tempo acumulado do coordenador
por transação SQL ficou semelhante, 184,97 → 185,93 µs. A deduplicação de
descritores por hook caiu de 2,444 para 2,091. Esses dados mostram que a
melhora por chamada não basta para demonstrar ganho do conjunto. Não
atribuem isoladamente a mudança de CPU a um desses mecanismos.

**Decisão:** manter `SCHIPMY_SINC_POS_ESCRITA=0` como padrão. O candidato
permanece disponível para avaliação: elimina um flush redundante no teste
determinístico e reduz chamadas reais no cluster medido, mas não justifica
ativação geral por desempenho. A próxima investigação deve considerar a
quantidade de chamadas/descritores que chegam ao agente já cobertos e a
formação dos lotes, preservando o marco pós-escrita; reduzir apenas a
espera observada não é um objetivo suficiente.

Passaram build, empacotamento com dependências ELF e consumidor externo do
SDK, ordem síncrona e assíncrona no controle, candidato com polling/futex,
reaproveitamento do redo e EIO. Recuperação após queda passou com o pacote
exato e candidato ligado; `REDO=off` falhou como exigido. Passaram decisão
tardia Fleet nas portas MySQL/PostgreSQL e integração C/SQL automática,
incluindo a execução com servidor e núcleo extraídos dos pacotes medidos.

Cada host passou nos sete casos remotos: controle/candidato no teste do
dup, EIO e ordem/espera com polling/futex nas duas variantes. São 14 casos,
usando o pacote exato. O flush iniciado antes das novas escritas continuou
exigindo outro flush; o erro de I/O não produziu confirmação nem crédito
de cobertura.

A auditoria confirmou seis pontos, 36 estados, dados iguais nas oito
tabelas de 100 mil linhas dos três nós, CPU, todos os workers e identidades
dos tempos e dos desfechos. Sem erros de sincronização, fallback direto,
excedentes ou erros de writeback nos intervalos normais; journals privados
sem os erros de I/O pesquisados. O runner encerrou com sucesso. `verify.py`
confirmou os 17 estados finais: produção ativa, seis nós privados parados,
cluster antigo e quatro cargas preservados inativos. Comprovantes em
`verification.json`, `remote-tests-*.log`, `local-package-fleet-auto.log`
e `sync-postwrite-20261018/{summary.csv,audit.json,queue-summary.json,timing-summary.json}`.

### Agrupamento de descritores na entrada da fila do agente

`SCHIP_FLEET_SYNC_JUNTA=1` habilita uma alternativa experimental na libschip;
o padrão continua desligado. O agente identifica os arquivos por dispositivo
e inode antes de enfileirar. Pedidos para um arquivo já pendente reaproveitam
o descritor retido, atualizam o maior marco pós-escrita e avançam a geração
do pedido inteiro. Um descritor novo só é duplicado quando o arquivo ainda
não está na fila. A thread não repete a identificação/deduplicação desse lote.
Não há janela de espera adicional.

A alternativa preserva a barreira de durabilidade: juntar descritores não
declara suas escritas duráveis. O callback continua exigindo sincronização
real ou cobertura comprovada pelo coordenador, e uma escrita posterior ao
início de um flush pode exigir outro. As gerações são publicadas depois de
todo o pedido entrar; faltando espaço ou falhando uma cópia, as cópias
temporárias são fechadas e o pedido segue pelo fallback síncrono existente,
sem alterar os marcos dos pedidos que já estavam na fila.

Com `SCHIP_FLEET_SYNC_STATS=1`, `grupos_sync` inclui `dups` e `juntos`.
No caminho agrupado, `dups` conta os descritores novos retidos por pedidos
enfileirados com sucesso e `juntos` os descritores de entrada reaproveitados.
No controle, `dups` conta as cópias bem-sucedidas, inclusive as fechadas antes
de um eventual fallback. Em um intervalo drenado sem fallback/erros,
`fds = dups + juntos`; no candidato, `dups = hooks`. Esses contadores
medem trabalho da fila; `hooks` pode terminar em cobertura sem `fdatasync`.

`make fleetsyncqueuecheck` testa ambos os caminhos, ganchos com e sem
marcos, janela desligada/ligada, propagação de EIO, máximo marco por arquivo,
1.024 aliases, reutilização de número de descritor e rollback de cópia
parcial sob `EMFILE`, incluindo ausência de vazamento e preservação da
geração e dos marcos anteriores.

O A/B desta etapa usa `scripts/fleet_bench_junta.py`: mesmo pacote, 32
clientes, três pares alternados, workers 3/3/6, marco pós-escrita ligado em
ambas as variantes, janela artificial desligada e perfis idênticos.
CPU vem de `/proc/PID/stat`, conferida com cgroups. Os resultados ficam
em `build/fleet-bench/20261018-sync-junta`; o runner mantém produção ativa
e preserva o cluster antigo e suas cargas inativos.

#### Resultado do agrupamento na entrada

Pacote medido nos dois hosts: servidor SHA-256
`8d8a3314609f5e655bf10af4fe7ad30a7bf3eced7cd8a6c69d8ec7b4199781c4`.
Foram seis pontos com 32 clientes, três pares alternados, mesmo pacote e
mesmos perfis. O ambiente efetivo dos três serviços foi conferido para
as duas variantes. Medianas, com o agrupamento desligado → ligado:

| Medida | Controle | Agrupado | Variação |
| --- | ---: | ---: | ---: |
| TPS | 14.381,80 | 14.223,12 | −1,1% |
| CPU ms/transação SQL | 0,447341 | 0,467524 | +4,5% |
| CPU média do cluster, em núcleos | 6,333 | 6,563 | +3,6% |
| p95, ms | 3,62 | 3,62 | igual |
| Descritores duplicados/transação SQL | 1,319365 | 0,632173 | −52,1% |
| Callbacks do agente/transação SQL | 0,636637 | 0,632173 | −0,7% |
| `fdatasync` real/transação SQL, três nós | 0,755922 | 0,743132 | −1,7% |

O consumo médio de CPU usa o tempo de CPU dos processos dividido pelo
intervalo real entre snapshots em cada host, somado para os três nós;
não usa o tempo de parede do cliente como substituto de CPU. As razões
candidato/controle de TPS nos três pares foram 1,0058 / 0,9976 / 0,9731;
as de CPU por transação, 0,9974 / 1,0380 / 1,0655. A redução de cópias por
transação ocorreu nos três pares: razões 0,4799 / 0,4755 / 0,4799.

O agrupamento antecipado elimina cópias e fechamentos redundantes, mas
continua chamando o coordenador para cada arquivo único retirado. A rodada
não demonstrou ganho de TPS sem aumentar CPU, e a opção permanece
**desligada por padrão**. Os tempos totais no coordenador por transação
também não caíram: SQL 434,39 → 437,03 µs; agente 181,19 → 183,29 µs.

As chamadas do agente que terminaram por cobertura caíram de 0,207113 para
0,180140 por transação SQL, mas isso não representa eliminação desse mesmo
volume de chamadas: o total quase não mudou, e as sincronizações reais do
agente subiram de 0,429610 para 0,453064. No SQL, as reais caíram de
0,326312 para 0,291959. O agrupamento alterou a distribuição do trabalho
entre SQL e agente; contar apenas menos desfechos cobertos daria uma
conclusão enganosa. O próximo alvo é reduzir o total de callbacks e o
trabalho no caminho da aplicação, mantendo a comprovação de cobertura e
as barreiras por geração.

Passaram os 21 casos remotos em cada host: 14 casos da fila real e sete
de ordem, marco pós-escrita e EIO. O teste da fila inclui o fallback
síncrono real sob falha parcial de duplicação. Passaram também as oito
suítes locais com o pacote medido: ordem síncrona/assíncrona, espera que
exige novo flush, reaproveitamento e EIO, queda com redo, controle
`REDO=off` com falha obrigatória, decisão tardia Fleet MySQL/PostgreSQL
e integração C/SQL automática.

A auditoria confirmou 36 estados, conteúdo das oito tabelas de 100 mil
linhas em todos os nós, CPU por processo/cgroup e identidades dos
contadores, inclusive `fds = dups + juntos` e `dups = hooks` no candidato.
Não houve erro de sincronização nem fallback direto nos intervalos
medidos. O runner terminou com sucesso e os 17 estados finais foram
conferidos: quatro serviços de produção ativos, seis nós privados
parados e os sete serviços do teste antigo preservados inativos.

Comprovantes em `build/fleet-bench/20261018-sync-junta/verification.json`,
`local-tests.json`, `remote-tests-*.log`, `effective-env-junta*.json`
e `sync-junta-20261018/{summary.csv,audit.json,grouping-summary.json,queue-summary.json,timing-summary.json}`.

### Dispensa de callbacks por prova de durabilidade

`SCHIPMY_FLEET_SYNC_PROVA=1` registra a nova fonte opcional
`Fleet_sinc_observa` da libschip. O padrão é desligado. A fonte associa
dispositivo/inode a dois registros somente de leitura do coordenador:
marco de início do último flush concluído com sucesso e erro persistente.
O cache de até 64 associações guarda os endereços, e não um resultado de
sucesso. O agente identifica o arquivo pelo descritor retido do lote e
relê os dois registros atomicamente a cada consulta.

O callback só é dispensado se o marco concluído for **estritamente maior**
que o maior marco de escrita daquele arquivo no lote, sem erro observado.
O erro é lido antes e depois da prova. Igualdade, flush em andamento,
fonte indisponível/incompleta e cache cheio seguem para o callback normal.
Erro persistente observado é propagado ao lote. Os registros não podem
ser reciclados para outro arquivo e devem permanecer válidos até o fim
do agente; o coordenador do schipmyserver já atende esse contrato.

Um lote ainda precisa concluir todos os seus arquivos antes de publicar
a geração. O fallback síncrono continua usando o callback. A opção não
altera protocolo, formato em disco ou a associação automática C/SQL;
acrescenta uma API opcional em `dbfleet.h`/`libschipfleet.a`. Consumidores
que não registram a fonte seguem pelo caminho anterior.

`grupos_sync` acrescenta `vistas` (tentativas de obter registros),
`dispensados` (provas que evitaram o callback) e `vista_erros` (erros
persistentes propagados diretamente). `hooks` continua contando somente
callbacks realmente executados e deve coincidir com os pedidos do
coordenador no papel agente. Para avaliar a demanda original por arquivo,
use `hooks + dispensados + vista_erros`, além de normalizar tudo pelo
total de transações SQL; menos callbacks cobertos remanescentes, por si
só, não mede a economia.

`make fleetsyncqueuecheck` cobre 38 casos: 14 de fila/duplicação e 24 de
prova, nos dois caminhos de agrupamento. Inclui máximo marco por arquivo,
igualdade e flush antigo, registro indisponível/incompleto, cache cheio,
atualização do marco em cache, erro posterior a um sucesso e lote com
arquivos cobertos e não cobertos. Cobertura parcial não confirma o lote;
EIO não avança sua geração.

O A/B usa `scripts/fleet_bench_prova.py`, 32 clientes e três pares
alternados, workers 3/3/6, mesmo pacote e perfis. Ambas as variantes usam
marco pós-escrita, sem janela artificial e com agrupamento antecipado
desligado. A prova é a única opção alterada. Artefatos ficam em
`build/fleet-bench/20261018-sync-prova`.

#### Resultado da prova direta

O pacote medido nos dois hosts usa o servidor SHA-256
`62ebec256254ddf7063ed00dd20ead1ed8482c07b7b59d232b3b17d9f75b06d0`.
Medianas dos três pares, controle → prova ligada:

| Medida | Controle | Prova ligada |
| --- | ---: | ---: |
| TPS | 14.307,89 | 14.311,31 |
| CPU ms/transação SQL | 0,462758 | 0,468658 |
| CPU média do cluster, em núcleos | 6,533 | 6,612 |
| p95, ms | 3,55 | 3,62 |
| Callbacks do agente/transação SQL | 0,624922 | 0,614822 |
| Callbacks cobertos sem espera/transação SQL | 0,0119503 | 0,000006985 |
| Callbacks dispensados pela prova/transação SQL | 0 | 0,0120070 |
| `fdatasync` real/transação SQL, três nós | 0,734609 | 0,737225 |

A prova dispensou 99,94% das oportunidades de cobertura imediata do
candidato, contando `dispensados / (dispensados + cobertos -
esperou_coberto)`. O pequeno resíduo pode obter cobertura entre a consulta
da prova e a entrada no callback; continua protegido pelo coordenador.
A demanda dispensada corresponde a 1,92% dos arquivos únicos dos lotes.
Os callbacks realmente executados por transação caíram 1,62%, enquanto
a demanda lógica, incluindo os dispensados, ficou próxima:
0,624922 → 0,626829 por transação. Isso distingue eliminar callbacks de
mudar apenas o desfecho observado por eles.

No primeiro controle, 56.364 dos 59.612 callbacks cobertos precisaram
esperar: 94,55%. O candidato dispensou 3.401 callbacks nesse par e só
dois callbacks remanescentes encontraram cobertura sem esperar. A maioria
dos callbacks não pode ser dispensada na consulta inicial: precisa de um
flush ainda não concluído. Retirá-los sem outro mecanismo de espera
enfraqueceria a durabilidade; deslocar a espera não a elimina.

O ganho de TPS mediano foi só 0,024%. As razões candidato/controle nos
pares foram 1,00024 / 1,00055 / 0,99827. A mediana de CPU por transação
subiu 1,27%, mas as razões pareadas variaram: 1,01275 / 1,00020 / 0,96380.
Essas medições não demonstram ganho de TPS sem aumento de CPU nem uma
regressão uniforme de CPU. Os tempos totais por transação no coordenador
permaneceram próximos: agente 182,70 → 182,88 µs; SQL 437,51 → 438,67 µs.
`SCHIPMY_FLEET_SYNC_PROVA` permanece **desligada por padrão**. A economia
funcional está demonstrada; o próximo trabalho deve medir e atacar a
aplicação/agrupamento e as esperas necessárias, em vez de atribuir o custo
total aos poucos callbacks já cobertos na entrada.

Passaram 38 casos da fila/prova e sete casos de ordem/marco/EIO em cada
host: 90 casos remotos. Passaram as oito suítes locais usando o pacote
medido, incluindo recuperação após queda, controle `REDO=off` com falha
obrigatória, decisão tardia Fleet MySQL/PostgreSQL e integração automática
C/SQL. O empacotamento validou 21 pacotes, dependências ELF e consumidor
externo. Um consumidor separado também compilou e executou a nova API
usando o header e a biblioteca Fleet do SDK empacotado.

A auditoria confirmou seis pontos, 36 estados, oito tabelas de 100 mil
linhas iguais nos três nós, CPU por processo/cgroup, todos os workers e
as identidades dos contadores de fila, espera e prova. Não houve erro de
sincronização, erro de prova ou fallback direto nos intervalos medidos.
O ambiente efetivo das duas variantes foi conferido. O runner terminou
com sucesso; os 17 estados finais mostram quatro serviços de produção
ativos, seis nós privados parados e sete serviços antigos preservados
inativos. O protocolo e o formato em disco permanecem inalterados.

Comprovantes em `build/fleet-bench/20261018-sync-prova/verification.json`,
`local-tests.json`, `local-unit.log`, `sdk-proof.c`, `remote-tests-*.log`,
`effective-env-prova*.json` e
`sync-prova-20261018/{summary.csv,audit.json,coverage-summary.json,queue-summary.json,timing-summary.json}`.
