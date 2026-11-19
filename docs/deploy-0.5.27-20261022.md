# Implantação da 0.5.27+schip1 — 22/10/2026

Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.

Coorte qualificada e instalada, na ordem schip, subspace e Observium.
Servidor e libschip conferidos em 0.5.27+schip1 nos três hosts. Dados e
configuração preservados, com backups frios conferidos antes da instalação.
Os horários dos nomes de backup abaixo são UTC; a manutenção ocorreu em
22/10 no horário de São Paulo.

| Host | Backup frio |
|---|---|
| schip | `/home/schip-release-backups/0.5.27-20261023T000005.886206Z/backup` |
| subspace | `/var/backups/schip-release/0.5.27-20261023T000209.580025Z/backup` |
| Observium | `/var/backups/schip-package-upgrades/20261023T000645.126978Z/backup` |

## Validação

As 54 etapas obrigatórias passaram, além de 851 verificações SQL, 339
PostgreSQL (uma divergência previamente declarada), AddressSanitizer,
13 testes do atualizador e instalação real de pacotes em namespaces
isolados. Foram validados bloqueio, backup frio, mapas v1/v2, configuração,
recusa de retomada por falha de saúde e retomada após correção.

Três reinícios sob carga preservaram as 56.635 operações confirmadas pela
carga: as três réplicas terminaram com 56.638 notas, incluindo três iniciais,
e saldo total de 100.000. A queda do líder e o retorno por cópia passaram.
Conflitos e desconexões esperados durante esses testes estão nos logs.

Os controles de parada limpa, handles nativos abertos, falhas de I/O em
dados e índices, checkpoint em andamento, concorrência, rollback e
recuperação passaram. As falhas iniciais de qualificação foram preservadas
em `validation/qualification-history.json`; nenhuma foi aceita como aprovação.
Uma falha de inserção concorrente e uma saída durante reinício ASAN não
tiveram causa inicial confirmada. O mesmo runtime passou nas repetições;
a inserção passou também em três rodadas adicionais com os mesmos limites.
A colisão da sondagem de portas foi corrigida somente no teste.

Em produção, Fleet e durabilidade permanecem ativos no schip e subspace,
sem divergência ou pendências nas três réplicas verificadas. Passaram commits,
rollbacks, campos externos, REPLACE com múltiplas linhas e comparação de uma
amostra recente do histórico do Zabbix. O banco descartável foi removido.
As consultas de retenção conferiram os mesmos grupos e hashes nas três
réplicas; o maior tempo observado foi 0,923234 s. Essa medição não estabelece
um limite para toda carga futura.

Zabbix retomado e observado por pelo menos 180 segundos, sem erros de banco
na janela estável validada. Login, dashboard, dados recentes, incidentes e
hosts foram testados. O widget de CPU carregou, sem Page not found. Permanecem
dois avisos preexistentes de objeto ausente/permissão nos widgets Zabbix
server e Server performance. A sessão de validação foi encerrada.

No Observium, Fleet permanece OFF, com durabilidade ativa. Foram preservados
38 dispositivos e 1.989 interfaces. O ciclo natural coletou os 29 dispositivos
alcançáveis; oito indisponíveis já estavam nessa condição. Conferidas 236
portas STP, hashes calculados e vínculos, sem novos erros SQL no ciclo
observado. Nenhum poller extra foi iniciado e os switches não foram alterados.
Group commit e as 13 opções experimentais permanecem OFF nos três hosts.

## Observação do arquivo .var

Sem trim. A janela original continua de 22/10 às 19:37:35 até depois de
23/10 às 19:37:35 em São Paulo. O reinício autorizado abriu um segmento
da 0.5.27; as amostras anteriores da 0.5.26 foram preservadas. A janela é
multiversão e contém lacunas, não uma observação contínua de uma só versão.

Após o ciclo validado, o arquivo tinha 40.838.900 bytes, no mesmo inode
6029503: crescimento de 65.552 bytes desde o início da janela, dos quais
49.164 após a amostra anterior à manutenção. Seis eventos de reescrita em
blocos existentes foram observados no segmento da 0.5.27. Isso comprova reuso
nessas amostras, sem certificar 24 horas, toda a integridade ou durabilidade.

## Evidências e distribuição

`build/releases/0.5.27-functional-20261022/manifest.json` contém a qualificação
dos sete pacotes. `deployment-summary.json` e `deployment-evidence/` registram
a implantação e as verificações. A observação continua em
`build/releases/observium-var-monitor-0526-20261022/` com o prazo original.

Os pacotes foram transferidos por SSH e conferidos contra o manifesto local.
O repositório público não foi atualizado nesta manutenção. A publicação APT
anterior continua em 0.5.26. Não misture o runtime, módulo Fleet e SDK de
coortes diferentes. Consulte [o procedimento de atualização](atualizacao-0.5.27.md)
e [a correção do fechamento](fleet-redo-fechamento-20261022.md).

Após a manutenção, a publicação autorizada da 0.5.27+schip1 foi concluída no
repositório oficial. Os mesmos sete pacotes qualificados foram verificados por
HTTPS, assinatura e simulação APT isolada, sem nova instalação nos servidores.
O recibo está em `build/releases/0.5.27-functional-20261022/publication.json`.
