# Implantacao 0.5.22 — schip e subspace

Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.

Implantacao autorizada em 19/10/2026, executada primeiro no schip e depois
no subspace. Servidor e runtime libschip atualizados juntos para
`0.5.22+schip1`. O pacote offline original e seus manifestos permanecem
inalterados. Nenhuma publicacao APT ou alteracao no laboratorio 10.100.2.14.

## Backup frio e migracao

- schip: `/home/schip-release-backups/0.5.22-20261020T003027Z`
- subspace: `/var/backups/schip-release/0.5.22-20261020T003041Z`

Os horarios dos nomes sao UTC. O backup preserva configuracoes, unidades,
bibliotecas, servidor e inventario de pacotes. As raizes foram copiadas
com todos os consumidores locais parados, comparando SHA256, proprietarios,
modos e links antes/depois da copia. Sincronizacao dos backups concluida
antes da migracao. Os mapas originais tambem possuem copia e manifesto
proprios em `lock-maps-v1`.

Raizes: `/var/lib/schipmyserver` nos dois hosts,
`/var/lib/schipmyserver-fleet2` no schip e
`/storage/backups/schipsave-admin/admin` no subspace. Esta ultima foi
registrada em `/etc/schip/lock-map-roots` para futuras atualizacoes.
Retirados 26 mapas v1 no schip e 14 no subspace, incluindo o mapa do banco
temporario de verificacao criado entre as etapas. Nenhum formato de dados
de tabelas/indices foi convertido. Os mapas recriados foram conferidos v2.

O Zabbix foi parado antes da perda temporaria de quorum ao retirar as duas
replicas do schip. Drop-ins temporarios com `ConditionPathExists` impediram
reinicios automaticos; uma tentativa de partida confirmou o bloqueio antes
da instalacao. Os bloqueios foram retirados ao liberar cada host.

Os consumidores C dinamicos do subspace foram parados e reiniciados com a
nova biblioteca: schipay, trader-schip, vaiterbolo, jvelha3d e schipsave-web.
O bc-protege foi pausado para a verificacao global do instalador e retomado
com sua biblioteca privada e sua raiz independente inalteradas.

A primeira chamada dpkg no schip recusou a atualizacao do runtime por
`Breaks` com o servidor antigo e deixou o servidor novo desconfigurado.
Nenhum servico foi liberado nesse estado. O comando foi corrigido com
`--auto-deconfigure`, completando o conjunto coerente; log da tentativa
preservado no backup. `dpkg --audit` terminou sem pendencias nos dois hosts.

## Validacao

Auditoria dos processos conferiu hashes do servidor, sete bibliotecas,
inodes das bibliotecas mapeadas, Fleet ativo, durabilidade ativa,
group commit desligado e ausencia das 13 variaveis experimentais.
A reserva existente de quatro workers PostgreSQL do subspace foi preservada.

Uma transacao confirmada no schip foi lida nas tres replicas antes da
atualizacao do subspace. Depois, escritas confirmadas nos tres membros e
rollbacks foram comparados em todas as replicas. A leitura PostgreSQL que
espera uma escrita concorrente passou com transacao explicita. O banco
`release_verify_0522_20261019` foi removido e sua ausencia conferida nos
tres membros.

Consultas de retencao em history/history_uint: 0,33–0,54 segundo, com os
mesmos grupos/hashes nas tres replicas. Um ciclo normal do housekeeper,
sem mudar regras, removeu 10.327 registros hist/trends em 6,894 segundos.
Leitura de 100 itens numericos habilitados encontrou 69 amostras recentes;
uma amostra foi conferida com o mesmo clock nas tres replicas.

HTTPS respondeu 200; o usuario confirmou que as telas autenticadas
funcionam. A observacao de 185 segundos apos a partida incluiu uma janela
estavel de 180 segundos, com zero erros de banco no log do Zabbix e zero
erros de banco do frontend desde a instalacao. O registro final da janela de observacao, estado Fleet e
validacoes fica em
`build/releases/0.5.22-functional-20261019/deployment/summary.json`,
com evidencias por host no mesmo diretorio e copias dos resultados nos
kits remotos `/opt/schip-release/0.5.22-functional-20261019`.

O ensaio de 24 horas continua sem aprovacao; esta manutencao nao certifica
a carga agregada das empresas nem altera essa limitacao. Qualquer rollback
exige nova parada coordenada de todos os consumidores e um conjunto coerente
de motor/mapas; nao reutilizar biblioteca antiga sobre mapas v2 nem restaurar
backup de dados sobre escritas posteriores sem reconciliacao do cluster.
