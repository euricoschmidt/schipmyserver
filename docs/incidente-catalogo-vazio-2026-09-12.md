> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Incidente: catálogo de contas vazio derrubou Zabbix/Observium/GLPI-fantasma — 12/09/2026

## Resumo

Instalar o WordPress (`CREATE USER 'wordpress'@...`) coincidiu com o
`zabbix-server` (protocolo PostgreSQL, banco `zabbix_pg`, usuário `zbxpg`)
entrar em crash-loop às 23:48:45 de 11/09/2026, com `SELECT command denied
to user 'zbxpg'@''`. Investigação confirmou a causa raiz e ela **não é uma
race condition nem um bug novo introduzido nesta sessão** — é um modo de
operação perigoso, pré-existente, que a instalação do WordPress apenas
expôs pela primeira vez.

## Causa raiz

O catálogo de contas do schipmyserver (`mysql/sets/global_priv.auth`) tem
um comportamento de "bootstrap": **enquanto não existir NENHUMA conta
persistida, qualquer usuário/senha é aceito, com privilégio total, em
qualquer banco** (`Myauth_handshake` com `Cache_nrec<=0`; comentário no
código: "catalogo vazio: sem contas, tudo liberado"). Isso existe para que
uma instalação nova não fique trancada antes do primeiro `CREATE USER`.

O catálogo de `root@subspace` estava **vazio há pelo menos 13 dias**
(desde 29/08/2026 — data de `/var/lib/schipmyserver/mysql.bak`, uma cópia
de segurança de um catálogo com 7 contas reais: `root`, `zabbix`, `zbxpg`,
`observium`, `pgmig`, `testuser`). Origem exata de como o catálogo ao vivo
ficou vazio depois disso: **não determinada** — está fora do que esta
sessão alterou (nenhuma mudança de código nesta sessão toca `myauth.c`
antes da correção abaixo, e o binário 0.3.96 que estava rodando às
23:48 já era assim antes de qualquer deploy meu).

Na prática: **Zabbix, Observium (e qualquer outra conta "esquecida")
vinham funcionando SEM conta real nenhuma**, só de carona nesse modo
aberto — o que parecia funcionar perfeitamente (login aceito, qualquer
consulta permitida) escondia que não havia controle de acesso nenhum.

O `CREATE USER 'wordpress'@...` que rodei foi o **primeiro** `CREATE
USER`/`ALTER USER`/`DROP USER` executado contra esse catálogo desde que
ele ficou vazio. Isso disparou `auth_bootstrap()` (`myauth.c`), que:

1. Viu o catálogo vazio (`*n==0`).
2. Criou UMA conta `root@'%'` com a senha de fallback do servidor (a
   `-s`/`SCHIPMY_PASSWORD`, vazia em produção — daí o hash
   `*0000000000000000000000000000000000000000`).
3. A partir desse instante o catálogo deixou de estar vazio (`n==1`) —
   **e o modo "tudo liberado" acabou para todo mundo**, inclusive para
   `zbxpg`, que nunca teve conta formal.

Reproduzido de forma determinística e isolada (fora de produção, subspace
mesmo assim): com catálogo vazio, `zbxpg` sem conta nenhuma consegue
`SELECT`/`CREATE TABLE` livremente; rodando UM `CREATE USER` qualquer
(mesmo para um usuário/banco completamente diferente), a mesma sessão
`zbxpg` passa a receber **exatamente** `SELECT command denied to user
'zbxpg'@''` — a mensagem idêntica, byte a byte, à do incidente real.

Testado e descartado como causa: race entre `CREATE USER` concorrentes
(10 conexões simultâneas, catálogo preservado); `CREATE USER` concorrente
com centenas de conexões PostgreSQL simultâneas (catálogo preservado);
capacidade/realocação do vetor em memória (`Tmemory_reserve`, cresceu de
7 a 17 contas sem perda). Nenhuma dessas reproduz perda de dado — só a
transição vazio→não-vazio reproduz a negação de acesso.

## Por que isso é grave para um servidor com vários aplicativos

