# Encerramento dos laboratórios e bancos de teste — 19/10/2026

Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.

Limpeza autorizada no schip, subspace e, por confirmação expressa do usuário,
no ambiente isolado do 10.100.2.14. Produção permanece com schipmyserver
0.5.21, libschip 0.5.20 e três membros Fleet em dois hosts, durabilidade ativa
e experimentais desligados. Nenhum serviço de produção foi reiniciado.

Foram removidos por `DROP DATABASE` no subspace, com propagação Fleet:
`bench_cmp`, `bench_mssql_audit`, `scratchtest`, `bench`, `benchnat`, `tx`,
`bench_audit_100k`, `testpostgresql`, `testmysql` e `bench_mssql`.
A cópia anterior foi comparada com os arquivos de origem e recebeu SHA-256.
Os mesmos 15 bancos de aplicação/sistema permanecem nos três membros:
drupal, drupal_pg, gitea, glpi, jvelha3d, mysql, observium, phplist, redcap,
schipay, trader, vaiterbolo, wordpress, zabbix e zabbix_pg.

Instâncias isoladas retiradas: `schip-fleet-test` no schip e
`schipmyserver-eval`/`schip-scr-test` no 10.100.2.14. Serviços desativados,
unidades/configurações e diretórios movidos para backups privados. Os antigos
laboratórios Fleet, benchmarks e corpus temporários também foram arquivados.
Verificou-se ausência de processos usando os diretórios antes de arquivá-los.

No subspace, o HAProxy tinha apenas o frontend `fleet-development` na porta
3310, apontando para `schip-test`. Foi desativado e teve a configuração
arquivada. Não havia frontend de produção nessa instância do HAProxy.

No 10.100.2.14, os 15 datasets de avaliação foram desmontados e renomeados
para `tank/schip-test-backup-20261019`, com `canmount=off`, `mountpoint=none`
e `readonly=on`. Os snapshots e relações de clones foram preservados,
incluindo o caso de deadlock com quatro sincronizadores. São backups frios;
os dados não foram destruídos fisicamente. O caminho ativo de avaliação foi
removido após ficar vazio.

Backups no schip: `/home/schip-release-backups/test-cleanup-20261019`.
Nos outros dois hosts: `/var/backups/schip-release/test-cleanup-20261019`.
Os backups das implantações anteriores e os relatórios foram preservados.

Verificação final: dez bancos ausentes nos três membros, mesmos 15 bancos
preservados, quorum ativo, mesma posição Fleet e nenhuma divergência.
Auditorias dos 24 processos SQL/agente e bibliotecas passaram. Nenhum
servidor SQL isolado ou listener de desenvolvimento na porta 3310 permanece
nos três hosts. Zabbix e aplicações continuam ativos; logs sem novos erros de
banco e entrada HTTP 200 em 0,68 s. No 10.100.2.14, MariaDB/Galera permanece
`Primary`, `Synced`, `wsrep_ready=ON` e cinco membros.

Recibos: `build/releases/production-test-cleanup-20261019/summary.json` e
arquivos de inventário, arquivamento, remoção e validação no mesmo diretório.
Procedimentos usados: `scripts/cleanup_test_databases_20261019.py` e
`scripts/retire_test_instances_20261019.py`; escopos fixos para esta limpeza.

## Remoção posterior do banco antigo Zabbix

Após confirmação expressa para remover somente `zabbix`, foi verificado que
o servidor Zabbix e o frontend usam `zabbix_pg`, sem conexões ao banco antigo
nos três membros. Uma cópia de `zabbix` foi arquivada e comparada com a origem
antes do `DROP DATABASE`, propagado pelo Fleet. Os demais 14 bancos foram
preservados. Backup: `/var/backups/schip-release/old-zabbix-cleanup-20261019/old-zabbix.tar.gz`.

Verificações posteriores: ausência de `zabbix` nos três membros, presença de
`zabbix_pg`, quorum ativo, sem divergência, serviços de produção ativos, sem
novos erros de banco nos logs, histórico recente replicado igualmente e
frontend HTTP 200 em 0,70 s. Recibos e procedimento em
`build/releases/production-test-cleanup-20261019/old-zabbix-removal/`.
