# Atualizacao 0.5.4 — 21/09/2026

Registro histórico do formato v2. A versão instalada atual é a 0.5.5, com
slots fixos e arquivos agrupados, sem `.ready`; veja
[atualizacao-0.5.5.md](atualizacao-0.5.5.md).

Pacote `schipmyserver_0.5.4_amd64.deb`, com a libschip e o dbschip-admin
atualizados para listas de Foreign Keys `.lkn` v2. Inclui manutencao dos
vinculos, JOIN, acoes referenciais, rollback e `fk-build`.

Instalado por dpkg em `root@observium` e `root@subspace`, preservando a
configuracao. Servicos ativos apos a manutencao. As bibliotecas carregadas
pelo servico ficam em `/usr/lib/schipmyserver`.

## Bancos

| Servidor | Banco | FKs com vinculos ativos |
| --- | --- | ---: |
| observium | observium | 0 (sem FKs declaradas) |
| subspace | redcap | 395 |
| subspace | zabbix | 277 |
| subspace | zabbix_pg | 277 |
| subspace | cmp_zabbix | 274 |

Os outros 25 bancos do Subspace foram verificados e nao produziram vinculos.
Em `cmp_zabbix`, `problem.c_problem_1` possui um registro sem pai em `events`
(confirmado por LEFT JOIN). A reconstrucao dessa tabela foi interrompida;
`c_problem_1`, `c_problem_2` e `c_problem_3` permanecem no caminho SQL anterior.
Nenhum registro foi removido ou alterado para contornar a inconsistencia.

Nos bancos maiores, a manutencao exige mais que os 1024 descritores da sessao
administrativa. Foi executada com `runuser -u schipmyserver -- prlimit
--nofile=65536:65536 -- ...`, igual ao limite do servico.

## Verificacao

- Observium: consulta MySQL confirmou 132 tabelas e 38 dispositivos.
- Subspace: JOIN items/hosts retornou 18742 linhas em zabbix e 19387 em zabbix_pg;
  Redcap abriu com 265 tabelas; PostgreSQL respondeu SELECT 1 em testpostgresql.
- Sem pendencias em `dpkg --audit` e sem erros recentes de prioridade err no
  journal do servico ao finalizar.
- Antes do pacote: 988 verificacoes de FKs, teste com um milhao de registros,
  Valgrind e regressoes SQL/transacoes/backup aprovados.

## Copias anteriores e logs

Dados, configuracao e pacote 0.5.3 preservados com o servico parado:

- Observium: `/var/backups/schipmyserver-0.5.4-20260921-214047`.
- Subspace: `/var/backups/schipmyserver-0.5.4-20260921-214114`.

Em cada servidor, `/root/schipmyserver-0.5.4/` contem o pacote, scripts e logs
da instalacao e das verificacoes. No Subspace, `cmp-zabbix-finish.log` registra
os 274 vinculos ativos e as tres FKs que continuam no caminho anterior.