O usuário pretende hospedar vários aplicativos no mesmo schipmyserver.
Esse modo de bootstrap significa que **qualquer banco sem conta formal
está, sem aviso, em acesso livre total** — e o instante em que QUALQUER
aplicativo (mesmo um totalmente novo, sem relação nenhuma) cria sua
PRIMEIRA conta, esse acesso livre acaba para TODOS os outros bancos que
vinham de carona nele, na hora, sem log, sem aviso, com um erro genérico
de permissão que não aponta a causa.

## Correção aplicada (0.3.99)

Não dá para "corrigir" o modo de bootstrap sem quebrar instalação nova
(o primeiro `CREATE USER` de qualquer instalação legitimamente precisa
funcionar assim). A correção é dar VISIBILIDADE, para este estado nunca
mais passar 13 dias sem que alguém note:

1. **Aviso no arranque do daemon** (`schipmyserverd.c`): se o catálogo de
   contas estiver vazio, loga um `AVISO` explícito e alto explicando o
   risco. Todo `dpkg -i`/restart reinicia o serviço, então isso aparece a
   cada deploy — bem mais frequente que "nunca".
2. **Aviso no instante exato da transição** (`myauth.c`,
   `auth_bootstrap()`): quando o PRIMEIRO `CREATE`/`ALTER`/`DROP USER`
   fecha um catálogo vazio, loga um `AVISO` citando o usuário que disparou
   e explicando que outros bancos sem conta própria perdem acesso a partir
   dali. Esse é o log que teria apontado a causa exata às 23:48:42, em vez
   de eu precisar reconstruir a cadeia de eventos depois.

Nenhuma mudança de COMPORTAMENTO (bootstrap continua funcionando igual
para instalação nova); só passou a **avisar**. `make authcheck` (243/243)
e `make authbootcheck` sem regressão.

## Restauração (feita nesta sessão, em produção)

Recriadas com `CREATE USER`/`GRANT` (senhas iguais às já configuradas em
cada aplicativo, lidas dos respectivos arquivos de config — não são
adivinhadas):

- `zbxpg`@`127.0.0.1`/`%`, `GRANT ALL ON zabbix_pg.*` (senha de
  `/etc/zabbix/zabbix_server.conf` e `/etc/zabbix/web/zabbix.conf.php`) —
  **crítico**, era o que derrubava o `zabbix-server.service`.
- `zabbix`@`localhost`, `GRANT ALL ON zabbix.*` (senha da memória do
  projeto; banco mantido só como referência histórica MySQL, sem
  consumidor local ativo confirmado).
- `observium`@`127.0.0.1`/`%`, `GRANT ALL ON observium.*` (senha nova;
  não achei config.php local usando essa conta — parece dado de
  referência/teste, não serviço vivo neste host).

Não restauradas (não confirmadas como necessárias para nenhum serviço
vivo): `pgmig`, `testuser`. Se alguém precisar delas, os hashes originais
(mas não as senhas em claro) estão preservados em
`/var/lib/schipmyserver/mysql.bak/sets/` — não removido, mantido como
está.

`root`@`'%'` (criado pelo bootstrap com a senha vazia de fallback) foi
mantido: é como o GLPI já se conecta (`dbuser='root'`, `dbpassword=''`),
então virou a conta real que ele efetivamente usa a partir de agora — sem
mudança de comportamento do lado do GLPI.

## Verificação pós-correção

- `zabbix-server.service`: voltou a `active (running)`, todos os pollers
  subiram, sem mais "cannot use database"/"SELECT command denied".
- Dados conferidos iguais antes/depois: `zabbix.hosts`=412,
  `observium.devices`=37.
- WordPress e GLPI seguem HTTP 200.
- `make sqlcheck` 788/788, `dialetocheck` 502/506 (mesmas divergências
  antigas), `dmlcheck` 99/99, `authcheck` 243/243, `authbootcheck` sem
  falha — nenhuma suíte local regrediu.

## Recomendação para o usuário

Antes de colocar o próximo aplicativo neste servidor, **confira se ele já
tem conta formal** (`SELECT User,Host FROM mysql.user` deve incluir a
conta que ele usa). Depois desta correção, o próprio log do
`schipmyserverd` avisa se o catálogo estiver vazio — mas o ideal é nunca
mais deixar chegar nesse estado: toda instalação nova deveria terminar
com um `CREATE USER`/`GRANT` explícito, do jeito que o GLPI/WordPress já
fazem.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

