# Atualizacao 0.5.5 — 21/09/2026

Pacote `schipmyserver_0.5.5_amd64.deb` instalado por dpkg em Observium e
Subspace. Configuracoes preservadas, servicos ativos e bibliotecas do pacote
em `/usr/lib/schipmyserver`. Migracao executada com o servico parado.

O formato de Foreign Keys agora usa no maximo dois arquivos por tabela:
`.fk.s.lkn` e `.fk.m.lkn`, com slots fixos de 16 bytes e
`reclen = 16 * numero_de_relacoes`. O cabecalho guarda as geracoes e a
identidade dos slots; nao ha marcadores `.ready`.

## Resultado da migracao

| Servidor | Banco | FKs ativas | Arquivos agrupados |
| --- | --- | ---: | ---: |
| Observium | observium | 0 | 0 |
| Subspace | cmp_zabbix | 274 | 218 |
| Subspace | redcap | 395 | 279 |
| Subspace | zabbix | 277 | 218 |
| Subspace | zabbix_pg | 277 | 218 |
| **Total** | | **1223** | **933** |

Os outros 25 bancos do Subspace foram abertos e verificados; nao possuem
vinculos a ativar. A auditoria conferiu cabecalhos, reclen, tamanho dos
arquivos e correspondencia de identidade/geracao entre os slots pai e filho.
Nenhum arquivo `fk2` ou marcador `.ready` permaneceu nos bancos migrados.

Em `cmp_zabbix`, foi usada a API de reconstrucao preservando apenas relacoes
ja ativas. As tres FKs `problem.c_problem_1`, `c_problem_2` e `c_problem_3`
continuam no caminho SQL anterior por causa da referencia orfa conhecida.
Nenhum dado foi excluido ou alterado para contornar essa pendencia.

## Verificacao instalada

O dataset gerado por `dbschip-admin -o dataset` também foi compilado e usado
para recriar/reabrir um banco temporário: 24 verificações sem falhas, 10 FKs
ativas, índice único e composto com ordem preservada, JOIN e cascatas.
`s_fkey`/`s_index` descrevem o schema; `Tdb_new()` constrói os slots no destino,
sem transportar caminhos ou posições físicas dos vínculos de origem.

- Observium: 38 dispositivos e 132 tabelas consultados via MySQL.
- Subspace: JOIN items/hosts retornou 18742 linhas em zabbix e 19387 em
  zabbix_pg; Redcap apresentou 265 tabelas.
- PostgreSQL respondeu `SELECT 1` em testpostgresql.
- MSSQL/TDS verificado posteriormente nos dois servidores, usando o binario
  instalado e bancos temporarios: 16 testes do protocolo, 107 do dialeto
  T-SQL e 29 de FKs por servidor, todos sem falhas. O teste de FKs cobre
  JOIN, CASCADE, SET NULL, rollback e alteracao de constraints, e passa a
  integrar `make tdscheck` por `test/tdsfk.c`.
- A porta MSSQL de producao respondeu a consultas de leitura nos dois
  servidores. No Subspace, pymssql/FreeTDS tambem validou JOIN e consulta
  parametrizada. Logs das suites em `/tmp/schip-tds-055/` em cada servidor.
- Servicos ativos, `dpkg --audit` sem pendencias e journal sem erros recentes
  de prioridade err ao finalizar.

## Backups e logs

Copias dos dados, configuracao e pacote anterior 0.5.4:

- Observium: `/var/backups/schipmyserver-0.5.5-20260921-221957`.
- Subspace: `/var/backups/schipmyserver-0.5.5-20260921-222023`.

Os pacotes, scripts e logs ficam em `/root/schipmyserver-0.5.5/` em cada
servidor. No Subspace, `audit-final.log` registra a verificacao do novo formato
e `fk-cmp_zabbix.log` identifica as tres relacoes mantidas em fallback.

## Atualização documental de 2026-09-22

O relatório consolidado passou a ser a fonte única para os três protocolos:
MySQL/MariaDB, PostgreSQL e MSSQL/TDS. Ele inclui a bateria de 100.000
registros, os resultados de autenticação e as referências para os relatórios
detalhados: [`RELATORIO_CONSOLIDADO_2026-09-22.md`](RELATORIO_CONSOLIDADO_2026-09-22.md).
