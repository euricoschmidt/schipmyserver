# Schipmyserver 0.5.22 — atualizacao com backup frio e migracao offline

Para executar este procedimento com etapas automatizadas, use o
[kit de atualizacao e suas instrucoes](https://deb.schip.com.br/schipmyserver/0.5.22/upgrade-tools/README.md).
Ele prepara o inventario, faz a atualizacao offline e exige uma verificacao
SQL/Fleet antes de liberar as aplicacoes. Nao executa a atualizacao ao ser baixado.

Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.

Pacotes oficiais para Debian 13 (trixie), amd64. A versao APT desta entrega e
`0.5.22+schip1.r20261020004901`. Atualize servidor, runtime libschip e SDK instalado como um
conjunto. Fleet e durabilidade existentes devem ser preservados; mantenha
group commit desligado e as opcoes experimentais desligadas.

**Nao execute uma atualizacao direta com os bancos em uso.** O formato interno
de `sets/table.locks` mudou de 1 para 2. Os dados de tabelas/indices nao mudam,
mas todos os consumidores da mesma raiz precisam usar o motor novo. O novo
instalador recusa consumidores ativos e mapas antigos; os hooks do APT nao
substituem o backup frio, a migracao nem o bloqueio de partidas descritos aqui.

## 1. Inventario e janela de manutencao

Identifique todas as instancias SQL, agentes Fleet, programas C, tarefas
agendadas, timers, containers e supervisores que abrem bancos locais. Inclua
raizes fora de `/var/lib/schipmyserver`, verificando configuracoes, arquivos
abertos e bibliotecas mapeadas em `/proc`. Anote quais servicos estao ativos.
Um programa parado com libschip antiga embutida estaticamente nao e detectado
pelo instalador: relinke-o com o SDK novo antes de liberar seu acesso.
Bibliotecas privadas de aplicativos tambem precisam ser verificadas antes de
acessarem as mesmas raizes. Nao misture motores antigos e novos na mesma raiz.

Planeje quorum e ordem de retorno do Fleet. Atualize um host por vez quando
a topologia permitir; parar duas replicas de um cluster de tres remove o
quorum de escrita. Pare antes os produtores, como o Zabbix, nessa situacao.
Preserve a origem autoritativa dos dados; este procedimento nao faz reseed.
Em standalone, nao habilite Fleet apenas para fazer a atualizacao.

## 2. Baixar e conferir os pacotes antes da parada

Configure o repositorio conforme [o guia APT](https://deb.schip.com.br/APT.md).
Os comandos abaixo usam **Bash como root**. Revise os exemplos e complete
as listas de unidades e raizes com o inventario real antes de continuar.

```bash
set -euo pipefail
apt-get update
VERSION='0.5.22+schip1.r20261020004901'
WORK=$(mktemp -d /var/tmp/schip-upgrade-0522.XXXXXX)
chmod 700 "$WORK"
cd "$WORK"
apt-get download "libschip=$VERSION" "schipmyserver=$VERSION"
dpkg-deb -x "libschip_${VERSION}_amd64.deb" "$WORK/runtime"
HELPER="$WORK/runtime/usr/lib/schip/lock-map-upgrade.py"
python3 "$HELPER" --help

# Exemplos minimos: acrescente TODAS as unidades/raizes reais.
UNITS=(schipmyserverd.service)
ROOTS=(/var/lib/schipmyserver)
# Ex.: UNITS+=(schipmyserver-fleet2.service schipay.service trader-schip.service)
# Ex.: ROOTS+=(/var/lib/schipmyserver-fleet2 /srv/aplicacao/bancos)
printf '%s\n' "${UNITS[@]}" > "$WORK/units.txt"
printf '%s\n' "${ROOTS[@]}" > "$WORK/roots.txt"
systemctl show "${UNITS[@]}" -p Id -p ActiveState -p FragmentPath -p DropInPaths > "$WORK/services-before.txt"
```

O APT verifica os downloads contra os indices assinados do repositorio.
Baixe tambem os pacotes antigos necessarios para recuperacao antes de parar
os servicos. Preserve configuracoes, unidades systemd, bibliotecas, executaveis
e inventario de versoes, alem do backup de dados descrito abaixo.

## 3. Impedir partidas e parar todos os consumidores

Pare produtores externos antes do banco quando necessario. Pause cron/timers,
containers e supervisores capazes de recriar consumidores. Para as unidades
systemd inventariadas, use um bloqueio temporario de condicao; ele funciona
tambem para unidades customizadas em `/etc/systemd/system`. `policy-rc.d`
sozinho nao basta: o postinst do servidor chama systemctl diretamente.

```bash
ALLOW=/run/schip-upgrade-0522-allow-start
test ! -e "$ALLOW"
for unit in "${UNITS[@]}"; do
    folder="/etc/systemd/system/$unit.d"
    install -d "$folder"
    test ! -e "$folder/zz-upgrade-0522.conf"
    printf '[Unit]\nConditionPathExists=%s\n' "$ALLOW" > "$folder/zz-upgrade-0522.conf"
done
systemctl daemon-reload
systemctl stop "${UNITS[@]}"
for unit in "${UNITS[@]}"; do
    test "$(systemctl show "$unit" -p ActiveState --value)" = inactive
    systemctl start "$unit"
    test "$(systemctl show "$unit" -p ActiveState --value)" = inactive
done
ARGS=()
for root in "${ROOTS[@]}"; do ARGS+=(--root "$root"); done
python3 "$HELPER" "${ARGS[@]}" > "$WORK/migration-plan.json"
```

Se houver PID ativo, mapa desconhecido ou raiz inesperada, pare e investigue.
Nao use opcoes de force nem remova arquivos manualmente para contornar a recusa.
Mantenha os bloqueios durante o backup, a migracao e a instalacao.

## 4. Backup frio verificado

Escolha destino fora de **todas** as raizes, com espaco suficiente, idealmente
em armazenamento independente. O exemplo usa `/var/backups`; ajuste ao host.
Instale rsync antes da manutencao se ainda nao estiver disponivel.

```bash
BACKUP="/var/backups/schip-0522-$(date -u +%Y%m%dT%H%M%SZ)"
install -d -m 700 "$BACKUP"
cp -a "$WORK/units.txt" "$WORK/roots.txt" "$WORK/services-before.txt" "$BACKUP/"
dpkg-query -W > "$BACKUP/packages.txt"
tar -cpf "$BACKUP/system.tar" /etc/systemd/system /etc/schipmyserver*.conf /usr/lib/schip /usr/sbin/schipmyserverd
i=0
for root in "${ROOTS[@]}"; do
    python3 "$HELPER" "${ARGS[@]}" > "$WORK/still-offline.json"
    cp -a --reflink=auto "$root" "$BACKUP/data-$i"
    rsync -aHAXnc --delete --itemize-changes "$root/" "$BACKUP/data-$i/" > "$BACKUP/verify-$i.txt"
    test ! -s "$BACKUP/verify-$i.txt"
    i=$((i+1))
done
sync
```

Conserve tambem configuracoes e binarios de consumidores fora desses caminhos.
Nao prossiga se a copia falhar, faltar espaco ou a comparacao mostrar diferencas.

## 5. Retirar somente os mapas v1, ainda offline

```bash
python3 "$HELPER" "${ARGS[@]}" --backup "$BACKUP/lock-maps-v1" --apply > "$BACKUP/migration.json"
install -d /etc/schip
touch /etc/schip/lock-map-roots
for root in "${ROOTS[@]}"; do
    grep -Fxq -- "$root" /etc/schip/lock-map-roots || printf '%s\n' "$root" >> /etc/schip/lock-map-roots
done
python3 "$HELPER" --check-ready
```

A ferramenta sincroniza e confere SHA256 das copias antes de retirar mapas v1.
Mapas v2 sao preservados. Ela nao altera tabelas/indices, nao para servicos e
nao impede sozinha que processos voltem a abrir bancos. As raizes registradas
serao conferidas pelo instalador nas proximas atualizacoes. Preserve o manifesto
e as copias de mapas junto ao backup frio.

## 6. Instalar o conjunto coerente e conferir antes de liberar

```bash
INSTALL=("libschip=$VERSION" "schipmyserver=$VERSION")
if test "$(dpkg-query -W -f='${db:Status-Status}' libschip-dev 2>/dev/null || true)" = installed; then
    INSTALL+=("libschip-dev=$VERSION")
fi
# Se precisar relinkar programas C e ainda nao tiver SDK, acrescente:
# INSTALL+=("libschip-dev=$VERSION")
apt-get -s install "${INSTALL[@]}"
apt-get install "${INSTALL[@]}"
test -z "$(dpkg --audit)"
dpkg-query -W libschip schipmyserver
```

Confirme ambos na versao exata indicada no inicio. Se houver SDK instalado,
confirme tambem sua versao e dependencias. Recompile/relinke consumidores
estaticos com o SDK novo antes de retoma-los; reinicie consumidores dinamicos.
Nao libere servicos se houver pacotes pendentes, bibliotecas antigas mapeadas
ou configuracoes incoerentes. Preserve os valores existentes de Fleet,
`SCHIPMY_SYNC_ON_COMMIT=1` quando a durabilidade e requerida e
`SCHIPMY_GROUP_COMMIT=off`. Confirme ausencia de overrides experimentais.
Nao restaure configuracoes de exemplo sobre credenciais e parametros locais.

## 7. Retorno coordenado e validacao

Remova apenas os drop-ins temporarios criados acima e recarregue o systemd.
Inicie primeiro as instancias SQL/agentes necessarios ao quorum e confira
`SHOW STATUS LIKE 'fleet%'`: pronto ON, quorum sim, divergente 0 e sem pendencias
persistentes. Em standalone, Fleet permanece desligado. Depois retome somente
as aplicacoes que estavam ativas no inventario, incluindo produtores externos.

```bash
for unit in "${UNITS[@]}"; do
    rm -- "/etc/systemd/system/$unit.d/zz-upgrade-0522.conf"
done
systemctl daemon-reload
# Inicie as instancias SQL inventariadas; aguarde seu estado pronto/quorum.
systemctl start schipmyserverd.service
# Depois inicie, explicitamente, as demais unidades anteriormente ativas.
```

Valide escrita confirmada e rollback em uma base temporaria, replicacao de suas
linhas entre todos os membros e remocao da base temporaria. Confira versoes e
inodes das bibliotecas carregadas pelos programas C, dados recentes do Zabbix,
retencao, logs sem erros de banco e navegacao autenticada. Preserve as evidencias.
O tamanho do mapa passa de aproximadamente 1 MiB para 16 MiB por banco aberto
em cada instancia, compartilhado entre seus processos; planeje memoria/espaco.

## Falha ou retorno a versao anterior

Mantenha os consumidores parados e os bloqueios enquanto investiga. Nao
reintroduza um motor antigo sobre mapas v2, nem misture bibliotecas por arquivo.
Rollback exige parada coordenada e restauracao de um conjunto coerente de
pacotes/mapas/configuracao. Se houve novas escritas depois do backup, planeje
a reconciliacao dos dados/replicas antes de restaurar: restaurar o backup
isoladamente descartaria essas escritas. Nao use a migracao como reparo de dados.

## Qualificacao desta versao

19 verificacoes de regressao passaram, incluindo quatro transacoes independentes
com 90.000 insercoes duraveis, provas de chave composta, recusas nao destrutivas
de mapas incompatíveis, migracao offline e escrita C/SQL via Fleet. Suites:
851 verificacoes SQL sem falhas e 339 PostgreSQL sem falhas, com uma divergencia
DDL declarada. A versao foi implantada em cluster de tres replicas com Zabbix,
validando replicacao, rollback, coleta, retencao e navegacao autenticada.
O ensaio agregado de 24 horas continua sem aprovacao; esta entrega nao certifica
capacidade para todas as cargas, regras e topologias.
