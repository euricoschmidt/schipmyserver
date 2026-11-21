<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# schipmyserverd — Manual técnico e de utilização

Servidor que fala o **protocolo cliente MySQL** sobre a SchipDB. Qualquer
cliente MySQL — `mysql`, DBeaver, Workbench, Grafana, Metabase, Zabbix,
conectores JDBC/Go/Python — abre uma conexão e enxerga um servidor MySQL.

Este documento registra **o que existe**, como usar, e o que foi medido. Onde
houver número, ele vem de um alvo de teste que pode ser reexecutado — os
comandos estão em cada seção. Onde houver limite, ele está escrito como limite,
não como detalhe.

**Estado em 2026-09-06 — compat15:** pacote instalado e verificado no subspace.
A [auditoria atual](references/7585e95a-compat_audit.md) reúne a evolução, as suítes,
as exceções e as pendências; as contagens antigas deste manual são históricas.
Compatibilidade SQL total ainda não está concluída.

> **Sobre licença.** Não há uma linha de código do MariaDB aqui. O protocolo é
> especificação pública, reimplementada do zero. Por isso não existe o conflito
> entre a licença proprietária da SchipDB e a GPLv2 do servidor MariaDB, que
> apareceria se isto fosse um *storage engine* plugado no `mysqld`.

---

## Índice

