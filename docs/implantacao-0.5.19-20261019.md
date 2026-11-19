# Implantação 0.5.19 — 19/10/2026

Implantação autorizada em ordem: duas instâncias do schip, depois subspace.
Servidor e pacote libschip foram atualizados juntos para `0.5.19+schip1`.
O SDK foi entregue no kit, sem instalação desnecessária nos servidores.

Backups frios, com conteúdo SHA-256, permissões, proprietários e links conferidos:

| Host | Diretório |
| --- | --- |
| schip | `/home/schip-release-backups/0.5.19-20261019T181235Z` |
| subspace | `/var/backups/schip-release/0.5.19-20261019T181236Z` |

Foram preservados binários, bibliotecas, configurações, unidades e inventário dos
pacotes anteriores. Uma réplica por vez foi reiniciada, mantendo quórum. No schip,
a recuperação de índices de histórico levou aproximadamente 10min30s por réplica.
Não se confundiu disponibilidade do agente com recuperação completa dos dados.

Antes da troca no subspace, a 0.5.18 já apresentava esperas de 100–150s e erros
de escrita, além das recusas de COMMIT que motivaram esta versão. A parada do
Zabbix demorou cerca de sete minutos. Foram canceladas, com `KILL QUERY`, somente
duas leituras de retenção identificadas: `min(clock)` agrupado por item em
`history` e `history_uint`. Depois disso, o Zabbix drenou histórico e trends a
100% e encerrou normalmente; o SQL registrou parada limpa. Nenhum sincronizador
foi morto, nenhum dado foi restaurado e não se reduziram workers ou durabilidade.
A origem dessa lentidão de retenção anterior à troca permanece sem diagnóstico
definitivo; a observação curta após a implantação não comprova sua eliminação.

No subspace a retomada foi rápida, sem reconstrução dos grandes índices.
A auditoria confirmou os 24 processos SQL/agente dos três membros e os sete
arquivos de bibliotecas por host. Os consumidores C do subspace foram reiniciados
com o SQL e carregaram o módulo correspondente. Fleet e durabilidade ficaram
ativos, group commit desligado e as variáveis experimentais ausentes.

As três réplicas aceitaram COMMIT e rollback de teste em banco descartável;
as leituras confirmaram as mesmas três linhas e ausência das linhas revertidas.
A exclusão do banco foi confirmada nos três membros. Histórico real recente do
Zabbix também foi conferido nas três réplicas. As 31 conexões nativas do Zabbix
ficaram distribuídas pelos quatro workers PostgreSQL reservados.

A primeira amostra após religar o coletor mediu leituras de sessão, histórico e
triggers entre 0,1 e 2,5ms; a página pública respondeu HTTP 200 em 0,715s.
O usuário confirmou que abre e navega normalmente após login. Na coleta de
encerramento, 200 segundos após religar o Zabbix, os oito serviços estavam ativos,
o HA tinha heartbeat recente e não havia erros de banco nem consultas lentas
desde a instalação. Dos 30 itens amostrados, 26 tinham valores com menos de
cinco minutos; 25 tinham menos de um minuto.

Os recibos finais, a janela efetiva de observação e o estado dos serviços ficam
em `build/releases/0.5.19-functional-20261019/deployment-20261019/`.
As 14 regressões do pacote e o teste do hospedeiro Fleet estão no manifesto.
Os testes não constituem certificação geral de outros ambientes ou cargas.
