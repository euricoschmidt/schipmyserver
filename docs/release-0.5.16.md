> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# SchipMyServer 0.5.16 — versão funcional para implantação

Implantação concluída em 18/10/2026, primeiro no **schip** e depois no
**subspace**, com backup frio verificado antes de cada instalação. A fase
de otimizações está encerrada. Os quatro pacotes de runtime foram instalados
por APT a partir do kit; não houve publicação no repositório APT.

## Entrega

- `schipmyserver` e `libschip`: `0.5.16+schip1`, ABI 3.
- `libschipbase`: `0.5.15+schip1.r20261018000000`, ABI 2.
- `libschiptree`: `1.0.0+schip1.r20261018000000`, ABI 1.
- Quatro pacotes de runtime e três pacotes opcionais do SDK, com hashes.
- Fleet opcional na libschip, hospedeiro nativo `schipfleetd`, transações C
  explícitas, associação automática pelo `Tdb_open` e escrita conjunta C/SQL.

Kit local: `build/releases/0.5.16-functional-20261018/`.
Nos dois hosts: `/opt/schip-release/0.5.16-functional-20261018/`.
`manifest.json` e `SHA256SUMS` identificam os pacotes exatos;
`preflight.json` identifica configuração, consumidores e plano APT do host.
Os pacotes exatos anteriores à implantação estão em `rollback/`, com manifesto
e hashes, prontos para uma eventual reversão de software.

## Perfil funcional

A unit usa `/usr/lib/schip` e aplica `UnsetEnvironment` depois da composição
do ambiente, inclusive sobre valores do `EnvironmentFile`. São removidos
os experimentos `DUR_FUTEX`, `DUR_WRITEBACK`, `SINC_POS_ESCRITA`,
`FLEET_SYNC_TICKET`, `FLEET_SYNC_PROVA`, `SYNC_JUNTA`, a janela de sincronização,
seus perfis/tempos e a injeção/rastro de falhas. Os nomes completos constam
de `manifest.json`. O teste no systemd de cada host confirmou a remoção
das 13 variáveis mesmo quando todas foram fornecidas por arquivo.

Os caminhos funcionais de durabilidade, commit agrupado, concorrência e
replicação permanecem disponíveis. A configuração local de portas, senhas,
raízes e cluster deve ser preservada na atualização.

O inventário também registra `SCHIPMY_SYNC_ON_COMMIT`: atualmente não está
definido nos servidores de produção. Para exigir confirmação durável,
configurar `SCHIPMY_SYNC_ON_COMMIT=1`; essa é uma opção funcional, não um
experimento. Os testes de recuperação deste kit usaram esse modo. A simples
atualização dos pacotes não muda a política de durabilidade já configurada.

**A produção dos dois hosts está atualmente sem `SCHIPMY_FLEET`.** Esta
entrega não ativa replicação dos bancos de produção. Ativar o cluster exige
definir topologia, certificados e semente e conferir as tabelas suportadas:
tabelas sem chave primária/única são recusadas; acessos diretos por
Tflat/mmap não são interceptados; binários estáticos precisam de religação.
Os programas que usam a libschip compartilhada recebem associação automática
quando a raiz já é atendida por um agente Fleet funcional.

## Validação

O empacotamento validou 21 pacotes, fechamento de dependências ELF e um
consumidor externo do SDK. O kit seleciona apenas o servidor e suas
dependências. SQL passou em 851 verificações e transações em 43, sem falhas,
usando o núcleo extraído dos pacotes.

A aceitação passou localmente e nos dois hosts, com o pacote exato:
ordem síncrona/assíncrona, recuperação após queda, controle `REDO=off`
com falha obrigatória, decisão tardia MySQL/PostgreSQL e integração C/SQL
automática em três nós. Nos testes de ordem, contadores são habilitados
somente para as asserções; os atalhos experimentais ficam desligados.
Na execução operacional, a unit remove também esses contadores.

APT foi simulado em cada host: somente os quatro runtimes seriam
atualizados, sem remoções ou atualizações de outros aplicativos. A unit foi
validada com `systemd-analyze verify`. Os serviços atuais, MariaDB e as
instâncias de teste anteriormente paradas conservaram seus estados.

## Janela de implantação

O procedimento abaixo foi executado nos dois hosts. `preflight.json` e
`ready.json` são os retratos da preparação anterior à instalação;
`deployment.json` registra a implantação efetiva em cada host.

Executar primeiro no **schip**, validar, depois no **subspace**. Reexecutar
`python3 preflight.py <host>` a partir do diretório do kit antes da janela;
o inventário deve continuar sem consumidores fora de serviços systemd.
A atualização das bibliotecas afeta todos os consumidores, não só o SQL.
O hook APT é conservador e também coordena consumidores com bibliotecas
privadas. Estas permanecem privadas: `/opt/bc-protege/vendor/lib`,
`/usr/lib/valepix` e `/opt/schip-fleet-test/usr/lib/schip` não são substituídos
pelo kit. Migrá-los para o SDK novo exige validação própria do aplicativo.

No schip, parar e depois retomar:

```text
schip-fleet-test.service
schipmyserverd.service
```

No subspace:

```text
bc-protege.service
jvelha3d.service
schipay.service
schipmyserverd.service
schipsave-web.service
trader-schip.service
vaiterbolo.service
valepix.service
```

1. Conferir `SHA256SUMS`, `preflight.json`, espaço e pacotes de `rollback/`.
   Reservar um diretório de backup acessível só ao root, fora das raízes.
2. Parar graciosamente os serviços inventariados. Conferir que não restaram
   consumidores/writers; não fazer backup frio com aplicações ainda abertas.
