> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# GLPI: rankings lentos e colisão de arquivos de índices

No `vsp-glpi-lab`, os rankings reproduzidos passaram de aproximadamente
16 segundos para 57–59 ms. Foram corrigidos dois problemas distintos:
escolha da ordem de um JOIN e compartilhamento indevido de arquivos por
índices de tabelas diferentes. Pacote instalado: **0.5.10-1~dashboard2**.

## Medição no laboratório

SQL derivado de `Glpi/Dashboard/Provider.php::nbTicketsActor`, para os cartões
de solicitantes e técnicos presentes nos últimos acessos ao dashboard
`central`. A reprodução não inclui restrições de entidade/perfil da sessão.
As duas bases locais têm 9.269 tickets, 23.669 vínculos e 349 usuários.

| Ranking | Schip 0.5.10, antes | Schip corrigido | MariaDB local | CPU Schip antes → depois |
|---|---:|---:|---:|---:|
| Solicitantes | 16.112 ms | **58,8 ms** | 114,2 ms | 15.870 → 60 ms |
| Técnicos | 15.860 ms | **57,0 ms** | 85,4 ms | 15.630 → 60 ms |

Antes: uma amostra instrumentada, além da reprodução inicial de 15,7/16,6 s.
Depois: mediana de sete execuções de cada SQL por banco, após reiniciar o
serviço e conferir as tabelas. CPU por `/proc/PID/stat`, somando os processos
do respectivo servidor; resolução de 10 ms, sem outros acessos observados.
Tempos de resposta via PDO/TCP, no mesmo host. Não são tempos do navegador.

Ganho de aproximadamente **274–278× sobre o Schip anterior**. Frente ao
MariaDB, os tempos ficaram 1,94× e 1,50× melhores; a meta de 2× em todos os
casos continua não atingida. Os hashes brutos dos resultados Schip são iguais
antes/depois. Contagens/IDs e hashes normalizados do conteúdo conferem com
MariaDB; há diferenças anteriores de preenchimento final nas strings.

**Limite da verificação:** não houve novo F5 durante a captura solicitada.
O gargalo SQL foi reproduzido e corrigido, mas o tempo integral da página,
com sessão, filtros, cache, PHP e demais cartões, ainda precisa ser confirmado.

## Causa: UNIQUE com coluna anulável ficava fora do plano

O único índice que começa em `tickets_id` é
`UNIQUE(tickets_id,type,users_id,alternative_email)`, e `alternative_email`
é anulável. A engine deixava fora da árvore toda linha cuja chave UNIQUE
tinha NULL, para permitir vários NULLs. Com isso o índice ficava incompleto,
e `sql_key_indexa_tudo` o descartava. **55 dos 161 UNIQUE do GLPI (34%)**
estavam nessa situação: todos invisíveis ao planejador.

A primeira correção (dashboard2) inverteu a ordem do JOIN só para este
formato de consulta. Ela foi **substituída pela correção na raiz**
(`0.5.10-1~uniquenull1`):

- UNIQUE com coluna anulável abre como árvore com duplicata (`Tkey.unico`,
  `Tkey_unique_nulls`). A linha com NULL entra na árvore, e os leitores
  tratam o índice como não único: iteram e reconferem.
- A unicidade dos valores sem NULL é conferida em `Tkey_put`, sob a trava
  da tabela. `Tkey_same` cobre NULL→valor, que tem os mesmos bytes do zero.
- `.idx` gravado no formato antigo é detectado pelo flag de duplicata do
  cabeçalho e reconstruído na abertura, pelo caminho já existente.
- Removidos `sql_key_indexa_tudo`, o `nonnull_probe` de `sql_find_key` e a
  extensão INNER de `sql_join_promove_cauda` (voltou ao estado commitado).
- `SHOW INDEX`, `pg_indexes` e TDS continuam mostrando UNIQUE (`Tkey_unique`).

Mesma cópia fria (backup `180354`, 0.5.10), na mesma máquina local,
com o CPU do servidor medido em `/proc/PID/stat`:

| Ranking | 0.5.10 | dashboard2 | uniquenull1 |
|---|---:|---:|---:|
| Solicitantes | 264.314 ms | 138 ms | 140 ms |
| Técnicos | 265.403 ms | 133 ms | 124 ms |

