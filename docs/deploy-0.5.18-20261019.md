# Implantação 0.5.18 em schip e subspace

Implantação autorizada em 19/10/2026, na ordem schip → subspace. Pacote
`schipmyserver_0.5.18+schip1_amd64.deb`, SHA-256
`a54ce9788ec01142afbe08790bb0c8b9057adeb2e24b3ec2b27a0d1e8e2479b4`.
Binário aceito: `d418dc5d5aeb12bfe741d20e627a9dc39677d7e225dc279b1bf7a3ac46f8c48e`.

As bibliotecas da versão funcional anterior permanecem instaladas. O pacote
do servidor não altera o formato dos dados nem exige atualizar os consumidores C.

## Procedimento

1. Conferir versões, hashes, serviços, consumidores e quórum dos três membros.
2. Preservar binário anterior, configurações, unidades systemd e inventário de
   pacotes. Não incluir credenciais nos relatórios públicos.
3. No schip, parar apenas a réplica 2, copiar sua raiz para o backup e conferir
   conteúdo, modos, proprietários e links. Reiniciá-la e aguardar a aplicação
   dos commits antes de parar a réplica principal.
4. Parar a réplica principal, copiar e verificar sua raiz. Instalar o pacote
   com preservação dos conffiles. Confirmar quórum e aplicação antes de
   reiniciar a réplica 2 com o novo executável.
5. Validar escritas confirmadas e leituras entre os membros antes de avançar
   para o subspace.
6. No subspace, parar o Zabbix e reciclar somente os filhos PHP do pool
   Zabbix. Parar o SQL e seus consumidores vinculados, copiar e verificar a
   raiz; instalar o mesmo pacote e retomar os serviços.
7. Aguardar a reconstrução dos índices de histórico e validar coleta nativa,
   HA, consultas de sessão/histórico/triggers e logs de banco após a instalação.
8. Confirmar o hash do executável em todos os processos das três instâncias,
   Fleet e durabilidade ativos, commit agrupado desligado e ausência das
   variáveis experimentais. Remover a base temporária de verificação e
   confirmar a remoção nas três réplicas.

O sinal Fleet pronto não basta para encerrar a espera: após reiniciar, o agente
pode reconstruir índices grandes antes de aplicar os commits seguintes. Exigir
também evidência de aplicação de uma escrita recente em todas as réplicas.

## Backups

- schip: `/home/schip-release-backups/0.5.18-20261019T170338Z`, no pool ZFS.
  O disco raiz tinha apenas 4,6 GB livres; não comportava as duas cópias.
- subspace: `/var/backups/schip-release/0.5.18-20261019T170527Z`.

Os recibos `deployment.json` registram cada fase e os horários de conferência
dos dados. Os arquivos `*-data-sha256.json` permitem conferir a cópia preservada.
Não restaurar um backup de dados sobre commits posteriores. Em eventual retorno
de versão, preservar primeiro o estado atual e avaliar a compatibilidade do
executável anterior; a cópia histórica não é um atalho para desfazer uma atualização.

## Estado

Implantada nos dois hosts, na ordem autorizada. As três instâncias passaram na
conferência de executável e bibliotecas; Fleet e durabilidade ativos,
`GROUP_COMMIT=off` e nenhuma das 13 variáveis experimentais presente.

Escritas confirmadas originadas nos membros 1, 2 e 0 foram lidas nos três membros.
As linhas desfeitas por rollback ficaram ausentes. A base temporária foi removida
nas três réplicas. A conferência final registrou os três membros no commit aplicado
211628, sem pendências nem divergência; a coleta continuou avançando depois disso.

O Zabbix parou normalmente e retomou após a reconstrução dos índices. Os oito
serviços conferidos estavam ativos, o HA atualizado e as 31 conexões nativas
restritas aos quatro workers PG. Após o aquecimento, as consultas dirigidas de
sessão, histórico, triggers e tarefas responderam em menos de 1 ms. A página
pública retornou HTTP 200 em 0,78 s. O usuário confirmou que abre e navega
normalmente nas telas autenticadas.

Uma amostra real do item 70371, gerada após a retomada, foi conferida nas três
réplicas com o mesmo timestamp. Dos 30 itens amostrados, 24 já tinham valores
dos últimos cinco minutos na última leitura, contra 25 antes da manutenção.
Isso comprova retomada de coleta e replicação dessa amostra; não é contabilidade
integral de todos os valores gerados durante a manutenção.

### Ressalva registrada

O fechamento inicialmente recusou a validação devido a erros no log do Zabbix.
Foram identificadas **1.900 recusas de COMMIT por deadlock**, de 14:37:14 a
14:37:20 (America/Sao_Paulo), coincidentes com a remoção da base temporária. O
DROP terminou às 17:37:20 UTC. Essa coincidência é uma hipótese de relação causal,
não um diagnóstico comprovado. Não se declara esse problema corrigido.

A janela posterior de três minutos passou sem novos erros de banco ou consultas
lentas, com coleta e navegação normais. O fechamento registra a operação funcional
e preserva `error_free_deployment=false`, a contagem original e a causa pendente.
Nenhuma configuração de carga, worker, Fleet ou durabilidade foi reduzida para
obter esse resultado. O recorte privado do log foi preservado no backup do subspace.

Antes de afirmar que manutenção concorrente está resolvida para ambientes com
vários bancos, reproduzir DDL e commits simultâneos em cluster isolado, identificar
a causa e incluir regressão específica. Não reexecutar DDL de diagnóstico em
produção para tentar comprovar a hipótese.

Os recibos e relatórios sanitizados estão em
`build/releases/0.5.18-functional-20261019-r3/deployment-20261019/`.

Investigação posterior, sem alterar estes hosts: o mecanismo de dependência
causal defasada foi reproduzido e corrigido nos fontes, com controles negativos
e regressões multibanco. Ver [resultado isolado](fleet-causal-commit-20261019.md).
Essa correção ainda não faz parte dos binários 0.5.18 implantados acima; os recibos
históricos e a observação original continuam preservados.