3. Fazer e verificar backup frio dos dados e configurações, incluindo
   `/etc/schipmyserverd.conf` e drop-ins. No schip, as raízes informadas são
   `/var/lib/schipmyserver` e `/var/lib/schip-fleet-test`. No subspace há
   `/var/lib/schipmyserver` e consumidores com CWD em `/opt/bc-protege/data`,
   `/var/lib/jvelha`, `/storage/backups/schipsave-admin/admin` e
   `/var/lib/valepix`. Quando `SCHIP_DBROOT` não está informado, confirmar a
   raiz usada pelo aplicativo antes do backup; o CWD é uma indicação,
   não uma garantia de onde todos os arquivos estão.
4. Após o backup, instalar `functional-profile.conf` como
   `/etc/systemd/system/<serviço>.d/90-schip-functional-0516.conf` em cada
   serviço inventariado. O perfil só remove as 13 variáveis, sem mudar
   portas, raízes ou configuração Fleet dos aplicativos. Recarregar o
   systemd antes de instalar os pacotes.
5. Instalar **`debs/<nome>` para cada `install_packages` de `preflight.json`**
   com APT, preservando os conffiles locais (`--force-confold`). Não usar
   `dpkg -i` isolado nem misturar pacotes de rodadas anteriores. Os scripts
   do pacote podem reiniciar o SQL durante a configuração; a janela e o
   backup precisam estar concluídos antes de iniciar APT.
6. Recarregar o systemd e retomar todos os serviços originalmente ativos.
   Conferir versões, bibliotecas carregadas, portas, conexão SQL, tabelas,
   logs e os fluxos dos aplicativos. Conferir em `/proc/<PID>/environ` que
   as variáveis experimentais estão ausentes, sem expor senhas do ambiente.
   Só passar ao outro host depois dessas verificações.

Se a validação falhar, parar novamente todos os consumidores, reinstalar
os pacotes exatos de `rollback/` com APT e `--allow-downgrades`, preservar
os conffiles e restaurar o backup frio conforme necessário. Validar os
dados e retomar os serviços. Os pacotes antigos não substituem o backup
dos dados: escritas após a atualização precisam de tratamento explícito
antes de uma restauração.

## Comprovantes e reprodução

`ready.json`, `manifest.json`, `SHA256SUMS`, `acceptance.json`,
`subspace-{preflight,acceptance,rollback}.json`,
`schip-{preflight,acceptance,rollback}.json`, `logs/sql-trans.log` e os
arquivos `*-logs.tar.gz` ficam no kit local. Os helpers em `scripts/`
`fleet_release_prepare.py`, `fleet_release_preflight.py`,
`fleet_release_check.py`, `fleet_release_stage.py` e
`fleet_release_rollback.py` preparam, inspecionam e testam; não executam a
implantação na produção. A simulação APT é somente leitura; a verificação
do ambiente cria apenas uma unit transitória de teste sem banco.

## Resultado da implantação — 18/10/2026

Ordem executada: schip, validação, subspace. Backups protegidos com modo
0700, incluindo dados, configurações, unidades/drop-ins e os alvos reais
das raízes simbólicas. Conteúdo, proprietários, modos e links foram
comparados antes da instalação; os hashes dos backups foram conferidos
novamente após a implantação.

| Host | Backup frio | Validação |
| --- | --- | --- |
| schip | `/var/backups/schip-release/0.5.16-20261018T194753Z` | 2 serviços, 12 processos, SQL por socket e TCP, instância privada preservada |
| subspace | `/var/backups/schip-release/0.5.16-20261018T194918Z` | 8 serviços, 20 processos, 24 bancos e 1.529 tabelas com `CHECK TABLE` aprovado |

Nos dois hosts passaram escrita SQL, busca por índice, commit e rollback
em banco temporário removido ao final. Catálogos e portas foram preservados.
As respostas HTTP dos aplicativos do subspace permaneceram iguais às
anteriores; o health do valepix respondeu 200. As bibliotecas privadas
mantiveram os mesmos hashes. As 13 variáveis experimentais estão ausentes
nos processos consumidores. MariaDB permaneceu ativo e as antigas unidades
Fleet/benchmark permaneceram desligadas. A configuração de Fleet e a
política de durabilidade dos bancos de produção não foram alteradas.

O hook APT tinha registros antigos de retomada de `fleet-c` no schip e
`fleet-a`/`fleet-b` no subspace. No schip, os pacotes ficaram configurados,
mas o post-hook falhou ao tentar retomar a unidade removida. O estado antigo
foi arquivado no backup, essas entradas obsoletas foram retiradas e o
post-hook foi concluído. No subspace, a mesma reconciliação ocorreu antes
da instalação. APT e dpkg terminaram sem pendências nos dois hosts.

Na parada anterior à atualização, a versão privada do valepix não respondeu
ao SIGTERM e foi encerrada pelo systemd após 90 segundos. A ausência de
consumidores foi confirmada antes do backup frio. Sua biblioteca privada
não contém o núcleo Tdb e não foi atualizada; o aplicativo voltou ativo,
com HTTP e `/v1/health` aprovados. O tratamento de encerramento desse
aplicativo continua sendo uma ocorrência independente desta release.

Comprovantes novos: `schip-deployment.json`, `subspace-deployment.json`,
logs de implantação e `deployment-summary.json` no kit local. No kit de
cada host, `deployment.json` contém versões instaladas, backup, resultados
SQL/HTTP, bibliotecas carregadas e auditoria final. `scripts/`
`fleet_release_deploy.py` e `fleet_release_inventory.py` executam essas
etapas; são específicos deste kit e recusam iniciar uma segunda implantação
sobre um comprovante existente.