Hashes de (contagem, id) são iguais nas três versões. Subspace, servidor
isolado com o `.deb` contra o MariaDB real: planreview 8/0, indexboundary
146/0, explainrows 28/0, jointopn 45/0, textprefix 12/0, textboundary 996/0,
betweenchoice 224/0, redundantbounds 632/0, join_chain_reverse 18/0 e
index_filename_collision 21/0. Localmente: `test/unique_nulo_check.sh` 21/21,
fkeycheck 1196/0, fkeystress, sqlcheck, rebuildcheck, dadocheck,
dialetocheck, transcheck, dumpcheck, backupcheck, pgcheck, pgdumpcheck e
pgdialetocheck. observiumquerycheck mantém as 2 falhas antigas.

**Downgrade:** um binário anterior abre a árvore nova sem conferir a
unicidade. Reverter exige snapshot de dados junto com o pacote, não só o .deb.

## Colisão física de índices

`CHECK TABLE` encontrou seis falhas, reproduzidas na cópia fria anterior à
instalação. Reindexar quatro tabelas funcionou; nas outras duas, reconstruir
um índice podia invalidar o índice de uma tabela irmã. O teste após reinício
impediu que a manutenção fosse considerada concluída prematuramente.

Exemplo real: `glpi_savedsearches` + `users_id` e
`glpi_savedsearches_users` + `id` usavam **o mesmo `.idx`**. O mesmo problema
ocorria com `glpi_knowbaseitems` / `glpi_knowbaseitems_users`. `SHOW INDEX`
mostrava a definição lógica correta, mas as árvores físicas se sobrepunham.
O teste isolado reproduziu duas falhas antes da correção e zero depois.

`dbschip_index_path` agora codifica os comprimentos dos componentes e
distingue índices nomeados de grupos de campos. A função é compartilhada
entre abertura, CREATE/DROP INDEX, migração de schema e recuperação. A
montagem repetida no caminho de recuperação foi retirada. O custo é de
abertura/DDL, não por linha processada. Não mudou a ABI pública nem o layout
dos registros de dados.

**Mudança de nomes persistentes:** na primeira abertura, os índices novos
ausentes são reconstruídos pelo mecanismo existente a partir dos registros.
Os arquivos antigos não são importados, pois podem pertencer a outra tabela,
e foram preservados para investigação. Na cópia fria, as 597 tabelas passaram
sem REPAIR manual, inclusive depois de fechar/reabrir o servidor. No lab,
597/597 passaram também antes e depois do último reinício.

Essa mudança exige versões coerentes dos consumidores da mesma base,
incluindo executáveis que incorporam `libschipsql.a`. Servidor e
`dbschip-admin` foram recompilados no pacote. Não fazer downgrade apenas do
binário: os índices antigos podem estar desatualizados após novas escritas;
uma reversão deve usar o snapshot de dados e o pacote correspondentes.

## Validação e implantação

- Subspace, `.deb` instalado em contêiner isolado: colisão de nomes 21/0,
  cadeia de JOIN 18/0, aliases 195/0, planos/metadados 167/0 e ciclo de vida
  de cursores 20/0: **421 verificações sem falhas** no pacote final.
- Cópia fria do GLPI no subspace: 597/597 tabelas, duas consultas com contagens
  iguais ao MariaDB, repetido após encerrar/reabrir o processo.
- Laboratório: 597/597 tabelas após instalação e após reinício; consulta
  original medida novamente, sem reescrever o JOIN.
- Compilação local. Nenhum fonte das engines foi enviado aos hosts.
- Serviço final ativo, NRestarts=0; configuração preservada. Registro lento
  temporário removido. Contêiner e cópias temporárias de diagnóstico removidos;
  backups frios preservados. Produção do subspace permaneceu na 0.5.10.

Backups no laboratório: `/var/backups/schipmyserver/dashboard-20260927-180354`
(dados e pacote 0.5.10 anteriores à investigação) e
`/var/backups/schipmyserver/dashboard-20260927-181737` (antes de dashboard2).
Ambas as cópias frias foram comparadas com a origem antes de instalar.

Pacote `build/schipmyserver_0.5.10-1~dashboard2_amd64.deb`, SHA-256:
`b0009de17e19023205a10ddaebc82c26515a392dbc2106013daf620139a20dfb`.

Evidências e scripts (referência interna). Os arquivos sem
`dashboard2` incluem etapas intermediárias; os resultados finais são
`dashboard2-health-reopen.json`, `dashboard2-cold-reopen.json` e
`glpi-dashboard2-final.json`. Nenhum commit/push foi feito nesta tarefa.