1. [Arquitetura](#1-arquitetura)
2. [Instalação e execução](#2-instalação-e-execução)
3. [Autenticação e privilégios](#3-autenticação-e-privilégios)
4. [Dialeto SQL](#4-dialeto-sql)
5. [NULL persistente](#5-null-persistente)
6. [Transações e travamento](#6-transações-e-travamento)
7. [Triggers](#7-triggers)
8. [Importar um dump MySQL](#8-importar-um-dump-mysql)
9. [Desempenho](#9-desempenho)
10. [Dialeto PostgreSQL](#10-dialeto-postgresql)
11. [Dialeto MSSQL (T-SQL)](#11-dialeto-mssql-t-sql)
12. [Testes](#12-testes)
13. [Limitações conhecidas](#13-limitações-conhecidas)
    - [13.1 Já corrigidos](#131-já-corrigidos--ficam-registrados-porque-mudaram-comportamento)
14. [Referência rápida](#14-referência-rápida)

---

## 1. Arquitetura

Camadas, de fora para dentro. A separação não é decorativa: cada uma pode ser
lida e testada sem a de baixo.

| arquivo | papel |
|---|---|
| `src/myproto.h/.c` | Protocolo MySQL puro: enquadramento de pacote, handshake v10, autenticação, result sets em texto e binário, TLS. **Não conhece a SchipDB.** |
| `src/pgproto.h/.c` | Protocolo PostgreSQL puro: mensagens Frontend/Backend, SCRAM, protocolo estendido (`Parse`/`Bind`/`Execute`). |
| `src/tdsproto.h/.c` | Protocolo TDS 7.4 puro (MSSQL): pacotes TDS, Pre-Login, Login7, desofuscação de senha, tokens e result sets tabulares. |
| `src/tdswire.c` | Fachada Srv_wire para TDS: normalização de T-SQL (colchetes, [dbo]., TOP, N'literal', LEN, ISNULL, transações). |
| `src/tdsmeta.c` | Emulação de escalares MSSQL 2022 (@@VERSION, SERVERPROPERTY, etc.) e catálogos (sys.tables, INFORMATION_SCHEMA). |
| `src/myauth.h/.c` | Contas unificadas, privilégios, roles, limites de recursos, TLS por conta (compartilhado entre MySQL, PostgreSQL e MSSQL). |
| `src/myintro.h/.c` | `SHOW`, variáveis de sessão, `SELECT @@var`. **Independente de banco.** |
| `src/mycli.h/.c` | Shell SQL local: abre a engine no processo e escreve JSON, sem rede ou protocolo MySQL. |
| `src/mymeta.h/.c` | Catálogo: `SHOW DATABASES/TABLES/COLUMNS/INDEX`, `DESCRIBE`, `information_schema`. |
| `src/mystmt.h/.c` | Prepared statements (`COM_STMT_*`), protocolo binário de linha. |
| `src/myddl.c`, `mydml.c`, `myimport.c` | Importador de dump MySQL (DDL → metadados SchipDB, DML → carga). |
| `src/schipmyserverd.c` | `main`, pre-fork, laço de comandos, epoll multi-worker, transações e listeners. |

O motor SQL propriamente dito vive na **libschip** (`lib/libschip/src/dbsql.c`
e `dbtrigger.c`). Este servidor é uma fachada de protocolo: quem executa é a
engine, e por isso os recursos descritos nas seções 4 a 7 valem também para
quem usa a libschip embarcada em C, sem servidor nenhum.

`CREATE DATABASE nome` e `CREATE SCHEMA nome` criam um catálogo SchipDB vazio;
`IF NOT EXISTS` é aceito. `CREATE` e `ALTER DATABASE` aceitam
`CHARACTER SET utf8mb4` e `COLLATE utf8mb4_general_ci`, persistidos no schema.
`SHOW CREATE DATABASE` e `SHOW DATABASES LIKE` também são suportados. `DROP
DATABASE` e `DROP SCHEMA` removem o catálogo inteiro, e aceitam `IF EXISTS`.
O banco passa a existir imediatamente em `SHOW DATABASES`, mas não é
selecionado automaticamente: use `USE nome`. Depois,
`CREATE TABLE` usa `Tdb_schema_addtable()`, que persiste a tabela e seus campos
com `Tdb_write_dataset()`.

Cada worker que abre um banco mantém um lock compartilhado em
`.schipmyserver.lock`. `DROP DATABASE` exige o lock exclusivo e falha com
`database 'nome' is in use` enquanto qualquer outra conexão ainda usa o banco;
assim nunca remove arquivos mapeados por outro processo.

### Modelo de processos

Pre-fork, nunca threads. Cada worker roda um **laço de eventos** (`epoll`) e
atende **várias conexões ao mesmo tempo**: uma sessão ociosa não segura um
processo, ela é só um descritor armado no `epoll` daquele worker.

Consequência prática: `-w` **não** é o teto de clientes conectados. É o grau
de paralelismo real, e por isso o padrão é **um worker por núcleo de CPU**
(`sysconf(_SC_NPROCESSORS_ONLN)`, com 4 como recurso se a contagem falhar) —
o mesmo raciocínio do `worker_processes auto` do `nginx`. O binário aceita de
1 a **1024**; `SCHIPMY_WORKERS` no `/etc/schipmyserverd.conf` vem comentado,
então a instalação limpa usa o número de núcleos.

`SCHIPMY_PG_WORKERS=N` reserva N desses workers exclusivamente para a porta
PostgreSQL; os demais atendem MySQL, socket Unix e MSSQL. O padrão é `auto`:
com PG e outro protocolo ativos e pelo menos dois workers, metade fica para
PG. Com um único protocolo, todo o pool continua disponível. `0` força pool
compartilhado. Um N explícito exige a porta PostgreSQL ativa e N menor que o total.
Use essa divisão para impedir que consultas MySQL longas bloqueiem sessões
PostgreSQL persistentes no mesmo worker. O total de processos não aumenta;
transações entre as portas continuam usando o mesmo banco e agente Fleet.

Essa divisão isola os protocolos; não reserva um worker por banco. Consultas
síncronas longas ainda podem atrasar outras conexões do mesmo grupo. Para
cargas MySQL de empresas diferentes com exigência de isolamento de CPU e
latência, dimensione instâncias e recursos separados; aumentar o número de
conexões não elimina uma consulta longa dentro de um worker.

Desde 0.5.18, as marcas de concorrência são registradas por nome completo do
banco e tabela. Hashes coincidentes recebem identidades diferentes, inclusive
para DDL. O registro comporta 32.768 identidades durante a vida do processo;
identidades não são recicladas ao remover bancos ou tabelas. Se esgotado,
requisições que exigem identidades novas recebem erro explícito de recurso,
mantendo as já registradas
utilizáveis e preservando o isolamento. Planeje reinício controlado para
recuperar entradas em ambientes com muita criação e remoção de objetos.

O perfil funcional usa `SCHIPMY_GROUP_COMMIT=off`, também padrão no código.
A durabilidade continua independente, com `SCHIPMY_SYNC_ON_COMMIT=1`.

Pools de conexão (JDBC, DBeaver, Zabbix) seguram conexões ociosas de
propósito, e isso deixou de custar um processo por conexão ociosa. No pacote
`.deb`, `LimitNOFILE` é 65536 e `TasksMax` é 2048.

A admissão e a autenticação, incluindo TLS, avançam pelo `epoll`. Cada worker
aceita até 32 sockets por passagem quando trabalha sozinho. Com vários
workers, aceita um socket e reposiciona o listener exclusivo na fila de
espera do kernel, para distribuir pools persistentes sem despertar todos
os workers para cada conexão. Cada worker mantém no máximo 256 autenticações
pendentes, com prazo absoluto de 10 segundos, verificado no retorno ao laço
de eventos. Ao atingir esse limite, suspende
a aceitação até liberar uma vaga; sessões já autenticadas continuam atendidas.
Esse limite **não** é o número máximo de sessões autenticadas.

`SCHIPMY_BACKLOG` configura a fila de escuta, com padrão 4096 e valores de
1 a 65535; o kernel ainda aplica seu próprio limite. A tabela compartilhada
de `SHOW PROCESSLIST` comporta 16384 sessões. Acima disso, a conexão continua
funcionando, mas pode não aparecer na listagem nem ser alcançada por `KILL`.
Descritores, memória e capacidade de execução continuam limitando a carga real.

Os buffers começam pequenos e crescem conforme o uso. Durante uma consulta,
se o cliente deixar de consumir uma resposta grande, os bytes ainda não
enviados passam para arquivo temporário sem nome, removido ao terminar ou
fechar a conexão. Clientes que acompanham a resposta não usam esse arquivo.
A execução SQL e a escrita/leitura do arquivo continuam síncronas; portanto
consultas caras ou armazenamento lento ainda podem ocupar o worker. O volume
temporário depende da resposta pendente e não tem um teto próprio configurável.

`make queuecheck` verifica admissão, prazo sob tráfego, autenticação TLS
fragmentada e entrega integral de respostas de 64 MiB em MySQL e PostgreSQL,
com e sem TLS, mantendo uma segunda sessão ativa no mesmo worker.

O que continua sendo estado **local do processo** é o banco aberto, a
transação e os statements preparados — por isso uma conexão fica presa ao
worker que a aceitou até fechar, e uma transação aberta ainda ocupa aquele
worker (ver `SCHIPMY_LOCK_WAIT` na seção de transações).

---

## 2. Instalação e execução

```sh
make examples
make check
# Instruções completas em INSTALL.md.
```

### Pacote Debian e serviço systemd

Em Debian/Ubuntu, o pacote do daemon depende das bibliotecas Schip separadas.
O empacotador gera o conjunto em `../build/debs`, verificando dependências e
ABIs. O APT instala as bibliotecas em `/usr/lib/schip` e o daemon em `/usr/sbin`.

```sh
./install.sh
make examples
make check
# Instruções completas em INSTALL.md.
```

No repositório público, use os pacotes de `debs/` com
`./install.sh`. Não é necessário acessar as fontes privadas.

O serviço inicia como o usuário sem privilégios `schipmyserver`, escuta na
porta **3316** e no socket Unix
`/run/schipmyserver/schipmyserver.sock`, e grava os bancos em
`/var/lib/schipmyserver`. A configuração é `/etc/schipmyserverd.conf` (modo
`0600`): ajuste `SCHIPMY_PASSWORD`, `SCHIPMY_SOCKET`, workers, banco padrão e
raiz de dados ali; depois aplique com:

```bash
sudo systemctl restart schipmyserverd
mysql --protocol=tcp -h127.0.0.1 -P3316 -uroot -p mysql
mysql --protocol=socket --socket=/run/schipmyserver/schipmyserver.sock -uroot -p mysql
```

`SCHIPMY_WORKERS` vem **comentado** no arquivo instalado: sem ele, o daemon
usa um worker por núcleo de CPU. Esse número é o paralelismo, não o teto de
sessões — cada worker atende várias conexões pelo laço de eventos. Para
conferir uso real, compare `Threads_connected` e `Max_used_connections` em
`SHOW GLOBAL STATUS`.

Para desinstalar o binário mantendo os dados, use `sudo apt remove
schipmyserver`; a raiz de dados não é removida automaticamente.

### Shell SQL local, sem TCP

O pacote instala `/usr/bin/schipmycli` como link simbólico para o mesmo ELF de
`schipmyserverd`. O `main()` testa `basename(argv[0])`: pelo nome
`schipmyserverd` inicia o daemon; pelo nome `schipmycli` abre a DbSchip no
próprio processo. Também existe a forma explícita `schipmyserverd --cli`, útil
no depurador.

```bash
sudo -u schipmyserver schipmycli -d zabbix
SchipDB [zabbix]> SELECT COUNT(*) FROM events;
{"cols":["count"],"rows":[{"count":12345}],"count":1}
SchipDB [zabbix]> quit
```

O prompt só aparece quando entrada e saída são terminais. Em pipe ou arquivo,
a saída é JSONL — um documento JSON por statement:

```bash
echo 'SELECT * FROM hosts LIMIT 2;' |
  sudo -u schipmyserver schipmycli -d zabbix | jq .

sudo -u schipmyserver schipmycli -d zabbix -c \
  'SELECT COUNT(*) FROM history'

sudo -u schipmyserver schipmycli -d zabbix < consultas.sql
```

São aceitos SQL multilinha, vários statements por linha, `;` dentro de strings,
`USE banco`, `BEGIN`, `COMMIT`, `ROLLBACK`, `exit`, `quit`, `\q` e Ctrl+D. A
raiz vem de `-r`, de `SCHIP_DBROOT` ou de `SCHIP_DBROOT` em
`/etc/schipmyserverd.conf`, nessa ordem.

Esse modo não faz handshake nem autenticação MySQL: o controle de acesso é a
permissão Unix dos arquivos. No pacote, os dados pertencem ao usuário
`schipmyserver`, por isso os exemplos executam o CLI com esse usuário. Acesso
simultâneo com o daemon usa o mesmo lock compartilhado do banco.

```text
uso: schipmycli [-r raiz] [-d banco] [-c SQL] [banco]
```

### Opções

```
uso: schipmyserverd [-p porta] [-P porta] [-M porta] [-S socket] [-w workers] [-s senha]
                    [-v versao] [-d banco] [-1] [-C cert -K chave [-A ca]]

  -p porta    ativa MySQL nesta porta (ou SCHIPMY_PORT)
  -P porta    ativa PostgreSQL nesta porta (ou SCHIPMY_PG_PORT)
  -M porta    ativa MSSQL nesta porta (ou SCHIPMY_MSSQL_PORT)
  -S arquivo  socket Unix local opcional (ou SCHIPMY_SOCKET)
  -w N        número de workers do pre-fork
  -s senha    senha exigida; vazia aceita conexão sem senha
  -v versao   string de versão anunciada
  -d banco    banco default (o cliente pode trocar com USE); ignorado se
              nao existe ou a conta nao o ve
  -C arquivo  certificado PEM do servidor
  -K arquivo  chave privada PEM do servidor
  -A arquivo  CA PEM opcional para certificados de cliente
  -1          um único processo, sem fork (útil sob gdb)
```

`SCHIPMY_PORT` ativa MySQL, `SCHIPMY_PG_PORT` ativa PostgreSQL e `SCHIPMY_MSSQL_PORT`
ativa MSSQL (TDS 7.4); se as três estiverem preenchidas, os três protocolos sobem
simultaneamente na mesma instância. `-p`, `-P` e `-M` têm precedência sobre o ambiente.
A senha também pode vir de `SCHIPMY_PASSWORD`, e o caminho do socket de `SCHIPMY_SOCKET`.
A raiz dos bancos vem de `SCHIP_DBROOT` (default `/schip`).

No pacote, `/etc/schipmyserverd.conf` habilita MySQL em `3316`, PostgreSQL em `5416`
e MSSQL em `1416` por padrão.

### Subir e conectar

```bash
schipmyserverd -p 3306 -s segredo -d meubanco &
mysql --protocol=tcp -h127.0.0.1 -P3306 -uteste -psegredo meubanco
mysql --protocol=socket --socket=/tmp/schipmy.sock -uteste -psegredo meubanco
```

Clientes que exigem `caching_sha2_password` precisam de
`--default-auth=mysql_native_password`. O servidor devolve uma mensagem
dizendo isso, em vez de um erro de senha confuso.

### Cluster multi-master (Fleet)

O Fleet funciona e passou no teste longo do cluster de teste, mas **ainda não
está liberado para produção**. Desenho, histórico e pendências estão em
[fleet.md](fleet.md), seção "Situação atual". Cada nó é um `schipmyserverd`
normal, com uma variável a mais:

O agente é fornecido pelo módulo opcional `libschipfleet.a` da libschip
(`dbfleet.h`). O módulo também oferece `Fleet_trans_liga`: um handle C
associado em consumidor controlado pre-fork certifica suas transações
explícitas em `Tdb_commit`. São obrigatórios os callbacks de coordenação de
leitura, contagem de transações e BF. Programas C independentes podem usar
`Fleet_cliente_abre/fecha` com `SCHIPMY_FLEET_LOCAL=/caminho/absoluto/fleet.sock`
no servidor, mesmo UID e mesma raiz. O endpoint agora é publicado por padrão
em `<raiz>/fleet.sock`; a variável permite escolher outro caminho. Há até oito vagas por nó; um handle por
processo. Antes de reiniciar o nó, feche os clientes externos que conservam
arquivos mapeados. Contrato: `lib/libschip/manual/FLEET.md`.
Testes: `make fleetccheck` (C/SQL pre-fork), `make fleetlocalcheck` (executáveis
independentes) e `make fleettranscheck` (decisões e falhas).

Programas existentes que usam a libschip compartilhada passam a ser associados
automaticamente em `Tdb_open`, após atualizar as bibliotecas e reiniciar o
processo. O módulo runtime `libschipfleet_auto.so` deve acompanhar a libschip.
`Tdb_write/rewrite/delete/replace/upsert` sem BEGIN recebem uma transação
implícita; BEGIN/COMMIT/ROLLBACK explícitos conservam seus limites. O mesmo
agente certifica as escritas C e SQL. `Tdb_close` encerra a associação automática.
Raízes sem Fleet mantêm o acesso local; raízes marcadas como Fleet recusam
abertura se o agente ou módulo estiver indisponível. Binários estáticos exigem
religação; escrita por Tflat/mmap não passa por esse mecanismo. Apenas tabelas
já elegíveis para writeset participam. `make fleetautocheck` valida esse caminho
sem chamadas Fleet no programa C, incluindo escrita simultânea com SQL.

A API C também fornece `Fleet_trans_posicao(db)`, após um commit confirmado,
e `Fleet_trans_espera(db, posicao, prazo_ms)`, no destino e fora de transação.
A espera termina quando o nó aplicou a posição recebida; timeout devolve
erro sem invalidar o nó. A leitura seguinte usa o isolamento normal do SQL
ou as travas do motor. As portas SQL não esperam posições automaticamente.

Para um cluster formado apenas por programas C, o SDK fornece
`schipfleetd -r RAIZ -S SOCKET -f CONFIG [-n CLIENTES]`. Ele hospeda o
mesmo agente sem portas SQL e exige bancos/esquemas previamente
provisionados; não executa DDL. Instalação: pacote `libschip`.
Contrato completo em `/usr/share/doc/libschip/FLEET.md` após instalar.
`make fleethostcheck` verifica três hospedeiros nativos e clientes C.

```bash
SCHIPMY_FLEET="eu=0;lider=0;membros=10.0.0.1:5260,10.0.0.2:5260,10.0.0.3:5260;certs=/etc/fleet" \
  schipmyserverd -w 3 -p 3306 -P 5432
```

- `eu` é a posição deste nó em `membros`. `lider` é o líder da partida; depois disso, o líder é eleito.
- `certs` tem `ca.crt` e o `N.crt`/`N.key` de cada nó. Os agentes conversam por TLS 1.3 e só aceitam os certificados dessa lista.
- Os nós partem do **mesmo** diretório de dados, copiado antes da primeira partida. Depois disso, um nó que perde o estado volta sozinho por cópia de outro.
- A escrita vale em qualquer nó e por qualquer porta. Conflito entre nós devolve 1213. Tabela sem chave primária ou única não replica: o COMMIT é recusado.
- O Fleet replica **o servidor inteiro**, não bancos escolhidos. Escrita pela libschip participa quando o handle está associado ao Fleet; escrita C comum continua fora do cluster. São necessários 3 nós, para que a maioria sobreviva a uma queda.
- O diretório de um membro (com `fleet.local`, `fleet.membro` ou `fleet.no.lock`) só abre bancos através do agente. Um servidor subido nele sem `SCHIPMY_FLEET` recusa a abertura com **1047** (PG `57P03`) e a mensagem "belongs to a Fleet cluster", para que nada seja gravado por fora do cluster. Manutenção offline usa o `dbschip-admin`.

Para a carga ir a um nó, ele precisa estar sincronizado. O estado vem por
`SHOW STATUS LIKE 'fleet_%'`:

- `fleet_pronto`: ON quando o nó está sincronizado e pode receber carga.
- `fleet_papel`, `fleet_lider` e `fleet_termo`: o papel deste nó, quem é o líder e o termo da eleição.
- `fleet_vivos` e `fleet_quorum`: quantos nós estão vivos e se há maioria.
- `fleet_atraso_aplicacao`: quanto este nó está atrás na aplicação.
- `fleet_doando`, `fleet_alcancando` e `fleet_divergente`: se o nó está doando cópia, alcançando os outros ou fora de serviço por divergência.

Variáveis opcionais:

| variável | efeito |
|---|---|
| `SCHIPMY_FLEET_DOADOR=n` | nó preferido para doar a cópia a quem volta |
| `SCHIPMY_FLEET_COPIA_AUTO=0` | o nó divergente fica fora de serviço até alguém agir, em vez de pedir cópia sozinho |
| `SCHIPMY_FLEET_RETEM=n` | quantas posições do log o líder guarda além do nó vivo mais lento (padrão 2.000.000) |
| `SCHIPMY_FLEET_RASTRO=dir` | grava em `dir/rastro.txt` uma linha por decisão, para diagnóstico (cerca de 1 GB por dia sob carga) |
| `SCHIPMY_FLEET_STDERR=1` | mensagens do agente no stderr, em vez do syslog |

---

## 3. Autenticação e privilégios

**Autenticação é recurso de banco, não remendo de compatibilidade.** As contas
são persistentes e o handshake consulta o mesmo catálogo que o SQL manipula.

### Onde ficam

Catálogo do banco, sob a raiz de dados — não é configuração do daemon:

| arquivo | conteúdo |
|---|---|
| `mysql/sets/global_priv.auth` | conta `usuario@host`, plugin, hash stage2, privilégios globais, bloqueio |
| `mysql/sets/table_priv.auth` | grants por banco e por tabela |
| `mysql/sets/columns_priv.auth` | grants por coluna |
| `mysql/sets/account_options.auth` | expiração de senha, limites de recursos |
| `mysql/sets/roles.auth` | roles |
| `mysql/sets/roles_mapping.auth` | associação role → conta e role → role |
| `mysql/sets/account_tls.auth` | exigências TLS da conta |
| `mysql/sets/account_tls_details.auth` | `SUBJECT`/`ISSUER`/`CIPHER` exigidos |

As views de compatibilidade `mysql.user` e `mysql.global_priv` expõem isso por
`SELECT`, e são **protegidas**: uma conta sem privilégio em `mysql` não as lê.

### Privilégios

| bit | privilégio |
|---|---|
| `SELECT` | leitura |
| `INSERT`, `UPDATE`, `DELETE` | escrita |
| `CREATE`, `DROP`, `ALTER`, `INDEX` | DDL |
| `TRIGGER` | criar/remover trigger |
| `GRANT OPTION` | delegar privilégios |
| `CREATE USER` | administrar contas |
| `SET USER` | executar trigger com `DEFINER` alheio |

`GRANT ALL` **não** inclui `GRANT OPTION` — igual ao MySQL, e verificado no
teste.

### Escopos

```sql
GRANT SELECT ON *.*            TO 'leitor'@'%';       -- global
GRANT SELECT ON meubanco.*     TO 'leitor'@'%';       -- banco
GRANT SELECT ON meubanco.hosts TO 'leitor'@'%';       -- tabela
GRANT SELECT (hostid, host)    ON meubanco.hosts TO 'leitor'@'%';  -- coluna
```

O grant por coluna é imposto de verdade: `SELECT` de coluna não concedida é
negado, `SELECT *` parcial é negado, e `WHERE` sobre coluna oculta também.
`INSERT`/`UPDATE` por coluna seguem a mesma regra.

O banco solicitado no login, por `USE` ou por `COM_INIT_DB` também exige ao
menos um privilégio visível naquele banco. Falta de grant devolve o erro 1044;
banco inexistente devolve 1049. Uma troca negada preserva o banco corrente.
Grants e revogações feitos por outro worker são sincronizados antes da próxima
autorização.

Seleção de host é exata ou por curinga (`'%'`, `'192.168.%'`).

### Plugins de autenticação

| plugin | uso |
|---|---|
| `mysql_native_password` | padrão; hash stage2 conferido no handshake |
| `unix_socket` | autentica pelo dono do socket (`SO_PEERCRED`); recusado por TCP |
| `ed25519` | compatível com MariaDB, com `PASSWORD()` ou digest direto |

```sql
CREATE USER 'app'@'localhost' IDENTIFIED VIA unix_socket;
CREATE USER 'ops'@'localhost' IDENTIFIED VIA unix_socket AS 'eurico';
CREATE USER 'seg'@'%' IDENTIFIED VIA ed25519 USING PASSWORD('senha');
```

`AuthSwitchRequest` é emitido quando o cliente propõe outro plugin.

### Roles

```sql
CREATE ROLE 'analista';
GRANT SELECT ON meubanco.* TO 'analista';
GRANT 'analista' TO 'joao'@'%';
SET DEFAULT ROLE 'analista' FOR 'joao'@'%';
```

Roles aninhadas funcionam, **com detecção de ciclo** (um `GRANT` que fecharia
o ciclo é recusado). Na sessão: `SET ROLE 'analista'`, `SET ROLE NONE`,
`SELECT CURRENT_ROLE`. Role não ativada não concede nada; role padrão já entra
ativa na conexão.

### Bloqueio, expiração e limites

```sql
ALTER USER 'joao'@'%' ACCOUNT LOCK;
ALTER USER 'joao'@'%' ACCOUNT UNLOCK;

ALTER USER 'joao'@'%' PASSWORD EXPIRE;             -- imediata
ALTER USER 'joao'@'%' PASSWORD EXPIRE INTERVAL 90 DAY;
ALTER USER 'joao'@'%' PASSWORD EXPIRE NEVER;

CREATE USER 'lote'@'%' IDENTIFIED BY 'x'
  WITH MAX_QUERIES_PER_HOUR 100
       MAX_UPDATES_PER_HOUR 10
       MAX_CONNECTIONS_PER_HOUR 5
       MAX_USER_CONNECTIONS 2
       MAX_STATEMENT_TIME 2;
FLUSH USER_RESOURCES;
```

Conta com senha expirada que negocia `CLIENT_CAN_HANDLE_EXPIRED_PASSWORDS`
entra numa **sessão restrita**: só consegue trocar a própria senha, e é
liberada em seguida sem reconectar. `MAX_STATEMENT_TIME` cancela a consulta de
forma cooperativa e **a sessão sobrevive** ao cancelamento.

Os contadores de recurso são **compartilhados entre os workers** (bloco `mmap`
com mutex), senão cada processo teria a sua contagem e o limite não valeria
nada.

### TLS

```bash
schipmyserverd -C server.crt -K server.key -A ca.crt
```

```sql
CREATE USER 'a'@'%' IDENTIFIED BY 'x' REQUIRE SSL;
CREATE USER 'b'@'%' IDENTIFIED BY 'x'
  REQUIRE SUBJECT '/CN=client' AND ISSUER '/CN=localhost';
CREATE USER 'c'@'%' IDENTIFIED BY 'x' REQUIRE CIPHER 'ECDHE-RSA-AES256-GCM-SHA384';
```

TLS 1.2 ou superior. `make tlscheck` prova as sete condições, incluindo que
`REQUIRE SSL` **recusa** conexão sem TLS e que `REQUIRE CIPHER` recusa outra
cifra.

### Bootstrap

Enquanto o catálogo de contas está **vazio**, o `-s senha` legado é aceito para
que exista um caminho de entrada. Assim que a primeira conta é criada, ele
deixa de valer.

**Verificação:** `make authcheck` — 243 verificações através da libmariadb
oficial, cobrindo negação de DML sem grant, revogação, delegação com escopo,
tabelas `mysql` protegidas, `DEFINER` alheio exigindo `SET USER`, execução do
corpo da trigger sob os grants do definer, e desfazimento atômico quando uma
trigger `AFTER` é negada.

---

## 4. Dialeto SQL

A cobertura é **medida contra um MariaDB de verdade**, não declarada:
`test/dialeto.c` roda 128 construções nos dois servidores e só conta falta
quando o MariaDB aceita. Quando os dois devolvem um escalar, os **valores** são
comparados — aceitar a sintaxe e responder errado é pior que recusar.

```bash
make dialetocheck     # 484 de 484 aceitos (100%), 0 divergências
```

> Isto é conclusão daquela matriz explícita, **não** a afirmação de que toda a
> gramática e semântica do MariaDB estão implementadas. O que está fora da
> matriz está na seção 12.

### 4.1 Funções escalares

**Texto:** `upper`, `lower`, `length`, `substring`, `concat`, `trim`,
`replace` — mais os apelidos do MySQL `ucase`, `lcase`, `char_length`,
`substr`.

**Numéricas:** `abs`, `mod`, `round`, `floor`, `ceil`/`ceiling`.

**Data:** `now`, `unix_timestamp`.

**Condicionais:** `coalesce`, `ifnull`, `if`, `CASE WHEN ... THEN ... ELSE ... END`.

```sql
SELECT upper(nome), length(nome), substring(nome,1,3) FROM hosts;
SELECT concat(host, ' (', name, ')') AS rotulo FROM hosts;
SELECT if(status=0,'ativo','parado') AS estado FROM hosts;
SELECT CASE WHEN status=0 THEN 'ativo'
            WHEN status=1 THEN 'parado'
            ELSE 'outro' END AS estado FROM hosts;
SELECT coalesce(proxyid, 0) FROM hosts;
```

### 4.2 Expressões

Há um avaliador com precedência real, em árvore:

```
OR  <  AND  <  NOT  <  comparação  <  + -  <  * / %  <  unário  <  primário
```

Vale em `SELECT`, `WHERE` e `ORDER BY`.

```sql
SELECT itemid*2+1, value/100 FROM history WHERE itemid=1;
SELECT 1, 'texto';                            -- literal solto
SELECT COUNT(*)*2 FROM items;                 -- agregado dentro de expressão
SELECT itemid x FROM items WHERE x IS NOT NULL;  -- alias sem AS
```

**Semântica seguida do MySQL:** `NULL` contamina aritmética e `concat`;
divisão por zero devolve `NULL`, não erro; comparação entre texto e número é
numérica; `AND`/`OR` curto-circuitam.

### 4.3 Filtros

```sql
WHERE nome LIKE 'a%'          -- % e _ em qualquer posição, escape \%
WHERE nome NOT LIKE '%teste%' -- comparação SEM diferenciar maiúscula
WHERE nome BETWEEN 'a' AND 'm'
WHERE tipo IN ('a','b')  /  NOT IN (2,3)
WHERE (a=1 OR a=2) AND b<>'x'
WHERE campo1 <> campo2
WHERE itemid+1 = 2            -- expressão
WHERE templateid IS NULL  /  IS NOT NULL
```

**`WHERE` com expressão não custa o índice.** O parser tradicional tenta
primeiro — é o único que o planejador lê. O que vira árvore ainda tem as
comparações da **cadeia `AND` de topo** copiadas para o planejador, então
`WHERE clock=X AND ns+0>=0` continua entrando pelo índice de `clock`. A
extração nunca desce por `OR`/`NOT`: uma condição que a consulta não exige
faria a varredura pular linhas válidas. Medido em 20.000 linhas:

| forma | tempo |
|---|---:|
| `WHERE clock = X` (simples, índice) | 42,0 µs |
| `WHERE clock = X AND ns+0 >= 0` (árvore, `clock` extraído) | 45,6 µs |
| `WHERE ns+0 = 12345` (nada a extrair, varredura) | 1.519,8 µs |

### 4.4 Junções

`INNER`, `LEFT`, `RIGHT`, `CROSS`, **self join**, `USING`, `ON` com `AND`, e
cadeias de até 5 tabelas.

```sql
SELECT h.host, i.name FROM hosts h JOIN items i ON h.hostid=i.hostid;
SELECT h.host, i.name FROM hosts h LEFT JOIN items i ON h.hostid=i.hostid;
SELECT a.nome, b.nome FROM tab a, tab b WHERE a.pai=b.id;      -- self join
SELECT a.nome, b.nome FROM a JOIN b USING (chave);
SELECT a.nome, b.nome FROM a JOIN b ON a.id=b.aid AND b.tipo>0;
SELECT a.n,b.n,c.n,d.n FROM a,b,c,d
 WHERE a.id=b.aid AND b.id=c.bid AND c.id=d.cid;               -- 4 tabelas
```

Detalhes que importam:

- **`ON` com `AND` não é `WHERE`.** Num `LEFT JOIN`, a condição do `ON` decide
  se **há par**; a do `WHERE` decide se **a linha sai**. O resto do `ON` é
  avaliado no nível daquela junção, não no filtro final.
- **`RIGHT JOIN` é invertido no parser** para `LEFT` — só como primeira
  junção; no meio de uma cadeia a inversão mudaria a ordem das anteriores, e
  isso é erro explícito.
- **Ordem de junção é escolhida** quando são duas tabelas: quem tem filtro
  indexado dirige. Antes disso, `FROM history h, items i WHERE h.itemid=i.itemid
  AND i.itemid=5` varria 20 mil linhas para casar uma — 150x mais lento que a
  mesma consulta escrita ao contrário. Com três ou mais tabelas a ordem escrita
  é respeitada: escolher entre N ordens exige estimativa de cardinalidade, que
  a engine não tem.
- **`self join`** dá à alias repetida um estado de leitura próprio, imagens de
  registro privadas e `Tvar[]` clonado e rebaseado; o mmap e o header seguem
  compartilhados. A alias interna varre por recid físico de propósito, para não
  perturbar o cursor de índice da externa.

### 4.5 Agregação e agrupamento

```sql
SELECT COUNT(*), COUNT(coluna), COUNT(DISTINCT coluna) FROM t;
SELECT SUM(v), AVG(v), MIN(v), MAX(v) FROM t;
SELECT hostid, COUNT(*) FROM items GROUP BY hostid HAVING COUNT(*)>1;
SELECT a, b, COUNT(*) FROM t GROUP BY a, b;      -- multi-coluna
SELECT GROUP_CONCAT(nome) FROM t;
```

**Agregado sobre conjunto vazio devolve exatamente uma linha**, com `COUNT`
igual a 0 e os demais `NULL` — "soma zero" e "não havia o que somar" não são a
mesma coisa. Antes, `SELECT COUNT(*) ... WHERE <nada casa>` devolvia result set
**vazio**, que todo cliente MySQL lê como zero linhas.

**`MIN()`/`MAX()` valem para texto**, comparando por `strcmp` — que é a ordem
declarada, já que o servidor anuncia `utf8mb4_bin`. Antes o acumulador era só
numérico e a coluna não numérica era ignorada: `MIN(hostname)` devolvia `0`,
sem erro. Conjunto vazio continua `NULL`.

**`HAVING`** compara com o valor tipado do agregado, respeitando escala de
`DECIMAL` e texto, e casa pelo agregado **e pelo argumento** — `HAVING SUM(b)`
não pega `SUM(a)`. `IS NULL`/`IS NOT NULL` e `COUNT(DISTINCT x)` valem.

O agregado **não** precisa estar na lista do `SELECT`:

```sql
SELECT g FROM t GROUP BY g HAVING COUNT(*) > 1;          -- fora do SELECT
SELECT g FROM t GROUP BY g HAVING SUM(v) > 2.0 AND MAX(w) > 6;
SELECT 'x' FROM t HAVING COUNT(*) > 4;                   -- sem GROUP BY
```

A condição monta a própria árvore de agregação, com slot próprio no
acumulador por nó — o mesmo caminho de `ORDER BY COUNT(*)`, sem coluna oculta.
Sem `GROUP BY` a consulta é um grupo único e o filtro vale sobre ele; sem
`HAVING`, o agregado sobre conjunto vazio continua devolvendo uma linha com
zero, que é o que todo cliente MySQL lê.

Coluna **não agregada** no `HAVING` (`HAVING os > 'a'`) segue recusada: virar
filtro silencioso seria pior que o erro.

### 4.6 Subconsultas

```sql
WHERE aid IN     (SELECT aid FROM outra)
WHERE aid NOT IN (SELECT aid FROM outra WHERE x=2)
WHERE EXISTS     (SELECT 1 FROM b WHERE b.aid=a.aid)
SELECT (SELECT COUNT(*) FROM b) FROM a;                       -- escalar
SELECT (SELECT COUNT(*) FROM b WHERE b.aid=a.aid) FROM a a;   -- correlacionada
SELECT COUNT(*) FROM (SELECT aid FROM a) x;                   -- no FROM
```

### 4.7 Seleção, ordenação e conjuntos

```sql
SELECT DISTINCT a, b FROM t;
SELECT a AS x FROM t ORDER BY x;      -- por alias
SELECT a FROM t ORDER BY 1;           -- por posição
SELECT a FROM t ORDER BY a+1;         -- por expressão
SELECT a, COUNT(*) FROM t GROUP BY a ORDER BY COUNT(*) DESC;  -- por agregado
SELECT a FROM t GROUP BY a ORDER BY COUNT(*) DESC;            -- fora do SELECT
SELECT a FROM t ORDER BY b, c DESC;   -- até 4 chaves, ASC/DESC por chave
SELECT a FROM t LIMIT 10 OFFSET 5;    -- e a forma LIMIT 5, 10
SELECT a FROM t UNION     SELECT a FROM u;
SELECT a FROM t UNION ALL SELECT a FROM u ORDER BY a;
```

`UNION` deduplica (teto de 8.192 linhas distintas; acima disso falha sugerindo
`UNION ALL`).

`ORDER BY` sobre agregado escrito **diretamente** não exige que ele esteja no
`SELECT`: a árvore da ordenação alimenta o próprio acumulador e é avaliada por
grupo. É a forma de todo top-N (`ORDER BY COUNT(*) DESC LIMIT 10`), e antes
era recusada com "campo ORDER BY esperado" mesmo quando o mesmo `COUNT(*)` já
aparecia na lista de seleção. `GROUP_CONCAT` segue de fora, por não ter nó de
expressão.

### 4.8 Escrita

```sql
INSERT INTO t (a,b) VALUES (1,'x'),(2,'y'),(3,'z');   -- multi-linha
INSERT INTO t (a,b) SELECT a,b FROM u;
INSERT INTO t (a,b) VALUES (1,'x') ON DUPLICATE KEY UPDATE b='x';
REPLACE INTO t (a,b) VALUES (1,'x');
UPDATE t SET a=1, b='x' WHERE id=1;
UPDATE t SET n = n + 1 WHERE id=1;                    -- sobre a própria coluna
UPDATE t SET x=1 WHERE id=1 LIMIT 1;
DELETE FROM t WHERE clock < 100 LIMIT 500;            -- fatiamento
DELETE FROM t WHERE id IN (SELECT id FROM u);
```

Dois pontos:

- **`INSERT` multi-linha lê as tuplas do lexer, uma por vez.** O custo de
  memória é constante, independente do tamanho do lote — guardar tudo no plano
  custaria proporcional ao lote.
- **`UPDATE` conta linhas ALTERADAS**, não casadas: `SET x='a' WHERE x='a'`
  responde 0 afetadas, como o MySQL. A imagem do registro é comparada antes e
  depois, e linha que não muda nem é regravada. Cliente que negocia
  `CLIENT_FOUND_ROWS` recebe as casadas.
- **`DELETE` exige `WHERE`** — proteção deliberada. Use `WHERE 1=1` ou
  `TRUNCATE` quando a intenção for esvaziar.

### 4.9 DDL

```sql
CREATE TABLE t (id BIGINT NOT NULL, v VARCHAR(64) NOT NULL, PRIMARY KEY(id));
ALTER TABLE t ADD COLUMN w INT NOT NULL DEFAULT 0;
CREATE INDEX t_1 ON t (v);
CREATE INDEX t_2 ON t (v, w);
TRUNCATE TABLE t;
DROP TABLE t;
```

DDL funciona **pelo fio**, não só pelo importador. A coluna nova fica visível
imediatamente para os outros workers — `make schemaworkerscheck` mantém dois
workers ocupados e confere a recarga de schema entre eles.
`CREATE INDEX` aceita chaves simples e compostas de até oito colunas, desde que
o tamanho físico da chave caiba no limite do motor. A
operação é incremental: cria e preenche somente o novo arquivo `.idx`, sem
reconstruir a tabela e sem gerar backups `.bak.*.rebuild`. Se um índice
`UNIQUE` encontrar duplicidade, o arquivo parcial e a entrada de catálogo são
descartados. A reconstrução completa permanece apenas para alterações de
layout, como `ALTER TABLE ADD COLUMN`.
Índices compostos podem se sobrepor, inclusive quando uma coluna participa de
mais de uma chave, como `events_1(source,object,objectid,clock)` e
`events_2(source,object,clock)` do Zabbix. As definições ficam no catálogo
interno de índices e são restauradas ao reabrir o banco.
Também aceita a forma MariaDB de prefixo textual, como `key_(764)`. O tamanho
do prefixo é persistido no catálogo e aplicado à chave física; em índice
`UNIQUE`, somente o prefixo participa da verificação de duplicidade.

O nome SQL também é persistido e determina o arquivo físico. Portanto índices
compostos sobrepostos, como `events_1` e `events_2`, não colidem e reaparecem
com seus nomes originais em `SHOW INDEX`, inclusive depois de outro worker
recarregar o schema ou após reiniciar o daemon.

#### Modelos de Capacidade de Índice (`schip32` e `schip64`)

O motor suporta dois modelos de capacidade para árvores de indexação (`libschiptree`):
- **`schip32` (Padrão):** Utiliza nós compactos de 16 bytes (`Tschiptree_flg_rec32`) e sufixo de duplicatas de 4 bytes (`uint32_t`), suportando até 2.147.483.647 registros por tabela ($2^{31} - 1$). Reduz o arquivo de índice e o consumo de memória em 50%, com ganho de 20% a 45% em velocidade de busca e mutação.
- **`schip64`:** Utiliza nós completos de 32 bytes (flag `I8`), suportando capacidades acima de $2^{31}$ registros.

**Declaração por tabela (Herança):**
- **MySQL:** `CREATE TABLE t (id INT PRIMARY KEY, nome VARCHAR(50)) DEFAULT_INDEX = schip64;` (ou `INDEX_TYPE = schip64`)
- **PostgreSQL:** `CREATE TABLE t (id INT PRIMARY KEY, nome VARCHAR(50)) WITH (default_index = 'schip64');`

Quando configurado na tabela, todos os índices da tabela (chave primária, chaves `UNIQUE` e índices secundários) herdam automaticamente o modelo especificado.

**Declaração individual (`USING`):**
- Índices inline: `CREATE TABLE t (id INT PRIMARY KEY, a VARCHAR(50), INDEX idx_a (a) USING schip64);`
- Índices avulsos: `CREATE INDEX idx_nome ON t (nome) USING schip64;`
- Quando a cláusula `USING` for omitida em `CREATE INDEX`, o índice herda automaticamente o modelo da sua respectiva tabela.

O catálogo e o utilitário `dbschip-admin -o dataset` emitem a flag `I8` para tabelas e campos configurados em 64 bits, omitindo-a quando for o default de 32 bits.

O catálogo interno passou de duas para três tabelas de sistema. Bancos criados
por versões anteriores a 0.1.6 devem ser recriados; não há migração automática
do formato antigo.

O import oficial usado como aceitação contém consultas de até 5,1 MiB. O
servidor aceita um `COM_QUERY` de até 1 GiB (`@@max_allowed_packet`, teto do
MariaDB), remontado de vários pacotes de 16 MiB, sem copiar o comando para a
pilha; acima disso responde 1153 e fecha, como o MariaDB. Linhas de resultado
maiores que um pacote saem em pacotes de continuação. Várias instruções num
`COM_QUERY` seguem as regras do MariaDB (exigem `CLIENT_MULTI_STATEMENTS` ou
`COM_SET_OPTION`); no PostgreSQL, a mensagem vai a 1 GiB e o lote roda em
transação implícita. Detalhes e sondas de conformidade: `make lotecheck` e
`docs/zabbix-alertas-2026-09-15.md`. Literais `0x...` são gravados em `Type_blob` e
devolvidos com comprimento binário explícito, inclusive quando contêm byte
zero. `BLOB`, `TINYBLOB`, `MEDIUMBLOB` e `LONGBLOB` usam blocos internos de 64
bytes, evitando o tamanho negativo que existia quando o SQL os criava com
`size=1`.

Também são aceitos os escapes de string do MariaDB (`\'`, `\\`, `\n`, `\r`,
`\t`) em todo o executor, tuplas múltiplas e `DELETE FROM tabela` sem `WHERE`.
As declarações `ALTER TABLE ... ADD CONSTRAINT ... FOREIGN KEY` do dump são
**impostas**, não só validadas: metadado, recusa da linha órfã no filho e
cascatas de `ON DELETE`/`ON UPDATE`. Os bancos Zabbix verificados na 0.5.5
têm 277 vínculos ativos. Tanto pelo importador quanto
pelos protocolos MySQL, PostgreSQL e MSSQL, cada FK garante um índice não único na
primeira coluna filha, sem ser promovida a `Pt`/`Lt`. Assim duas FKs para a
mesma tabela pai e FKs compostas permanecem compatíveis com o SQL do dump.

Na 0.5.5, as FKs elegíveis também usam listas agrupadas v3: até dois arquivos
por tabela (`.fk.s.lkn`, `.fk.m.lkn`), `reclen = 16 * número de relações` e
gerações no cabeçalho, sem `.ready`. Pai guarda primeiro/último; filho guarda
próximo/anterior. O recid do pai é resolvido em memória, não acrescentado ao
registro SQL nem ao slot filho. FKs compostas e destinos sem índice único
de coluna inteira continuam no caminho SQL anterior.

Para migrar bancos existentes, preserve backup, pare consumidores antigos e
execute `dbschip-admin -d banco -o fk-build` com o usuário do serviço.
`-t tabela` seleciona FKs de entrada e saída; outras relações ativas são
preservadas durante a reescrita compartilhada. Um rebuild válido remove os
`.fk2_*` e `.ready` v2. Não execute com escritas pendentes na transação.
Em bancos grandes, use o limite de 65536 descritores após `runuser`, com
`prlimit --nofile=65536:65536`. Veja [atualizacao-0.5.5.md](atualizacao-0.5.5.md).

O `Dp` que a FK acrescenta é um palpite — vale para o lado N de um 1:N —, e
**um índice `UNIQUE` declarado tem prioridade sobre ele**. O `ALTER` é lido
antes da passagem que aplica os índices, então uma coluna FK que também
participa de um `UNIQUE` chegava lá já marcada com `Ix|Dp`; como o `dup` de uma
chave composta sai do flag do primeiro campo do grupo, um `UNIQUE (hostid,key_)`
cuja primeira coluna é FK virava chave duplicável: unicidade não imposta e mais
8 bytes de `recid` por entrada. Corrigido em `My_ddl_finish()` — o `UNIQUE`
limpa o `Dp`. Medido em `items` do Zabbix: a chave caiu de 272 para 264 bytes e
voltou a ser única.

---

## 5. NULL persistente

`NULL` é um valor de verdade, gravado em disco — não `0` nem `''` disfarçado.

### Como funciona

Tabela criada por SQL ou importada carrega a marca `Nullmap`. O registro passa
a ser `[bytes dos campos][um bit por campo]`. **Tabela antiga sem a marca
mantém o tamanho de registro de antes** e trata todo valor gravado como não
nulo — nada quebra.

### O que isso muda

- Três valores em `AND`/`OR`/`NOT`, comparações e `IN`.
- `NULL` de verdade no lado ausente de um `OUTER JOIN`.
- `NULL` ignorado nos agregados.
- `NULL` distinguido em `DISTINCT` e `GROUP BY`.
- Ordenação de `NULL` igual à do MariaDB.
- Os protocolos texto e binário já carregam o marcador nulo.

### Índices

**Entrada de índice nula é omitida.** Por consequência: comparação nunca casa
`NULL`, e `UNIQUE` aceita vários `NULL` — como no MySQL. Uma varredura completa
por `ORDER BY` evita esse índice, senão as entradas omitidas fariam linhas
sumirem.

`NULL` sobrevive a I/O de disco, transação e rollback, `OLD`/`NEW` de trigger,
clones de registro do self join, reconstrução de schema e reinício do servidor.
Os valores `DEFAULT` literais e o marcador de `CURRENT_TIMESTAMP` são
persistidos atomicamente em `<tabela>.def`. O marcador dinâmico é avaliado a
cada `INSERT`, nunca no instante do `CREATE`, e sobrevive a reinício,
`ADD/DROP COLUMN` e reconstruções de schema.

**Verificação:** `make dmlcheck` — 45 verificações, inclusive estas semânticas.

---

## 6. Transações e travamento

```sql
BEGIN;                    -- ou START TRANSACTION
INSERT INTO t ...;
UPDATE t SET ...;
COMMIT;                   -- ou ROLLBACK
SET autocommit=0;         -- abre transação implícita
```

### Desenho

Desfazer **em memória**, opt-in. O gancho nos três pontos de escrita testa
`db->trans` antes de qualquer outra coisa: **quem não abre transação não paga
nada**, e o caminho sem transação é byte a byte o que existia. Isso foi
requisito de projeto, não acaso — a vantagem de velocidade medida tinha de
sobreviver.

### Os três limites

Precisam estar claros antes de alguém confiar neles:

- **Isolamento por SERIALIZAÇÃO** (desde 2026-08-20). Enquanto uma transação
  está aberta, o `schipmyserverd` suspende as demais conexões que selecionaram
  aquele banco, inclusive as de **outros workers** — a posse é publicada numa
  palavra compartilhada com o PID do dono. Ninguém mais lê o não confirmado.
  É serialização por banco, não isolamento fino: uma transação longa segura
  todas as consultas daquele banco, e isso **não** substitui MVCC.
  Fora de transação a leitura segue sem lock nenhum, que é de onde vem a
  velocidade. E a API `libschip` usada **direto**, sem o servidor, não tem essa
  coordenação: quem embarca a engine serializa por conta própria.
- **Sem atomicidade a queda.** O desfazer vive em memória. Se o processo morrer
  com transação aberta, o que já foi gravado fica gravado. Queda de **conexão**
  é tratada: o worker desfaz ao encerrar a sessão.
- **Tabela com `Pt`/`Lt` participa da transação.** A primeira alteração de cada
  célula do `.lkn` guarda a imagem anterior, e o `ROLLBACK` restaura os
  ponteiros depois dos registros, na ordem inversa: a lista volta ao estado de
  antes do `BEGIN`. Coluna de comprimento variável também entra — o conteúdo
  que transborda vai para `<tabela>.<campo>.var` em modo APPEND e o registro
  guarda offset e tamanho, então desfazer o registro devolve o offset antigo,
  que aponta para o conteúdo antigo, intacto. O transbordo da operação abortada
  vira espaço ocioso que a compactação recolhe, não corrupção. Provado em
  `make transcheck` (43 verificações), com os casos de rollback de tabela com
  `Pt`/`Lt` e de lista restaurada após `DELETE`.

### `SELECT ... FOR UPDATE`

```sql
BEGIN;
SELECT nextid FROM ids WHERE table_name='items' FOR UPDATE;
UPDATE ids SET nextid = <valor+1> WHERE table_name='items';
COMMIT;
```

Trava a tabela alvo (e as ligadas por `Pt`/`Lt`) **até o `COMMIT`/`ROLLBACK`**,
não só pela duração do comando. Usa o mesmo mutex da escrita: process-shared e
**robusto** — se o processo dono morrer, o próximo recebe `EOWNERDEAD` e
recupera, em vez de a tabela ficar travada para sempre.

Fora de transação não faz nada, que é o que o MySQL faz em autocommit.

**Não há detecção de deadlock.** A ordenação por nome de tabela vale dentro de
uma chamada, não entre comandos de uma transação. Uma transação segura no
máximo 32 mapas.

**Concorrência atual:** BEGIN serializa transações por banco, inclusive entre
tabelas distintas. `make forupdcheck` preserva os 120 incrementos com e sem
FOR UPDATE e verifica explicitamente espera, liberação no COMMIT e leitura
do valor atualizado: cinco verificações no compat15. O teste comprova a
exclusão transacional; não exige perda de dados nem prova locks por linha.

---

## 7. Triggers

Recurso **genérico** da engine (`lib/libschip/src/dbtrigger.c`). Não há nome de
tabela de produto nenhum no executor.

```sql
CREATE TRIGGER t_ins AFTER INSERT ON hosts FOR EACH ROW
  INSERT INTO changelog (object,objectid,operation,clock)
  VALUES (1, NEW.hostid, 1, unix_timestamp());

CREATE TRIGGER t_upper BEFORE INSERT ON hosts FOR EACH ROW
  SET NEW.name_upper = upper(NEW.name);

CREATE TRIGGER IF NOT EXISTS ...
CREATE OR REPLACE TRIGGER ...
DROP TRIGGER IF EXISTS t_ins;
SHOW TRIGGERS;
SHOW CREATE TRIGGER t_ins;
```

- `BEFORE` e `AFTER`, em `INSERT`/`UPDATE`/`DELETE`.
- `NEW` e `OLD` legíveis; `BEFORE` pode **alterar** `NEW`.
- `DEFINER` persistido; executar com `DEFINER` alheio exige `SET USER`, e o
  corpo roda sob os grants do definer.
- **Atomicidade:** se a trigger falhar (inclusive por privilégio negado), o
  comando principal é desfeito.
- Metadados de `AUTO_INCREMENT` são persistidos **fora** de `s_field.index`,
  porque todo bit de índice restante já tem significado — uma tentativa de
  reuso colidiu com os bits de posição de chave composta.
- Com durabilidade ativada, reservas de `AUTO_INCREMENT` dentro de transação
  são sincronizadas no commit, inclusive as geradas por triggers. A reserva
  continua protegida por `flock` entre processos; fora de transação, o flush
  permanece imediato. `make autosynccheck` valida agrupamento, cache de
  descritores, commit adiado e propagação de erro de sincronização.

**Verificação:** `make triggercheck` (29) e `make zbxtriggercheck` (16). O
`server.sql` do Zabbix importa **65/65 triggers**.

---

## 8. Importar um dump MySQL

```bash
gunzip -c docs/server.sql.gz > /tmp/server.sql
make import DUMP=/tmp/server.sql
```

O importador offline lê os dados por comandos, com limite de 64 MiB por
comando e de 64 MiB para os metadados, sem carregar o dump inteiro na RAM.
Cria todas as tabelas, carrega os dados e só então recria as FKs e ativa os
triggers. Assim não executa novamente efeitos já presentes no dump. Erros
de carga retornam código diferente de zero; o destino incompleto não deve
ser utilizado.

Para tabelas que podem ultrapassar 2.147.483.647 registros, use
`schipmyimport -8 -r /raiz arquivo.sql banco`: todas as tabelas nascem com
recids `schip64`. Uma coluna SQL `BIGINT` sozinha não escolhe esse formato.

Resultado com o schema do **Zabbix server 7.0** (24 MB descomprimidos):

| | |
|---|---|
| Tabelas | 207 (1.503 colunas, 314 índices, 277 FKs) |
| Linhas | 272 de 272, nenhuma recusada |
| Blobs | 187, verificados byte a byte (PNG de 5.006 bytes) |
| Triggers | 65 de 65 |

**Não aponte o import para `/tmp`.** Todo índice nasce com `root_bits = 16` —
~32 MB por índice **vazio**. Em disco real os arquivos são esparsos e o custo
some; num `tmpfs` ele é real (~16 GB para 521 índices).

### Backup do banco já importado

O dump MySQL serve para trazer o schema de fora. Para copiar um banco SchipDB
para outra máquina, ou guardá-lo, use o dump binário do `dbschip-admin` — ele
não passa por SQL nenhum:

```bash
# parar o servidor ou garantir que ninguém escreve durante o dump
SCHIP_DBROOT=/var/lib/schipmyserver dbschip-admin -d zabbix -o backup -f zabbix.sbk

# restaurar; o banco é criado se não existir
SCHIP_DBROOT=/var/lib/schipmyserver dbschip-admin -d zabbix -o restore -i zabbix.sbk
```

O arquivo é autodescrito (schema no cabeçalho, `recid` por registro, blob
incluso) e o destino pode ter schema diferente da origem — o casamento é pelo
nome da coluna. Formato e limites em
[libschip/manual/BACKUP.md](references/9dc9c8a1-BACKUP.md).

> O restore **não tem transação**: uma queda no meio deixa a carga pela
> metade. Restaure para um `SCHIP_DBROOT` novo e troque o diretório depois.

Para restaurar um snapshot ZFS, pare todos os processos que acessam o dataset,
confirme que não há descritores ou mapeamentos abertos, desmonte o dataset,
execute o rollback e monte-o novamente. Confira os arquivos restaurados antes
de iniciar o servidor. No OpenZFS 2.3.9/Linux do ambiente de avaliação,
rollback com o dataset montado reproduziu leituras de páginas antigas de
arquivos usados por `mmap`, mesmo com a aplicação parada; desmontar e remontar
eliminou a divergência. Não é necessário limpar os caches globais do host.
O helper `scripts/monitor_eval_restore.py` aplica essas verificações somente
ao dataset isolado de avaliação na porta 3310.

---

## 9. Desempenho

### Metodologia

O mesmo binário cliente ataca os dois servidores pelo protocolo MySQL e por
socket Unix explícito. Assim, cliente, enquadramento, leitura do resultado e
transporte local são equivalentes. A medição é do servidor completo —
protocolo, parser e motor — e não apenas da biblioteca embarcada.

```bash
make benchcmp            # precisa do usuário 'bench' no MariaDB
```

Rodada de 08/08/2026 no `subspace` (8 núcleos, 62 GB, ocioso), MariaDB 11.8.6
com InnoDB e buffer pool de 128 MB, 20.000 linhas e **uma conexão**. SchipDB e
MariaDB sem fsync usam mediana de 11; MariaDB com fsync usa mediana de 5:

| carga | MariaDB c/ fsync | MariaDB s/ fsync | SchipDB | x s/ fsync |
|---|---:|---:|---:|---:|
| insert autocommit | 1.561 | 31.994 | **53.331** | **1,67x** |
| insert em transação | 35.298 | 34.929 | **53.832** | **1,54x** |
| select pontual | 21.928 | 21.454 | **48.195** | **2,25x** |
| select faixa (100) | 15.143 | 15.232 | **26.947** | **1,77x** |
| count(*) filtrado | 21.868 | 21.711 | **46.884** | **2,16x** |
| join, filtro na 1ª | 12.072 | 12.720 | **23.192** | **1,82x** |
| join, filtro na 2ª | 11.863 | 12.547 | **23.559** | **1,88x** |
| update por chave | 1.614 | 24.350 | **46.661** | **1,92x** |
| delete por chave | 1.530 | 24.661 | **46.291** | **1,88x** |
| rollback (200×20) | 32.926 | 32.131 | **51.485** | **1,60x** |

**A coluna que vale é a última.** O InnoDB no padrão faz fsync a cada commit e
a SchipDB não faz fsync nenhum; comparar contra a coluna com fsync e cantar
vitória de dezenas de vezes seria uma comparação de durabilidade diferente.
No mesmo nível de garantia a vantagem medida foi de **1,54x a 2,25x**, nas dez
cargas.

Dito isso, a coluna com fsync também informa: é o ajuste que quase todo mundo
roda em produção.

### Otimizações recentes e medição justa com SQLite

SQLite é embutido, portanto compará-lo ao daemon TCP não mede apenas motor.
`make benchemb` chama a SchipDB por `Tsql_exec_cb`, sem socket nem protocolo,
nas mesmas condições de `benchsq`. A rodada de 08/08/2026 usou 20.000 linhas,
mediana de 11 para SchipDB e de 9 para SQLite 3.46.1 em WAL com
`synchronous=OFF`:

| carga | SchipDB embutida | SQLite relaxado | SchipDB/SQLite |
|---|---:|---:|---:|
| insert autocommit | **227.930** | 42.872 | **5,32x** |
| insert em transação | **218.627** | 190.327 | **1,15x** |
| select pontual | **255.710** | 145.022 | **1,76x** |
| select faixa (100) | **58.621** | 53.545 | **1,09x** |
| count(*) filtrado | **165.087** | 142.453 | **1,16x** |
| join, filtro na 1ª | **43.670** | 39.150 | **1,12x** |
| join, filtro na 2ª | **45.558** | 42.057 | **1,08x** |
| update por chave | **190.008** | 77.931 | **2,44x** |
| delete por chave | **182.107** | 51.547 | **3,53x** |
| rollback (200×20) | 145.286 | **184.405** | 0,79x |

A SchipDB vence 9 das 10 cargas nessa comparação. O rollback ainda perde:
seu desfazer remove cada entrada dos índices individualmente; o `schiptree`
não oferece checkpoint de páginas ou copy-on-write. Atalhos locais de lock e
cache foram medidos e removidos por não produzirem ganho consistente.

As mudanças que levaram a essa rodada foram: cache conservador de planos de
`SELECT` com literal inteiro religável; cache de `INSERT` simples que valida a
forma novamente pelo lexer e religa todos os valores; comparações nativas no
índice; filtros já cobertos pelo índice não são avaliados de novo; `COUNT(*)`
direto; reuso seguro de sonda em `INNER JOIN` por chave única; e gerações
compartilhadas por `mmap` para triggers e AUTO_INCREMENT, eliminando `stat()`
por comando. O cache é invalidado por geração após CREATE/ALTER/DROP/TRUNCATE.
Novos índices usam diretório-raiz de 4.096 entradas (32 KiB por índice),
enquanto índices existentes preservam o formato gravado no próprio cabeçalho.

### Custo por linha

`make` do `benchrow` separa `custo = fixo + k × porlinha`:

| | custo fixo/consulta | custo por linha |
|---|---:|---:|
| SchipDB, antes | 86,8 µs | 1,315 µs |
| SchipDB, agora | **35,1 µs** | **0,191 µs** |
| MariaDB | 59,6 µs | 0,151 µs |

### Dois defeitos que estavam no servidor, não na engine

Ficam registrados porque nenhum teste de **correção** os pegaria — todos
verificavam resultado, nenhum media vazão:

- **Faltava `TCP_NODELAY`**, e cabeçalho e corpo saíam em `write()` separados.
  O Nagle segurava o segundo até o ACK atrasado do outro lado (~40 ms), e a
  conexão inteira ficava presa em **~22 consultas/s**. Correção: 44 ms → 0,05 ms
  por INSERT.
- **Um syscall por pacote**, e result set é um pacote **por linha**: 100 linhas
  custavam ~104 syscalls contra 1 ou 2 do MariaDB. Com buffer de saída de 16 KB
  descarregado de um **ponto único** (`My_pkt_read` esvazia antes de esperar o
  cliente, então nenhum caminho novo consegue esquecer), o custo por linha caiu
  6,9x.

---

## 10. Dialeto PostgreSQL

O mesmo daemon atende clientes **PostgreSQL** numa segunda porta, sobre os
mesmos dados e as mesmas contas:

```bash
SCHIPMY_PORT=3316 SCHIPMY_PG_PORT=5416 schipmyserverd -s segredo
```

Se só `SCHIPMY_PORT` estiver definida, sobe só MySQL. Se só
`SCHIPMY_PG_PORT` estiver definida, sobe só PostgreSQL. Com as duas, as duas
portas compartilham o mesmo laço de eventos, o mesmo pool de bancos e o mesmo
catálogo de contas. As opções `-p` e `-P` continuam existindo e vencem o
ambiente.

```bash
psql "host=127.0.0.1 port=5416 user=app dbname=zabbix sslmode=require" -c '\dt'
```

### 10.1 Sintaxe característica do PostgreSQL

```sql
SELECT v::int, id::text, v::numeric(10,2), 1::bool;   -- cast posfixo
SELECT nome || '/' || id::text FROM t;                -- concatenação
SELECT * FROM t WHERE nome ILIKE 'a%';
INSERT INTO t VALUES (...) ON CONFLICT DO NOTHING;
INSERT INTO t VALUES (...) ON CONFLICT (id)
  DO UPDATE SET nome = excluded.nome;
```

O cast `::` é o mesmo `FN_CAST` de `CAST(x AS tipo)` — uma implementação só
para as duas sintaxes —, liga mais forte que qualquer operador (`-x::int` é
`-(x::int)`), encadeia, e aceita tamanho (`numeric(10,2)`) e sufixo de array
(`int[]`, que recai no tipo base porque array é guardado como texto).
Reconhece as grafias do PostgreSQL: `int2`/`int4`/`int8`, `float4`/`float8`,
`bpchar`, `oid`, `bool`.

`||` significa coisas **opostas** nos dois dialetos — concatenação no
PostgreSQL, `OR` no MySQL. Quem decide é o lexer, pelo dialeto da conexão,
então o resto do parser não sabe que a ambiguidade existe. No PostgreSQL ele
vira uma chamada de `concat()`, que já trata `NULL` do jeito certo (operando
nulo anula o resultado).

`ON CONFLICT` cai no mesmo upsert do `ON DUPLICATE KEY UPDATE`: `excluded` do
PostgreSQL e o alias de `VALUES ... AS mvalues` do MySQL 8 designam a mesma
tupla. O alvo do conflito (`(col,...)` ou `ON CONSTRAINT nome`) é consumido e
ignorado — o motor descobre sozinho qual chave única foi violada, o que é mais
permissivo que o PostgreSQL, e não menos. Um `DO UPDATE` que altera uma linha
responde `INSERT 0 1`, como no PostgreSQL; pela porta MySQL o mesmo comando
continua respondendo 2 afetadas, que é a convenção de lá.

A etiqueta da porta PG conta como o PostgreSQL 17 (desde 0.4.65):
- cada linha inserida ou atingida pelo `DO UPDATE` vale 1, mesmo sem mudança
  de valor;
- `DO NOTHING` não conta a linha que já existia;
- `UPDATE` conta as linhas que casaram o WHERE, não só as que mudaram.

Até 0.4.64, todo INSERT de exatamente duas linhas respondia `INSERT 0 1`.

**`LIKE` e `ILIKE` diferem, e a diferença depende do dialeto:**

| | `LIKE` | `ILIKE` |
|---|---|---|
| porta MySQL | ignora caixa | ignora caixa |
| porta PostgreSQL | **diferencia** caixa | ignora caixa |

É o comportamento de cada lado: no MySQL a colação padrão (`*_ci`) não
diferencia, e toda aplicação escrita para ele conta com isso — o Observium
inclusive; no PostgreSQL `LIKE` é sensível e é exatamente por isso que `ILIKE`
existe.

A decisão sai do operador **e** do dialeto, em `sql_like_nocase()`, e é tomada
na **avaliação**, não guardada no plano: o plano é cacheado e pode ser
reaproveitado por uma conexão do outro protocolo. Vale igual no predicado, na
expressão (`SELECT nome LIKE 'a%'`) e com `ESCAPE`.

### 10.2 `DISTINCT ON` e divisão inteira

```sql
SELECT DISTINCT ON (device_id) device_id, ts, valor
  FROM leituras ORDER BY device_id, ts DESC;   -- última leitura por dispositivo
```

`DISTINCT ON (expr, ...)` deduplica pelas expressões dadas — e não pela linha
inteira, como o `DISTINCT` comum — guardando a **primeira** linha de cada
valor. "Primeira" é a ordem do `ORDER BY`, que é justamente o que o PostgreSQL
exige começar pelas mesmas expressões; sem `ORDER BY` a linha escolhida é
arbitrária, também como lá. Aceita expressão calculada e até
`SQL_MAX_ORDER` chaves.

**`/` entre inteiros trunca no dialeto PostgreSQL:** `7/2` é `3`, e `-7/2` é
`-3` (trunca para zero, como lá). Vale só quando os **dois** operandos são
inteiros — misturar com decimal dá decimal nos dois dialetos. Pela porta MySQL
nada muda: `/` sempre dá decimal e quem trunca é `DIV`. Como o `LIKE`, a
decisão é tomada na avaliação, em `sql_div_trunca()`.

Divergência que resta: divisão por zero devolve `NULL`; o PostgreSQL levanta
erro.

### Contas: nenhuma migração

O verificador SCRAM-SHA-256 **não** deriva do hash `mysql_native_password`,
mas a recíproca não era necessária: recebendo a senha em claro, o servidor
refaz o hash do MySQL e compara. Na prática:

| conta | entra por |
|---|---|
| criada depois deste recurso | **SCRAM-SHA-256** |
| criada antes (só tem o hash MySQL) | `password` em claro, **sobre TLS** |

Uma conta antiga passa a usar SCRAM assim que a senha for redefinida uma vez
(`ALTER USER ... IDENTIFIED BY`). Contas com `IDENTIFIED BY PASSWORD '<hash>'`
ou plugin `ed25519` nunca têm senha em claro e ficam no método `password`.

**A política da conta vale igual nas duas portas:** `ACCOUNT LOCK`, o padrão
de host (`app@10.0.0.%`), `REQUIRE SSL`, expiração de senha, limites de
recurso, timeout de instrução e papel padrão.

### TLS

`SSLRequest` é respondido com `S` quando o daemon recebeu certificado e chave
(`-C`/`-K`), e a conexão sobe para TLS **antes** da startup message — não há
upgrade no meio do handshake como no MySQL. Sem certificado, responde `N` e o
cliente decide se segue em claro ou aborta (`sslmode=require`).

### O que funciona

- Protocolo simples (`Query`) e **estendido**
  (`Parse`/`Bind`/`Describe`/`Execute`/`Sync`) — o caminho que pgjdbc, psycopg
  e Npgsql usam por padrão, inclusive com **parâmetros em formato binário**:
  `bool`, `int2`, `int4`, `int8`, `float4`, `float8` e os tipos de texto
  (`text`, `varchar`, `bytea`, `char`, `name`), que passam como vieram.
- Statements preparados, com ou sem nome (até 16 nomeados por conexão).
- Transações com estado no `ReadyForQuery`: `I` ocioso, `T` em transação,
  `E` abortada — e, em `E`, tudo é recusado com `25P02` até o `ROLLBACK`.
- Introspecção: `\dt`, `\d <tabela>`, `\l`, `version()`,
  `current_database()`, `current_schema()`, e o `DatabaseMetaData` do JDBC
  (`getTables`, `getColumns`) — que é o que o DBeaver usa.
- Aspas duplas como **identificador** (`SELECT "coluna" FROM t`), por conexão:
  na porta MySQL elas continuam sendo delimitador de string.
- `SELECT` sem `FROM`: `SELECT 1`, literais, `version()`,
  `current_database()`, `current_schema()`, `current_user`, `session_user`,
  `current_catalog`, `now()`, `current_timestamp`, `pg_backend_pid()` e
  `current_setting('x')` (nas duas formas, com e sem o segundo argumento),
  com alias (`AS`) e o prefixo `pg_catalog.` opcional. O parser da engine exige
  `FROM`, então isto é interceptado antes dela — importa porque `SELECT 1` é
  o `connectionTestQuery` padrão do HikariCP e o health check usual de pool e
  balanceador. Consulta vazia (o que `Connection.isValid()` manda) responde
  `EmptyQueryResponse` nos dois protocolos, simples e estendido.
- `INSERT`/`UPDATE`/`DELETE ... RETURNING`, no subconjunto `RETURNING *` e
  `RETURNING coluna[, coluna...]`, com result set real e `CommandComplete`
  correto no protocolo PostgreSQL.
- DDL com `SERIAL`/`BIGSERIAL`, `JSON`/`JSONB` e `tipo[]`. `JSONB` e arrays
  são armazenados como texto longo; servem para importar/ler/gravar, mas ainda
  não têm operadores nativos ou índices estruturais.

### O que ainda não funciona

Recusado com erro declarado, nunca respondido pela metade:

- `\d+`;
- `CancelRequest`;
- parâmetro binário de `numeric`, `date` e `timestamp`;
- operadores PostgreSQL nativos de `JSONB`/array (`->`, `->>`, `@>`, `unnest`,
  GIN/GiST etc.);
- advisory locks (`pg_advisory_lock` e família);
- CTE recursiva genérica. A consulta específica de dependências do `pg_dump`
  sobre `pg_depend` responde vazia porque esses objetos não existem na engine.

`SHOW x` e `current_setting('x')` saem da **mesma** tabela de parâmetros —
são a mesma pergunta, e duas listas divergiriam. Anunciados:
`server_version`, `server_version_num`, `client_encoding`, `server_encoding`,
`standard_conforming_strings`, `DateStyle`, `TimeZone`, `search_path`,
`transaction_isolation`, `integer_datetimes`, `is_superuser` e
`application_name`. Parâmetro fora da lista responde string vazia, nunca
erro: o cliente trata ausência melhor do que falha.

### Importar e gerar um `mysqldump`

Um dump gerado por `mysqldump` importa **sem erro**, incluindo o que só
aparece quando a ferramenta gera o arquivo:

```bash
mysqldump --routines meubanco > dump.sql
mysql --protocol=tcp -h host -P 3306 -u app -p -D destino < dump.sql
```

O caminho inverso tambem e' coberto: `mysqldump` consulta `SHOW TABLE
STATUS`, ajusta `SESSION character_set_results` e pode pedir `SHOW EVENTS`.
O servidor responde o formato MySQL correto para os dois primeiros e devolve
uma lista vazia de eventos enquanto o motor nao possui eventos persistidos.
Assim, para um banco SchipDB sem eventos, o comando abaixo produz uma saida
restauravel:

```bash
mysqldump --no-tablespaces --routines --triggers --events meubanco > dump.sql
```

O que precisou existir para isso, e não é óbvio:

- **Comentários condicionais** (`/*!50003 … */`). O mysqldump embrulha quase
  tudo neles — `SET`, `DROP PROCEDURE` e o `CREATE PROCEDURE` inteiro. São
  desembrulhados e executados quando a versão se aplica, como no MySQL; antes
  a instrução chegava vazia e era recusada, e isso sozinho era **41 dos 47
  erros** de um dump real.
- **`LOCK TABLES` / `UNLOCK TABLES`**: aceitos e ignorados. A serialização que
  pedem não existe aqui — recusar faria o dump parar, e fingir que travou
  seria mentir sobre um isolamento que este servidor não oferece.
- **Diretivas de sessão de dump**: o conjunto fechado emitido por
  `mysqldump` (`time_zone`, charset/collation UTF-8, `sql_mode`,
  `unique_checks`, `foreign_key_checks`, `note_verbosity` e
  `sql_notes` e `sql_quote_show_create`, inclusive com o qualificador `SESSION`) é aceito
  quando semanticamente neutro no motor.
  Um `SET` desconhecido continua erro explícito; o servidor não anuncia uma
  mudança de sessão que não consegue aplicar.
- **`ALTER TABLE … DISABLE|ENABLE KEYS`**: aceitos e ignorados; os índices são
  sempre mantidos em dia, não há o que desligar.
- **Migrações estruturais**: `ADD/DROP COLUMN`, `CHANGE COLUMN`,
  `MODIFY ... AUTO_INCREMENT`, `RENAME COLUMN ... TO ...`, `ADD/DROP INDEX`, `ADD/DROP PRIMARY KEY`, `DROP CONSTRAINT nome` e listas de ações separadas
  por vírgula reconstruem a tabela quando necessário. A reconstrução copia
  também os valores `VARCHAR`/`TEXT` que transbordam para arquivos `.var`;
  renomear uma coluna textual não pode reutilizar o offset do arquivo antigo.
- **Armazenamento varlen e `trim`**: o registro guarda comprimento e um
  prefixo inline; o bloco externo de `.var` guarda a capacidade alocada. Uma
  atualização em transação reutiliza o bloco se couber, preservando os bytes
  antigos no undo para que `ROLLBACK` restaure o valor. Imagens antigas seguem
  compatíveis (`capacidade == comprimento`). `dbschip-admin -o trim` regrava
  os blocos ativos, recupera espaço ocioso e os converte para o formato com
  capacidade; execute-o com os escritores parados e nunca apague `.var`
  manualmente.
- **Índices idempotentes**: `CREATE INDEX IF NOT EXISTS` e `DROP INDEX IF
  EXISTS` reutilizam o catálogo de índices real. O primeiro não recria um
  nome existente e o segundo não falha se o nome já tiver sido removido.
- **Colunas idempotentes**: `ALTER TABLE ... ADD COLUMN IF NOT EXISTS` e
  `DROP COLUMN IF EXISTS` aplicam a mudança somente quando necessária. Sem a
  cláusula, tentar adicionar uma coluna existente volta a ser erro explícito.
- **`DROP TABLE IF EXISTS`**: honra o `IF EXISTS`. Sem isso toda importação
  num banco novo começava com um erro por tabela.
- **`DEFAULT CURRENT_TIMESTAMP`** (com ou sem parênteses): é um default
  dinâmico real. O relógio é avaliado em cada `INSERT`, inclusive depois de
  reconstruções de tabela e `ADD COLUMN`; `ALTER COLUMN SET/DROP DEFAULT`
  também o cria ou remove. Datas e horas são comparadas pela representação
  ISO, não pelo inteiro interno de armazenamento.
- **`ON UPDATE CURRENT_TIMESTAMP`**: é persistido junto aos defaults, mas em
  marcador próprio. Em todo `UPDATE` que muda outra coluna, a hora é renovada;
  se a própria coluna temporal estiver no `SET`, o valor explícito prevalece.
  Funciona em `CREATE TABLE` e em `ALTER TABLE ADD COLUMN`.
- **Identidade de chave primária**: a PK SQL agora é persistida separadamente
  de `UNIQUE`, inclusive se for acrescentada por `ALTER TABLE`. Assim
  `SHOW INDEX`, `SHOW CREATE TABLE`, os catálogos PostgreSQL e `DROP PRIMARY
  KEY` usam a mesma definição. Bancos gravados antes desse metadado preservam
  a convenção histórica de considerar a primeira chave única como PK até uma
  alteração estrutural regravá-los.
- **Colunas `GENERATED ... AS (...)`**: são reconhecidas e recusadas
  explicitamente. O motor ainda não persiste a expressão nem a reavalia em
  `INSERT`/`UPDATE`; aceitá-las como uma coluna comum corromperia a semântica.
- **Instrução vazia** responde OK, como um `;` solto no MySQL.

Verificado por `make dumpcheck`, sobre saída **literal** de um `mysqldump`
guardada em `test/mysqldump.sql`, seguida de uma exportação pelo cliente real,
restauração em banco limpo e conferência dos dados.

#### Migrar um banco inteiro de MySQL/MariaDB

A receita é a canônica, sem ferramenta intermediária — o `CREATE DATABASE` e o
`USE` que o `--databases` emite são executados aqui como em qualquer servidor
MySQL:

```bash
mysqldump -u root --databases meubanco | \
  mysql --socket=/run/schipmyserver/schipmyserver.sock -u root --skip-ssl
```

Medido em 2026-08-29 contra o MariaDB 11.8 do mesmo host: **Zabbix 7.4, 207
tabelas, 576 MB, 11.100.016 linhas — zero erros e as 207 contagens exatas**;
e **phplist, 40 tabelas — zero erros, 40 contagens exatas**, ida e volta.

A volta (`mysqldump` daqui, recarregado no MySQL) recarrega sem erro. O que
**não** sobrevive idêntico à ida e volta, e por quê:

| Origem | Vira | Consequência |
|---|---|---|
| `col NOT NULL` sem `DEFAULT` | `col NOT NULL DEFAULT 0` / `DEFAULT ''` | nenhuma: é o valor implícito do próprio MySQL, materializado |
| `timestamp` | `datetime` | uma representação temporal só; perde a conversão de fuso e a faixa 1970–2038 |
| `char(n)` | `varchar(n)` | o padding de largura fixa não é preservado como tipo |
| `mediumblob` | `longblob` | só a classe declarada; o conteúdo é o mesmo |

Não há perda de dado em nenhuma delas. O que **era** perdido e foi corrigido
em 0.3.24 — porque quebrava a volta de verdade:

- **`AUTO_INCREMENT` não aparecia** em `SHOW CREATE TABLE`. O gerador sempre
  funcionou aqui; quem recarregasse o dump noutro MySQL é que ficava com um
  `int` comum, e a aplicação quebrava no primeiro `INSERT` sem id explícito.
- **O prefixo de índice** (`KEY k (col(255))`) não era impresso, embora
  persistido. MySQL e MariaDB **exigem** o prefixo para indexar `TEXT`/`BLOB`:
  o dump parava com `Specified key was too long`.
- **`LONGTEXT`/`MEDIUMTEXT` saíam como `TEXT`**, cortando em 64 KiB, na volta,
  tudo que passasse disso.
- **`datetime NOT NULL` sem `DEFAULT`** ganhava `DEFAULT '<data da criação da
  tabela>'`. `DEFAULT CURRENT_TIMESTAMP` e `ON UPDATE CURRENT_TIMESTAMP`
  também não eram impressos, embora funcionassem.

> Banco importado **antes** de 0.3.24 mantém no `.def` a data congelada do
> `datetime NOT NULL`; reimportar o dump resolve.

Consultas também podem usar funções e aritmética no predicado, por exemplo
`WHERE last_polled > UNIX_TIMESTAMP()-900`; o parser encaminha esse caso à
árvore de expressões em vez do atalho restrito de comparação com literal.

### Importar um `pg_dump`

Um dump gerado por `pg_dump` importa pela porta PostgreSQL, com **schema,
dados, chaves e índices**:

```bash
pg_dump -d meubanco > dump.sql
psql "host=host port=5416 user=app dbname=destino sslmode=disable" -f dump.sql
```

O que precisou existir:

- **`COPY … FROM stdin`** — é assim que o pg_dump traz os dados; não há um
  `INSERT` no arquivo inteiro. O servidor responde `CopyInResponse` e consome
  os `CopyData` até o `CopyDone`. Um `CopyData` **não** é uma linha: é um
  pedaço do fluxo, e uma linha pode ficar partida entre dois — tratar cada
  bloco como linha inteira corrompe a fronteira em qualquer dump maior que o
  buffer do cliente.
- **Nome qualificado por schema** (`public.autor`) em `CREATE`, `ALTER`,
  `DROP`, `CREATE INDEX … ON` e `REFERENCES`. O qualificador é descartado:
  aqui há um schema por banco.
- **`ALTER TABLE ONLY`**, **`USING btree`**, **`OWNER TO`**,
  **`CREATE`/`ALTER SEQUENCE`** — aceitos; os três últimos sem efeito.
- **`LOCK TABLE ... IN ACCESS SHARE MODE`** — aceito sem efeito. É o lock de
  leitura que o `pg_dump` toma antes de extrair cada tabela; a SchipDB ainda
  não implementa a matriz de locks do PostgreSQL.
- **`nextval('seq')` como default vira `AUTO_INCREMENT`** na coluna. É como o
  pg_dump materializa um `SERIAL`; aceitar e ignorar deixaria a coluna sem
  gerador, e o primeiro `INSERT` sem `id` falharia muito depois da importação.
- **`ALTER COLUMN SET/DROP DEFAULT`** com literal ou `CURRENT_TIMESTAMP`
  altera de fato o default persistente; `SET/DROP NOT NULL` reconstrói o
  nullmap e verifica as linhas existentes. No dialeto PostgreSQL, `NULL` em
  campo `NOT NULL` é erro; a compatibilidade permissiva histórica de MySQL
  permanece restrita ao dialeto MySQL.
- **`ADD CONSTRAINT … PRIMARY KEY|UNIQUE`** — o pg_dump declara a tabela sem
  chaves e as acrescenta depois, uma por `ALTER`. Sem isso o dump entrava e a
  **integridade não**, em silêncio.
- **`ADD CONSTRAINT … FOREIGN KEY`** — cria o índice da coluna filha, pela
  mesma regra do importador MySQL, registra a constraint e impõe a integridade
  e as ações referenciais quando os checks estão ligados. Várias FKs para o
  mesmo pai são aceitas; na 0.5.5, as elegíveis usam slots agrupados de 16 bytes.
- **Tipos por extenso**: `character varying(n)`, `timestamp without time
  zone`, `double precision`, `boolean` com `DEFAULT true`.
- **Tipos comuns de aplicação**: `JSONB` e arrays (`tipo[]`) são aceitos como
  texto longo para round-trip. Operadores e funções implementados nos lotes
  posteriores têm seu escopo registrado na [auditoria](references/7585e95a-compat_audit.md).

Verificado por `make pgdumpcheck`, sobre saída **literal** de um `pg_dump`
guardada em `test/pgdump.sql`.

### O backup deste servidor restaura no motor original (0.4.66)

`make backupcheck` fecha o ciclo nos dois dialetos: o `pg_dump` e o
`mariadb-dump` feitos aqui voltam ao PostgreSQL 17, ao MariaDB 11.8 e a este
servidor. O que mudou em 0.4.66, e que antes impedia a restauração:

- o modelo de índice só aparece quando **difere** do da tabela: um índice que
  herda sai `USING btree` (PG) ou sem `USING` (MySQL), e só a tabela declarada
  `schip64` leva `WITH (default_index=schip64)` / `DEFAULT_INDEX=schip64`;
- coluna `AUTO_INCREMENT` é publicada como `serial` completo — com as
  dependências em `pg_depend`, o pg_dump escreve o `DEFAULT nextval()` **depois**
  da sequência, em `ALTER TABLE ... SET DEFAULT`;
- as rotinas armazenadas saem no dump (`CREATE FUNCTION`, com assinatura,
  corpo e `LANGUAGE plpgsql`/`sql`), e com elas os gatilhos que as chamam;
- `VARBINARY(n)`, `BLOB`, `MEDIUMBLOB` e `LONGBLOB` continuam distintos no
  `SHOW CREATE TABLE`, em vez de todos virarem `LONGBLOB`;
- identificador com maiúscula ou palavra reservada sai citado no `indexdef`,
  no `nextval()` e na lista do `COPY`;
- nome de índice repetido entre tabelas (o MySQL só exige único por tabela)
  ganha o prefixo da tabela, porque o PostgreSQL o exige único no esquema;
- `CHECK` declarado pela porta MySQL é reescrito para o PostgreSQL —
  `` CHECK (json_valid(`col`)) `` vira `CHECK ((col IS JSON))`, e `IS JSON`
  passou a ser entendido também na entrada;
- gatilho com `UPDATE OF col` sai com a cláusula em SQL, e as linhas de
  gatilho saem em ordem de tabela, que é o que o pg_dump exige para não
  abortar com `unrecognized table OID`.

### `autocommit` desligado e a transação implícita

Com `autocommit = 0`, a transação começa no **próximo comando**, nunca na
própria DDL — é a regra do MySQL, e abri-la antes faria o `ROLLBACK` do
cliente desfazer a tabela recém-criada. Depois do commit implícito de um
`CREATE`/`ALTER`/`DROP`/`TRUNCATE`, a transação seguinte abre sozinha.

`SET AUTOCOMMIT = 0` é aceito **sem banco selecionado** e não abre transação
nenhuma — `@@in_transaction` continua 0, como no MariaDB 11.8. É o que o
driver manda logo após o handshake, antes de qualquer `USE`. Até 0.4.65 essa
forma (com espaços em volta do `=`) caía no executor e respondia `1046 No
database selected`; até 0.4.66 ela abria a transação na hora, e num servidor
com banco padrão que a conta não abre isso derrubava a conexão com 1049.
Coberto por `make dadocheck` (contra o MariaDB real) e `make transwirecheck`.

**Sem banco corrente** (cliente que conecta sem banco e sem `USE`), como no
MySQL: `CREATE TABLE zz.t`, `INSERT INTO zz.t`, `SELECT ... FROM zz.t` rodam
no banco que nomeiam, e `DATABASE()` continua `NULL`; `information_schema`
lista os bancos visíveis todos; `BEGIN` é aceito e a transação fica no banco da
primeira instrução qualificada até o `COMMIT`/`ROLLBACK`. Instrução não
qualificada responde `1046 No database selected`. O `-d` só vale quando é um
banco que a conta abre — então `DATABASE()` já o reporta na primeira
instrução; senão é ignorado. Até a 0.5.16~fase0.22 o `-d mysql` (cujo diretório só guarda
o catálogo de contas) fazia tudo isso responder `1049 Unknown database
'mysql'`. Coberto por `test/sem_banco_check.sh`.

### Palavra reservada como nome de coluna

Na porta PostgreSQL, `key`, `drop`, `set`, `update`, `index`, `add`, `replace`
e as demais palavras que **o PostgreSQL não reserva** valem como nome de
coluna, de índice e de tabela, sem aspas — é o que o pg_dump escreve e o que
o GLPI declara (`glpi_dashboards.key`). Até 0.4.65 o `CREATE TABLE` respondia
`CREATE` e criava só as colunas até a primeira dessas palavras; as demais
sumiam **sem erro**. Na porta MySQL elas seguem reservadas, como no MariaDB:
lá o nome precisa de crase.

**Exportação seletiva, compat15:** `make pgdumpselectcheck` executa os clientes
pg_dump/psql reais em banco descartável. Cobre `-t` por nome, schema e curinga,
`-T` para exclusão, ausência de correspondência, dump completo e nomes como
`"Dump.Mixed"`. A restauração preserva os dados e a proteção de CHECK NOT VALID.
Os provedores de catálogo continuam parciais; esse teste não demonstra
equivalência integral com os catálogos PostgreSQL.

Funções `LANGUAGE sql` **entram e funcionam** — o corpo é uma consulta cujo
primeiro valor é o retorno, e isso mapeia direto na árvore que o interpretador
já usa; não há um segundo interpretador.

**O que não entra:** o corpo em **PL/pgSQL** (recusado no `CREATE`, ver
Rotinas). E **`OWNER TO`, `GRANT` e `COMMENT ON` são aceitos sem efeito** — a posse e as permissões do dump **não** são
aplicadas; quem controla acesso aqui é o `GRANT` deste servidor.

### NOT NULL e modo de sessão (compat15)

Nos caminhos testados de INSERT e UPDATE, PostgreSQL e MySQL com STRICT
recusam NULL explícito em NOT NULL. Os erros são PG `23502` e MySQL
`1048 (23000)`, preservando os dados anteriores à instrução que falhou.

Na porta MySQL, desde 0.4.64, a sessão nasce com o `sql_mode` padrão do
MariaDB 11.8: `STRICT_TRANS_TABLES,ERROR_FOR_DIVISION_BY_ZERO,NO_AUTO_CREATE_USER,NO_ENGINE_SUBSTITUTION`.
Sem valor numa coluna NOT NULL sem DEFAULT, o INSERT é recusado com `1364`,
como no MariaDB. Aplicações que querem o modo permissivo, como Observium e
WordPress, desligam o STRICT na própria sessão
(`` SET SESSION `sql_mode` = '...' ``). Até 0.4.63 o padrão era só
`NO_ENGINE_SUBSTITUTION`, e o INSERT gravava zero ou 1970-01-01 em silêncio.

No MySQL sem STRICT, NULL numérico/texto recebe o valor implícito do tipo
(zero/string vazia), inclusive quando há um DEFAULT declarado diferente.
Uma coluna omitida continua recebendo seu DEFAULT declarado.

**Exceção legada para o Observium:** INSERT de uma única linha com NULL
explícito também é permissivo sem STRICT. Isso difere do MySQL real e não
deve ser contabilizado como equivalência em testes diferenciais. A cobertura
é a regressão SQL em `make dmlcheck`; o fluxo real do Observium não foi
reexecutado no compat15.

### `PREPARE`, `EXECUTE` e `DEALLOCATE`

No compat15, parâmetros em LIMIT/OFFSET e consultas preparadas a
`information_schema.tables` funcionam nos dois protocolos. A validação
antecipada continua recusando colunas inexistentes e limites literais
inválidos; EXECUTE verifica os valores recebidos. `make prepcheck` passou
72 verificações; o protocolo binário é coberto separadamente por stmtcheck.

O comando existe **nas duas portas**, com a sintaxe de cada dialeto. Não
confundir com os prepared statements de **protocolo** (`COM_STMT_*` do MySQL,
`Parse`/`Bind` do PostgreSQL), que já existiam e são o que os drivers usam:
esses continuam funcionando e não mudaram.

```sql
-- MySQL: marcador `?`, parâmetros só por variável de sessão
PREPARE p FROM 'SELECT nome FROM itens WHERE valor > ?';
SET @piso = 20;
EXECUTE p USING @piso;
DEALLOCATE PREPARE p;          -- `DROP PREPARE p` também vale

-- PostgreSQL: marcador `$n`, parâmetros literais entre parênteses
PREPARE p (numeric) AS SELECT nome FROM itens WHERE valor > $1;
EXECUTE p (20);
DEALLOCATE p;                  -- ou `DEALLOCATE ALL`
```

O tratamento vive em **duas camadas**, e as duas são necessárias:

- **`EXECUTE` é expandido na camada de protocolo** e o texto resultante é
  reapresentado ao despachante, como se fosse um comando novo. Sem isso o
  comando só alcançaria o que o motor sabe fazer, e `SET`, `SHOW VARIABLES`,
  `COMMIT` e `information_schema` são respondidos **acima** dele. Não é só
  divergência com o MySQL, que prepara todos eles: o caminho **binário** deste
  mesmo servidor já os alcançava, porque `COM_STMT_EXECUTE` chama `My_query`.
  O texto estava fraco onde o fio era forte.
- **`PREPARE`, `DEALLOCATE` e o `EXECUTE` de dentro de rotina ficam no motor**,
  como o `CALL`. É o que faz as duas portas ganharem de uma vez e o que permite
  **SQL dinâmico dentro de rotina armazenada** — o único uso real do comando,
  já que driver nenhum manda `PREPARE` em texto:

```sql
CREATE PROCEDURE conta(IN tab VARCHAR(32))
BEGIN
  DECLARE s VARCHAR(200);
  SELECT CONCAT('SELECT COUNT(*) FROM ', tab) INTO s;
  SET @s = s;
  PREPARE q FROM @s;
  EXECUTE q;
  DEALLOCATE PREPARE q;
END;
```

O registro é de **sessão**: um `PREPARE` de uma conexão não é visível para
outra, mesmo que as duas estejam no mesmo worker e no mesmo banco. Teto de 32
statements por conexão no MySQL e 16 no PostgreSQL; passar disso é recusado,
não descartado em silêncio.

No PostgreSQL, o namespace é o mesmo do `Parse` de protocolo: criar de novo um
nome já existente é erro até `DEALLOCATE`/`Close`. No MySQL, `PREPARE` textual
reutiliza o nome e substitui o statement anterior, como no servidor original.

**A substituição é textual**, com o valor devidamente escapado — a engine não
tem parâmetro. Duas consequências, ambas medidas e não estimadas:

- `EXECUTE` com valores diferentes gera **texto diferente**, então erra o
  cache de plano do mesmo jeito que uma consulta comum com literais variáveis.
  `PREPARE` aqui é compatibilidade sintática, **não** otimização. O caminho
  binário tem exatamente a mesma propriedade.
- o valor **não vira comando**: `'ze; DROP TABLE t; --'` entra como dado.

**Cada dialeto tem a sua própria lista do que dá para preparar**, e elas
diferem de verdade — ser mais permissivo que o original também é divergência, e
aparece no teste diferencial:

- **PostgreSQL** só prepara comando com **plano**: `SELECT`, `INSERT`,
  `UPDATE`, `DELETE`, `VALUES`, `WITH` e `TABLE`. `PREPARE p AS SET …` é erro
  de sintaxe lá, e aqui também.
- **MySQL** prepara quase tudo — `SET`, `SHOW`, `COMMIT`, DDL —, menos `USE`.

No PostgreSQL, o parâmetro do `EXECUTE` pode ser **qualquer expressão**
(`EXECUTE p (20 + 21)`, `EXECUTE p (upper('ab'))`): a lista vai inteira para o
motor avaliar, em vez de um segundo avaliador aqui que divergiria dele na
primeira função acrescentada. O caminho de literal puro não paga essa consulta
extra. `EXPLAIN EXECUTE p` mostra o plano do comando preparado. E o nome do
statement segue a regra do PostgreSQL: sem aspas é dobrado para minúsculas
(`PREPARE Foo` casa com `EXECUTE foo`), com aspas mantém a caixa.

O que é recusado com mensagem, não aceito calado:

| forma | por quê |
|---|---|
| `PREPARE p FROM 'PREPARE …'` (ou `EXECUTE`/`DEALLOCATE`) | o corpo reentra no executor |
| `EXECUTE p USING 3` (MySQL) | o MySQL também só aceita `@variável` ali |
| `PREPARE p FROM 'USE x'` (MySQL) | o MySQL não prepara `USE` |
| `PREPARE p AS SET …` (PostgreSQL) | lá só se prepara comando com plano |
| aridade diferente da declarada | `espera N parâmetro(s), recebeu M` |

Divergências declaradas em relação aos originais:

- no MySQL, `@a` é guardado como **texto** na conexão — o tipo já se perdeu
  antes do `EXECUTE`. Um valor que *pareça* número sai sem aspas, então
  `SET @a='007'` chega à consulta como `7`. O caminho binário não tem esse
  problema porque recebe o tipo no fio.
- o `EXECUTE` que roda **dentro de rotina** é resolvido no motor, onde não há
  despachante: `SET`, `SHOW` e `COMMIT` preparados não valem ali — o mesmo que
  já valia para qualquer comando desses dentro de um corpo.
- dentro de rotina, o texto dinâmico se monta com `SELECT CONCAT(…) INTO v`,
  não com `SET v = CONCAT(…)`: o avaliador de expressão do corpo é próprio e
  não conhece as funções embutidas.
- `$tag$` do PostgreSQL é respeitado na contagem de parâmetros (um `$1` lá
  dentro é texto, não marcador), mas o lexer do motor ainda não executa essa
  forma.
- no PostgreSQL, `pg_prepared_statements` traz `parameter_types` vazio quando
  o `PREPARE` não declarou a lista (o original **infere** os tipos), e
  `generic_plans`/`custom_plans` sempre zero — não há plano genérico a contar.

### Rotinas armazenadas

`CREATE PROCEDURE` com parâmetros `IN`, `CALL`, `DROP PROCEDURE` e
`SHOW PROCEDURE STATUS`, **nas duas portas** e sobre o mesmo catálogo:

```sql
CREATE PROCEDURE caros(IN piso DOUBLE)
  SELECT nome FROM itens WHERE valor > piso ORDER BY valor;

CALL caros(20);
```

O corpo pode ser um comando SQL ou um bloco `BEGIN … END` com variáveis
locais, `IF`/`ELSEIF`/`ELSE`, `WHILE`/`LOOP`/`REPEAT` com `LEAVE`/`ITERATE`,
`SELECT … INTO`, e **cursores** com `DECLARE CONTINUE HANDLER FOR NOT FOUND`:

```sql
CREATE PROCEDURE mediana(IN piso DOUBLE)
BEGIN
  DECLARE quantos BIGINT DEFAULT 0;
  SELECT COUNT(*) INTO quantos FROM itens WHERE valor > piso;
  IF quantos = 0 THEN SELECT 'nenhum' AS faixa FROM itens WHERE id = 1;
  ELSE SELECT 'varios' AS faixa FROM itens WHERE id = 1;
  END IF;
END
```

As definições vivem em `sets/table.routines`, dentro do banco, e sobrevivem a
reinício. O corpo é **validado no `CREATE`** — erro de sintaxe aparece para
quem escreve a rotina, não para quem a chama.

A substituição é por *token*, não por texto: o nome do parâmetro não é trocado
dentro de um literal, de um comentário nem no meio de um identificador maior. E
um argumento de texto volta como **dado**, nunca como SQL.

Um laço sem fim é **interrompido** com erro em vez de prender o worker — que
multiplexa outras conexões.

O cursor é **materializado** no `OPEN`, com teto de linhas declarado. Um
`FETCH` esgotado sem handler é erro, não silêncio — um laço que segue com o
valor da volta anterior produz resultado errado sem sinal.

Parâmetros `OUT`/`INOUT` funcionam com variáveis de sessão:

```sql
SET @n = 0;  CALL conta(@n);  SELECT @n;
```

`@x` é estado da **conexão** — `SET @x = <valor>` e `SET @a = @b` guardam, e
`SELECT @x` lê. O argumento de um `OUT`/`INOUT` tem de ser `@nome`: sem um
lugar nomeado para escrever, o valor não teria onde pousar.

Funções de usuário são chamáveis **dentro de uma expressão**:

```sql
CREATE FUNCTION faixa(v BIGINT) RETURNS VARCHAR(20)
BEGIN IF v > 2 THEN RETURN 'alto'; ELSE RETURN 'baixo'; END IF; END

SELECT nome, faixa(id) FROM itens WHERE faixa(id) = 'alto' ORDER BY nome;
```

A função é avaliada **por linha**, e vale na projeção, no `WHERE` e junto com
`ORDER BY`. Aridade errada é recusada no parse; uma falha dentro do corpo vira
erro da consulta, nunca `NULL` silencioso. Funções **embutidas** da engine
(`UPPER`, `NOW`…) não podem ser chamadas de dentro de um corpo de rotina — o
avaliador da linguagem é outro — e são recusadas com o nome.

Uma rotina pode devolver **vários result sets**:

```sql
CREATE PROCEDURE dois() BEGIN SELECT id FROM itens; SELECT nome FROM itens; END
```

No MySQL isso exige que o cliente tenha negociado `CLIENT_MULTI_RESULTS` — as
bibliotecas o fazem por conta própria; sem a capacidade, o segundo é recusado
em vez de deslocar a conexão. No PostgreSQL não há nada a negociar.

As rotinas aparecem em `SHOW PROCEDURE/FUNCTION STATUS`,
`information_schema.ROUTINES` e no `\df` do psql — as três saem do mesmo
catálogo.

**O corpo principal é SQL/PSM**, nas duas portas. Um cliente PostgreSQL cria e
chama rotinas normalmente escrevendo o corpo nessa sintaxe. Funções
`LANGUAGE sql` simples, como as que um `pg_dump` costuma emitir, também entram:
o corpo é uma consulta e o retorno é o primeiro valor. Corpo em **PL/pgSQL**
continua recusado no `CREATE`, para não aceitar algo que só falharia na chamada.

Ainda **não** existem, e recusam com erro declarado: handler para condição que
não seja `NOT FOUND`, e rótulo de laço (recusada já no `CREATE`, porque na chamada seria tarde). Desenho e
decisões em [`ROTINAS.md`](ROTINAS.md).

Para lógica disparada por **escrita** e não por chamada, os **triggers** são
completos (`CREATE TRIGGER`, `SHOW TRIGGERS`, `SHOW CREATE TRIGGER`).

### Transação com outra conexão no mesmo banco

Conexões atendidas pelo **mesmo worker** compartilham um handle do banco, e o
desfazer em memória vive nele. A transação agora tem dono explícito por
conexão: outra sessão pode manter o mesmo banco aberto sem fazer `COMMIT` ou
`ROLLBACK` no trabalho da dona. `make pgcheck` força `-w 1` para validar esse
caso contra a libpq oficial.

Vale igual nas duas portas — não é do dialeto PostgreSQL. Escrita normal
(autocommit) não é afetada: propaga imediatamente entre conexões e entre
protocolos. Enquanto a transação está aberta, outra conexão que selecione o
mesmo banco **espera** — em qualquer worker — até o `COMMIT`/`ROLLBACK`. Duas
transações simultâneas no mesmo banco não existem: a posse é tomada por
compare-and-swap, e quem perde a corrida recebe erro em vez de abrir uma
transação paralela.

`COMMIT`/`ROLLBACK` solto, **sem** recusa antes, continua sucesso — é o que os
dois dialetos fazem.

Enquanto uma transação está aberta, outra conexão **espera** em vez de ler as
linhas ainda não confirmadas. Verificado com dois clientes em workers
diferentes: o segundo bloqueia, acorda no `ROLLBACK` e lê o valor anterior.

### Diagnóstico

`SCHIPMY_PGTRACE=1` registra em stderr **toda** consulta que o cliente manda.
Cada driver introspecta de um jeito próprio, e essa é a forma direta de ver o
que o seu está pedindo.

### Testes

| alvo | contra |
|---|---|
| `make pgcheck` | libpq oficial |
| `make jdbccheck` | pgjdbc oficial, em configuração padrão |
| `make pgtlscheck` | TLS e `REQUIRE SSL`, com o psql |
| `make pgpolicycheck` | política de conta nas duas portas |
| `make scramcheck` | SCRAM contra o vetor da RFC 7677 |

O desenho e o porquê de cada decisão estão em
[`DIALETO_POSTGRES.md`](DIALETO_POSTGRES.md).

---

## 11. Dialeto MSSQL (T-SQL)

O daemon atende clientes **Microsoft SQL Server** via protocolo **TDS 7.4** numa terceira porta (padrão `1416`),
sobre os mesmos dados e o mesmo catálogo de contas (`myauth`).

```bash
SCHIPMY_PORT=3316 SCHIPMY_PG_PORT=5416 SCHIPMY_MSSQL_PORT=1416 schipmyserverd -s segredo
sqlcmd -S 127.0.0.1,1416 -U root -P segredo -d teste -Q "SELECT TOP 5 [id], [nome] FROM [dbo].[itens]"
```

A opção `-M <porta>` ativa o listener MSSQL (ou a variável de ambiente `SCHIPMY_MSSQL_PORT`).
Com as três portas definidas (`SCHIPMY_PORT`, `SCHIPMY_PG_PORT`, `SCHIPMY_MSSQL_PORT`), MySQL,
PostgreSQL e MSSQL rodam simultaneamente na mesma instância.

### 11.1 Sintaxe característica do T-SQL
- **Delimitadores com colchetes:** Identificadores entre colchetes como `[coluna]` ou `[tabela].[coluna]`
  são tratados nativamente. Para garantir compatibilidade com o sistema de arquivos Linux, identificadores
  entre colchetes são normalizados para minúsculas (ex: `[ITENS]` -> `itens`).
- **Remoção de prefixo de esquema:** Prefixos como `[dbo].[tabela]` e `dbo.[tabela]` são removidos
  transparentemente antes da execução na SchipDB.
- **Literais Unicode:** Literais de texto com prefixo `N'...'` (ex: `N'São Paulo'`) e aspas simples
  escapadas `''` (ex: `N'd''água'`) são processados nativamente.
- **Cláusula TOP:** `SELECT TOP <n>` e `SELECT TOP (<n>)` são reescritos internamente para `LIMIT <n>`
  preservando `WHERE`, `ORDER BY` e projeções.
- **Funções Escalares:**
  - `LEN(str)` é mapeado para `length(str)`.
  - `ISNULL(expressao, padrao)` é mapeado para `ifnull(expressao, padrao)`.
  - `GETDATE()` é mapeado para `now()`.
- **Variáveis de Sistema e Escalares MSSQL 2022:**
  - `@@VERSION` (emulação do SQL Server 2022 RTM).
  - `SERVERPROPERTY('ProductVersion')`, `SERVERPROPERTY('Edition')`, `SERVERPROPERTY('EngineEdition')`, `SERVERPROPERTY('Collation')`.
  - `@@SERVERNAME`, `DB_NAME()`, `SCHEMA_NAME()`, `@@SPID`, `@@OPTIONS`, `@@TRANCOUNT`, `SCOPE_IDENTITY()`.
- **Comandos de Sessão (SET):**
  - Instruções de configuração de sessão comuns disparadas por drivers e clientes são interceptadas e respondidas com sucesso:
    `SET NOCOUNT ON/OFF`, `SET QUOTED_IDENTIFIER ON/OFF`, `SET ANSI_NULLS ON`,
    `SET ANSI_PADDING ON`, `SET ANSI_WARNINGS ON`, `SET CONCAT_NULL_YIELDS_NULL ON`,
    `SET TRANSACTION ISOLATION LEVEL ...`, `SET LOCK_TIMEOUT ...`, `SET ARITHABORT ON`.
- **Transações T-SQL:**
  - Suporte a `BEGIN TRAN`, `BEGIN TRANSACTION`, `COMMIT TRANSACTION` e `ROLLBACK TRAN`.
  - Controle de aninhamento com `@@TRANCOUNT`.

### 11.2 Catálogos e Metadados do Sistema
O servidor emula as visões e tabelas de catálogo do SQL Server utilizadas por ferramentas de administração e clientes:
- `sys.tables` e `[sys].[tables]`
- `sys.columns` e `[sys].[columns]`
- `sys.databases` e `[sys].[databases]`
- `sys.types` e `[sys].[types]`
- `sys.schemas` e `[sys].[schemas]`
- `INFORMATION_SCHEMA.TABLES` e `[INFORMATION_SCHEMA].[TABLES]`
- `INFORMATION_SCHEMA.COLUMNS` e `[INFORMATION_SCHEMA].[COLUMNS]`

### 11.3 Suítes de Teste
| alvo | contra | contagem |
|---|---|---|
| `make tdscheck` | protocolo TDS 7.4 (handshake, login7, Pre-Login) | 16 |
| `make mssqlcheck` | conformidade de dialeto T-SQL em 11 famílias de teste | 92 |

O desenho e o porquê de cada decisão estão em [`DIALETO_MSSQL.md`](DIALETO_MSSQL.md).

---

## 12. Testes

Todos comparam com algo **externo** em vez de conferir a si mesmos.

| alvo | prova | contagem |
|---|---|---|
| `check` | protocolo, pela libmariadb oficial | 20 |
| `sqlcheck` | regressão do SQL que já existia | 17 |
| `stmtcheck` | prepared statements, protocolo binário | 7 |
| `prepcheck` | o **comando** `PREPARE`/`EXECUTE`/`DEALLOCATE`, nos dois dialetos | 65 |
| `qcheck` | metadados e `information_schema` | 9 |
| `transcheck` | transações pela API C | 39 |
| `transwirecheck` | as mesmas transações pelo fio, incluindo `Pt`/`Lt` desfeito no ROLLBACK | 49 |
| `joinordcheck` | escolha de ordem de junção | 6 |
| `dmlcheck` | valores de DML e semântica de NULL | 75 |
| `joinncheck` | junções N-árias, **MariaDB como oráculo** | 19 |
| `forupdcheck` | `FOR UPDATE` com dois processos disputando | 2 |
| `dialetocheck` | 484 construções, **MariaDB como árbitro** | 484 |
| `triggercheck` | triggers genéricas | 29 |
| `zbxtriggercheck` | triggers do dump real | 16 |
| `authcheck` | contas, grants, roles, limites e acesso ao banco | 243 |
| `tlscheck` | TLS e `REQUIRE` | 7 |
| `statusworkerscheck` | contadores compartilhados entre workers | 13 |
| `schemaworkerscheck` | recarga de schema entre workers, e o prazo da espera por transação alheia | 20 |
| `observiumquerycheck` | formas de consulta do Observium, **autocontido**; afirma VALOR | 124 |
| `zbxcheck` | formas de SQL do Zabbix server 7 | 41 |
| `tdscheck` | protocolo TDS 7.4 puro (MSSQL): conexão, handshake Pre-Login, Login7, escalares | 16 |
| `mssqlcheck` | conformidade e sintaxe do dialeto T-SQL em 11 famílias (colchetes, TOP, DDL, DML, transações) | 92 |
| `subspace_testmysql` | suíte exaustiva do dialeto MySQL na porta 3316 no banco `testmysql` (subspace) | 60 |
| `subspace_testpg` | suíte exaustiva do dialeto PostgreSQL na porta 5416 no banco `testpostgresql` (subspace) | 41 |
| `subspace_check` | bateria completa de dialetos no servidor `subspace` (porta 3316 + 5416) | 101 |
| `fleetprotocheck` | protocolo do Fleet entre agentes, sem rede: voto, adoção do log, montagem de fragmentos | — |
| `fleetlocalcheck` | clientes C independentes e SQL, leitores, BF, DDL, falhas e cópia nos três nós | — |
| `fleethostcheck` | cluster de programas C com schipfleetd, sem servidor SQL, parada e recuperação | — |

Os testes do Fleet com três nós locais são scripts em `test/`, rodados com
`sh test/<nome>_check.sh [binário] [porta_base]`. Cada um compara os três nós
entre si e com o que o cliente recebeu como confirmado:

- `fleet_local`
- `fleet_falha`
- `fleet_particao`
- `fleet_divergente`
- `fleet_dialetos`
- `fleet_copia`
- `fleet_grande`
- `fleet_decisao_tardia`
- `fleet_reinicio`

O teste longo, com Zabbix real e falhas em rodízio, é o
`scripts/fleet_longo.sh`.

### Onde os bancos de teste são criados

Sob **`/schip/smytest/`**, definido por `SMYROOT` no Makefile. Fora da árvore
do projeto de propósito: banco criado dentro dela entra no `git add` e o commit
fica gigante.

```bash
make cleandb     # remove /schip/smytest inteiro
```

Cada alvo mantém a **sua** subraiz. Não é preciosismo: o catálogo de contas
vive em `<raiz>/mysql/sets/*.auth`, então uma raiz única faria os testes
herdarem usuários uns dos outros — e o `authcheck` deixaria contas ao lado dos
bancos de produção.

### Um princípio dos testes

Vários deles têm um **guarda contra o próprio sucesso vazio**. O `forupdcheck`
falha se, *sem* o lock, também não houver perda — porque aí não houve
concorrência e a aprovação foi sorte. O `joinncheck` recusa comparação de
conjuntos vazios. O `dialetocheck` marca "inválido nos dois" quando nem o
MariaDB aceita, para que erro de quem escreveu o teste não vire item de
trabalho inventado.

Isso não é rigor decorativo: a primeira versão do `forupdcheck` media
exatamente **nada** — usava `UPDATE nextid = nextid + 1`, que já é atômico por
conta própria — e foi o guarda que denunciou.

---

## 13. Limitações conhecidas

Reais, e importam para quem for usar.

**Roda um Zabbix de verdade desde 2026-08-29** (207 tabelas, ~11 milhões de
linhas, protocolo PostgreSQL), e o esquema oficial 7.4 carrega sem filtro —
incluindo as 64 funções PL/pgSQL e os 65 gatilhos do `changelog`. O que
continua valendo do aviso antigo: cobertura de **forma** de SQL é condição
necessária, não suficiente, e o `observiumquerycheck` afirma valor apenas
sobre as formas que **nós** listamos. Nenhuma instalação nova é prova de que
não há uma consulta que ninguém emitiu ainda.

**Atualização de 2026-09-08:** há [novas medições no pacote instalado 0.3.85](benchmark-filas-2026-09-08.md),
com 8.000 sessões MySQL, rajadas MySQL/PostgreSQL, clientes lentos e escrita
concorrente com três repetições e CPU do servidor. Para esses cenários, usar
os números novos; os ensaios de agosto abaixo permanecem como histórico.

A [otimização de conexões](otimizacao-conexoes-2026-09-08.md) descreve as
mudanças posteriores, sua validação e os limites que continuam existindo.
Essas mudanças e as [correções do pg_dump](correcao-pgdump-2026-09-08.md)
foram incluídas no [pacote normal 0.3.86, instalado nos dois hosts](atualizacao-0.3.86.md).
Os pacotes `-queue-bench` e `-pgdump-bench` são instalações isoladas de teste.
O [teste de deleção com 20 milhões de registros](delecao-concorrente-20m-2026-09-08.md)
amplia a cobertura com threads, processos e clientes disputando as mesmas linhas.
A [correção de IN grande na 0.3.87](correcao-in-grande-2026-09-09.md) cobre
listas acima de 8 KiB e um milhão de IDs, incluindo o problema observado no Observium.

**Concorrência: medida agora, e o que ela mostrou.** O `concurrencycheck`
(2026-08-28/29) exercita escrita paralela por processos e leitura concorrente
com escrita. Antes dele só havia leitura via `mariadb-slap`, e o `MANUAL` dizia
que nada de concorrência tinha sido medido.

O que ficou estabelecido, e não é confortável:

- **Escrita concorrente é CORRETA**: `UPDATE` na mesma linha não perde
  incremento, `INSERT` de chaves disjuntas não perde linha, e nada é recusado
  sob disputa.
- **Mas escala ao contrário com o número de workers** — ver o parágrafo sobre
  isso adiante.
- **Leitura suja existe e foi medida.** Um leitor em OUTRO worker enxerga
  transação ainda não confirmada. Com a janela alargada para 2 ms, ~0,25% das
  leituras pegam o estado pela metade. É consequência do desenho: o desfazer
  vive na memória do processo dono, e conexão de outro processo não participa
  dele. O teste **reporta** o número em vez de afirmá-lo — com 2 ocorrências em
  800 leituras, uma asserção falharia de forma intermitente, e suíte que falha
  às vezes ensina a ignorá-la.

Continua sem medição: leitura e escrita disputando o **mesmo conjunto de
linhas** sob carga alta, e o comportamento com centenas de conexões.

**Transações não isolam e não sobrevivem a queda do processo.** Sem detecção
de deadlock — o que existe é o prazo de espera (1205, `SCHIPMY_LOCK_WAIT`),
que impede o travamento eterno mas não distingue um ciclo de espera de uma
transação simplesmente longa. Tabela com `Pt`/`Lt` **participa** da transação
desde que o desfazer passou a restaurar as células `.lkn`; blob continua fora.
(Seção 6.)

**A queda de escrita concorrente é COLOCAÇÃO DE CPU, não trava.** Medido em
2026-08-29, 4 workers e 2 clientes, cinco execuções cada:

| | vazão (escritas/s) |
|---|---|
| processos livres | 7523, 1146, 10397, 1117, 10092 — varia 9× |
| **todos fixados num núcleo** (`taskset -c 0`) | 12102, 12058, 12043, 12041, 12054 — **varia menos de 0,5%** |

Fixar no mesmo núcleo **elimina a queda**. O custo aparece quando dois
processos worker escrevem o mesmo banco em núcleos diferentes, e é compatível
com tráfego de coerência sobre as páginas `mmap` compartilhadas: não há
syscall a mais, não há trava disputada, e a CPU do servidor fica baixa.

Sete hipóteses foram medidas e **descartadas**, o que vale registrar para
poupar o caminho: recuo da engine (nunca dispara — `Tdb_begin` não falha),
disputa da palavra de posse (zero), estacionamento pré-despacho (zero),
intervalo de sondagem do epoll (1 ms igual a 5 ms), qual e quantos workers
atendem (sempre 2), disputa de linha quente (some sem ela), e transporte
(socket Unix desaba igual ao TCP).

Mitigação prática: para escrita concentrada num banco só, **menos workers** ou
**afinidade de CPU**. O padrão (`workers = núcleos`) é o pior caso.

**Mais workers deixam a escrita concorrente MAIS LENTA, no mesmo banco.**
Medido em 2026-08-28 com `make concurrencycheck` (400 operacoes por cliente,
4 repeticoes):

| | 2 clientes | 8 clientes | 32 clientes |
|---|---|---|---|
| **1 worker** | **26.238/s** | **34.888/s** | ~35.000/s |
| 4 workers | ~1.440/s | ~3.400/s | ~8.900/s |
| 8 workers | ~1.430/s | ~2.400/s | ~7.500/s |

Com um worker so', a vazao de escrita ESCALA com a concorrencia e a variacao
entre repeticoes fica abaixo de 1%. Com varios, ela desaba e vira bimodal — a
mesma medida da 19.833 ou 1.421 conforme o sorteio.

A causa e' a posse do banco, que e' por PROCESSO: conexoes do mesmo worker
compartilham o `Tdb` e nao disputam nada, enquanto dois workers escrevendo no
mesmo banco serializam pela palavra de posse (`.trans`), e o perdedor dorme
enquanto o banco fica ocioso — medido, 0,15 s de CPU para 1,17 s de relogio,
87% parado.

**Nao e' ajuste de espera.** Quatro estrategias foram medidas e nenhuma
recuperou a vazao: recuo mais curto, recuo crescente, espera girando em
leitura, e futex acordado pela liberacao. Todas ficam na mesma faixa. O custo
esta' na serializacao entre processos, nao em como se espera por ela.

Consequencia pratica: para carga de ESCRITA concentrada num banco so', menos
workers e' melhor — o padrao (`workers = nucleos`) e' o pior caso. Leitura nao
toma posse e nao sofre disso, entao a escolha depende da mistura da carga.

**`FOREIGN KEY`: imposta nos dois lados.** Gravar linha
filha cujo pai não existe é recusado com **1452** (`23000`; PG `23503`), como
no MySQL. Valor `NULL` passa — é a semântica de SQL. Do lado do pai, `ON DELETE`/`ON UPDATE CASCADE` propagam, `SET NULL` apaga a
ligação, e `RESTRICT`/`NO ACTION` — ou nenhuma ação declarada, que é o padrão
do MySQL — recusam com **1451** enquanto houver filho. Escrita gerada por
cascata não é reverificada: ela é o mecanismo de integridade, e reverificá-la
criaria impasse de ordem, porque `ON UPDATE CASCADE` grava a chave nova nos
filhos antes de o pai passar a tê-la. Cascata em cadeia tem teto de
profundidade, para interromper recursão excessiva em vez de entrar em laço infinito.

As listas agrupadas participam do rollback/savepoint e preservam triggers.
Autorreferências e exclusões cíclicas são tratadas guardando os recids dos
pais no contexto da operação. Relações desativadas por referências órfãs
continuam usando SQL; a aceleração volta após correção dos dados e rebuild.

Dois freios existem e são deliberados. `SET FOREIGN_KEY_CHECKS=0` desliga a
imposição na sessão — todo `mysqldump` emite isso no cabeçalho, porque a
restauração insere filho antes do pai; sem honrar a variável, impor
integridade quebraria toda restauração. E `SCHIPMY_FK_ENFORCE=0` desliga no
servidor inteiro, sem recompilar, para reverter caso a imposição recuse
escrita legítima.

O metadado da constraint só existe para o que foi declarado a partir da
0.3.15. Banco importado antes disso não tem constraint registrada e, portanto,
nada é imposto nele até que as declarações sejam reaplicadas — ver
`docs/OBSERVIUM_OPERACAO.md`.

**`ORDER BY` ordena por um prefixo do valor, e isso é deliberado.** A chave de
ordenação cabe num `Tsql_val` (`SQL_MAX_TXT`), então dois valores que só diferem
depois disso empatam e a ordem entre eles não é definida. Não é divergência de
semântica: o MySQL tem `max_sort_length` (padrão 1024) e documenta que apenas os
primeiros N bytes de cada valor entram na ordenação. A diferença é a constante,
não a natureza. O que é garantido — e está coberto — é que a ordenação não perde
nem duplica linha.

**CTE: projeção, `WHERE` e `LIMIT` externos.** `WITH x AS (Q) SELECT campos
FROM x` vale, com `WHERE <coluna> <op> <literal>` e `LIMIT` **do lado de fora**
— decididos linha a linha na passagem, sem materializar resultado
intermediário nem criar tabela temporária. A coluna do `WHERE` externo pode
não estar na projeção: `SELECT a FROM x WHERE b > 5` é legítimo.

Continuam **recusados com mensagem**, não ignorados: `ORDER BY` e `GROUP BY`
externos, CTE em `JOIN`, mais de uma CTE e `WITH RECURSIVE`. Esses exigem
consultar o resultado intermediário, e o motor não sabe fazê-lo — materializar
em tabela temporária resolveria, ao custo de criar e derrubar tabela a cada
consulta, exercitando o caminho de catálogo onde já viveu corrupção. A troca
não compensa enquanto a forma simples atende.

**Fora das matrizes, e portanto não medido:** views, tipos de data/hora além
dos exercitados, charsets e collations além de utf8mb4, `information_schema`
completo. Não sei se falta ou funciona — não está medido. (Saíram desta lista
por terem cobertura própria: `EXPLAIN`, `SHOW CREATE TABLE`, e as rotinas
armazenadas — `CREATE FUNCTION`/`PROCEDURE`, `CALL`, `PREPARE`/`EXECUTE` e
gatilhos, incluindo a grafia PL/pgSQL, cobertos por `triggercheck`,
`zbxtriggercheck` e `prepcheck`.)

**Administração MySQL ainda parcial.** `CHECK TABLE` verifica árvore e
registro→índice; `SHOW TABLES LIKE` respeita curingas. `SHOW [FULL]
PROCESSLIST` lista as conexões de **todos** os workers, a partir de uma
tabela de slots na memória compartilhada anterior ao fork — a coluna `State`
sai vazia porque não há máquina de estados de execução para reportar, e
preenchê-la seria decorativo.

`SET [SESSION|GLOBAL] TRANSACTION ISOLATION LEVEL` aceita `READ COMMITTED` e
`READ UNCOMMITTED` — o que este servidor entrega, e o que pede menos — e
**recusa** `REPEATABLE READ` e `SERIALIZABLE` com erro 1235. `START
TRANSACTION WITH CONSISTENT SNAPSHOT` também é recusado; antes era aceito e
ignorado, e o dump saía com cara de snapshot sem ser um. `mysqldump
--single-transaction` continua indisponível pelo mesmo motivo de sempre — a
SchipDB não implementa REPEATABLE READ —, mas agora falha dizendo por quê em
vez de devolver erro de sintaxe.

`KILL [CONNECTION|QUERY] <id>` funciona entre workers. O pedido viaja pela
tabela de slots; `KILL QUERY` aborta a instrução em curso pelo callback de
cancelamento que o motor já consulta, e `KILL CONNECTION` acorda o worker dono
com `SIGUSR1` — o sinal só interrompe o `epoll_wait`, quem fecha o socket é a
varredura, porque sinalizar para matar derrubaria todas as conexões daquele
worker. Matar sessão alheia exige privilégio administrativo; a própria, não.
Id desconhecido devolve 1094, e uma consulta interrompida devolve 1317.

`ANALYZE`/`OPTIMIZE`/`REPAIR TABLE` devolvem a resposta padrão do MySQL para
um motor que não implementa a operação (`Msg_type` = `note`), e **não** "OK" —
o cliente concluiria que a tabela foi otimizada ou reparada. Tabela
inexistente continua erro. Para auditar índices de verdade use `CHECK TABLE`;
para compactar campos variáveis, `dbschip-admin -o trim` com o banco fora do
ar.

Ainda faltam estatísticas completas de servidor.

**Espera por transação alheia tem prazo.** Um comando que precisa do banco
enquanto outra conexão o mantém em transação fica estacionado — e, vencido
`SCHIPMY_LOCK_WAIT` (padrão 50 s, o mesmo de `innodb_lock_wait_timeout` no
MySQL), recebe **1205** `Lock wait timeout exceeded`. Antes a espera era
infinita: uma transação esquecida travava todo comando seguinte sobre aquele
banco, sem erro, sem log e sem fim. O prazo aparece em `SHOW VARIABLES` como
`innodb_lock_wait_timeout` e `lock_wait_timeout`; `SCHIPMY_LOCK_WAIT=0`
restaura a espera sem fim, para quem quiser pedir isso explicitamente.

**DDL não é transacional.** Cada `ALTER TABLE` que reconstrói tabela troca
arquivos e catálogo; use backup e janela de manutenção. Para recriar um índice
com o mesmo nome, emita `DROP INDEX` e `ADD INDEX` em instruções separadas;
ações combinadas ainda não têm ordenação MySQL completa.

**`DECIMAL`/`NUMERIC` exato** usa `Type_val`/`Type_uval` com escala fixa, e
vai a **38 dígitos** de precisão — `Tvar_size` escolhe a largura física pela
precisão declarada e passa a 16 bytes a partir de 20 dígitos. O teto de 18 era
artificial e custava caro: o PostgreSQL não tem inteiro sem sinal, então quem
precisa de um id de 64 bits sem sinal declara `numeric(20)`, e era isso que o
Zabbix fazia. O importador offline usa a **mesma** tabela de tipos do motor
(`Tsql_schema_type`), então os dois caminhos concordam.

**Transação aberta prende o worker.** A conexão em si não — o laço de eventos
por worker atende várias ao mesmo tempo (Seção 1). O que continua sendo estado
local do processo é o banco aberto, a transação e os statements preparados.

**Menores:**

- Plugin PAM não implementado (o resto da autenticação avançada está).
- `SAVEPOINT` não existe: `ROLLBACK` desfaz a transação inteira.
- `LIKE` passou a **não diferenciar maiúscula** (padrão do MySQL). Isso **muda**
  o comportamento anterior da engine para quem já usava a libschip embarcada.

---

### 13.1 Já corrigidos — ficam registrados porque mudaram comportamento

**Não são limitações.** Estão aqui porque cada um respondia *errado sem dar
erro*, que é a classe pior, e porque quem leu uma versão antiga deste manual
precisa saber que mudou. Se você está avaliando o servidor hoje, pule.

**O contador de geracao do catalogo de contas so' engatava com GRANT.** O
arquivo `mysql/sets/generation.auth` e' criado com `O_CREAT`, que falha
enquanto o diretorio nao existe -- o caso de um servidor sem GRANT nenhum. O
estado "nao ha' contador" e' PERMANENTE, entao cada comando voltava a
revalidar catalogo por catalogo: medido com strace, 5 `newfstatat` por
comando, todos devolvendo ENOENT. Criar o diretorio resolveu; a escrita com um
worker subiu de 19.800 para 26.238/s com 2 clientes e de 24.400 para 34.888/s
com 8 (+32% a +43%).

**`GROUP BY` e `DISTINCT` juntavam valores longos distintos.** A chave de
grupo tem 256 bytes e a de `DISTINCT`, 512; dois valores que só diferem
**depois** do corte produziam a mesma chave. Medido: duas linhas de 4.000
bytes que diferem no último byte davam **um** grupo. É resposta errada, não
linha perdida — a classe pior, porque o cliente não tem como desconfiar.
Corrigido acrescentando à chave o comprimento real e um hash FNV-1a do
conteúdo inteiro, **no lugar** do texto truncado (no fim ele era cortado junto
com o resto). Valor que cabe no buffer não paga nada.

**Literal de texto no `WHERE` estava limitado a 255 bytes.** O lexer guarda o
token em `val[SQL_MAX_TOKLEN]`, que trunca em 256 — o próprio header avisa que
ele "não serve para literais grandes" e manda ler o recorte cru. O `WHERE`
copiava de lá assim mesmo, então `col = '<mais de 255 bytes>'` comparava contra
um prefixo e **nunca casava**: falso negativo, sem erro. Corrigido remontando o
literal do texto do SQL. Junto foram dois defeitos vizinhos, os dois em valores
de comprimento variável: `LIKE` truncava o valor lido em 512 bytes (padrão que
olha o FIM não casava) e a comparação de igualdade media o cabeçalho `Tvarlen`
em vez do conteúdo acima do prefixo inline de 64 bytes.

## 14. Referência rápida

```sh
./install.sh
make examples
make check
# Instruções completas em INSTALL.md.
```

Com os pacotes instalados, os comandos abaixo usam o daemon disponível no sistema:

```bash

# subir
schipmyserverd -p 3306 -s segredo -d meubanco -w 8

# com TLS e socket Unix
schipmyserverd -p 3306 -S /tmp/schipmy.sock -C server.crt -K server.key -A ca.crt

# atendendo MySQL e PostgreSQL na mesma instancia
SCHIPMY_PORT=3316 SCHIPMY_PG_PORT=5416 schipmyserverd -s segredo

# ver o que um cliente PostgreSQL esta' pedindo
SCHIPMY_PGTRACE=1 SCHIPMY_PORT=3316 SCHIPMY_PG_PORT=5416 schipmyserverd -s segredo

# importar um dump MySQL
make import DUMP=/tmp/server.sql

# medir o dialeto contra o MariaDB
make dialetocheck

# conformidade PostgreSQL contra os clientes oficiais
make pgcheck jdbccheck pgtlscheck pgpolicycheck

# medir desempenho contra o MariaDB
make benchcmp

# apagar os bancos de teste
make cleandb
```

```sql
-- primeira conta (enquanto o catálogo está vazio, vale o -s legado)
CREATE USER 'admin'@'%' IDENTIFIED BY 'senha';
GRANT ALL ON *.* TO 'admin'@'%' WITH GRANT OPTION;

-- leitor restrito
CREATE USER 'leitor'@'%' IDENTIFIED BY 'x';
GRANT SELECT (hostid, host) ON meubanco.hosts TO 'leitor'@'%';

-- conferir
SHOW GRANTS FOR 'leitor'@'%';
SELECT user, host FROM mysql.user;
```

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*
