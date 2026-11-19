# Schipmyserver 0.5.27+schip1 — atualização com backup frio

Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.

Pacotes oficiais para **Debian 13 (trixie), amd64**. Esta publicação conserva
os sete pacotes qualificados e implantados no schip, subspace e Observium,
sem recompilação. Servidor, libschip e SDK: `0.5.27+schip1`; base:
`0.5.15+schip3`; índices: `1.0.0+schip3`. ABI pública 3 e mapas v2 preservados.
A atualização de cada servidor exige uma janela de manutenção própria.

O pacote executa a parada dos consumidores identificados, backup frio
conferido, migração offline dos mapas v1 quando existentes, preservação da
configuração e verificação de versões, hashes e SQL/Fleet antes da retomada.
Mapas já em v2 são conferidos sem nova conversão. O reinício do SQL é
necessário para testar autenticação, durabilidade e quórum; as aplicações
são liberadas somente após essa verificação. Não há reinício do servidor
SQL antes das validações offline.

## Fechamento do redo Fleet

O estado limpo só é persistido depois do fechamento durável dos bancos da
aplicação. Erros preservam redo; handles nativos ativos conservam a proteção
de presença. Atualize libschip, módulo Fleet, servidor e SDK juntos. Não
remova redo manualmente. A parada da versão anterior ainda pode deixar
recuperação pendente: o backup frio deve preservar todos os arquivos,
inclusive redo, antes de qualquer abertura com o runtime novo. Consulte
[os detalhes do fechamento](fleet-redo-fechamento-20261022.md).

## Reaproveitamento de espaço e compatibilidade

A 0.5.27 mantém a redistribuição de blocos livres `.var` entre workers, preservando as
proteções de rollback, durabilidade e concorrência. Não altera o formato dos
dados nem dos mapas v2, não executa trim automaticamente e não estabelece
uma quota global para o arquivo. Programas C totalmente estáticos devem ser
religados com o novo `libschip.a` para incorporar a correção do alocador.
O runtime compartilhado e os SDKs instalados devem pertencer à mesma coorte.

## Colunas calculadas e compatibilidade

Esta versão inclui colunas VIRTUAL, STORED/PERSISTENT e as correções do
CHECK TABLE após falha durante reconstrução. A ABI pública e os mapas v2
permanecem iguais. Atualize todos os membros Fleet antes de criar tabelas
com colunas calculadas; planeje a janela por host, considerando todas as
réplicas e consumidores que compartilham o mesmo runtime.

Inclua os catálogos `.generated` no backup completo. Não os remova para
abrir esses bancos com versões anteriores. Uma reversão exige consumidores
parados e restauração conjunta dos dados e da coorte anterior.

Para acessar bancos com tabelas calculadas, religue programas C estáticos
com o novo avaliador SQL. Programas sem chamadas SQL diretas precisam
incorporar `libschipsql.a` com `--whole-archive`, conforme a documentação
de [colunas calculadas](colunas-calculadas.md). Binários totalmente estáticos
antigos devem ser religados antes de acessar essas raízes. Com o runtime novo,
consumidores sem o avaliador compatível recusam essas tabelas.

A atualização preserva o schema e as opções de STP existentes no Observium,
incluindo `domain_hash` calculada nativa ou os gatilhos de instalações ainda
não convertidas. A conversão de schema exige manutenção separada. A correção
de `REPLACE INTO` com múltiplas linhas permite gravar os lotes de `stp_ports`.
Programas C estáticos que executam SQL precisam ser religados com o SDK novo
para incorporar essa correção.

## 1. Inventário, antes de instalar

Configure a fonte pelo [guia APT](https://deb.schip.com.br/APT.md).
Os comandos seguintes usam **Bash como root**; o download e o inventário
não param nem reiniciam serviços. São necessários curl, gpg e gpgv para
conferir as instruções e o inventário assinado.

```bash
set -euo pipefail
cat /etc/os-release
dpkg --print-architecture
dpkg --audit
apt-get update
WORK=$(mktemp -d /var/tmp/schip-upgrade-0527.XXXXXX)
chmod 700 "$WORK"
cd "$WORK"
URL=https://deb.schip.com.br/schipmyserver/0.5.27
for file in UPGRADE.md RELEASE-NOTES.md fleet-compactacao-offline.md redo-presenca-criador.md fleet-redo-fechamento-20261022.md colunas-calculadas.md check-table-recuperacao.md inventory.py PACKAGES.json SHA256SUMS SHA256SUMS.asc; do
    curl -fSsLo "$file" "$URL/$file"
done
gpg --batch --dearmor --output "$WORK/keyring.gpg" /etc/apt/keyrings/schip-archive-keyring.asc
gpgv --keyring "$WORK/keyring.gpg" SHA256SUMS.asc SHA256SUMS
sha256sum -c SHA256SUMS
python3 inventory.py > inventory.json
dpkg-query -W -f='${binary:Package}\t${Version}\t${db:Status-Status}\n' > packages-before.tsv
systemctl list-units --all --type=service --no-pager > services-before.txt
```

Revise todas as raízes e consumidores SQL, Fleet e C, incluindo serviços
inativos, cron, timers, containers e supervisores que possam recriar processos.
O inventário mostra bibliotecas mapeadas e unidades; não certifica programas
estáticos ou futuras tarefas agendadas. Aplicações com libschip estática
precisam ser religadas com o novo SDK; bibliotecas privadas também precisam
ser compatíveis antes de acessar a mesma raiz. Processos sem unidade systemd
devem ser encerrados por seu responsável antes da manutenção.

Preserve os instaladores anteriores para recuperação. Confira espaço livre
para os dados, bibliotecas, configurações e executáveis antigos. O backup
padrão fica em `/var/backups/schip-package-upgrades`, em diretório root 0700,
fora das raízes de bancos. Os diretórios ancestrais precisam pertencer ao root
e não permitir escrita por grupo/outros; não altere permissões amplas sem revisar.

Para incluir raízes/consumidores adicionais ou escolher outro volume de backup,
edite `/etc/schip/package-upgrade.json`, root 0600. Preserve os campos existentes;
o exemplo abaixo deve ser adaptado ao inventário, não copiado com esses caminhos:

```json
{
  "backup_parent": "/volume-de-backup/schip-upgrades",
  "roots": ["/srv/aplicacao/bancos"],
  "sql_units": ["schipmyserverd.service"],
  "producer_units": ["zabbix-server.service"],
  "units": ["aplicacao-c.service"]
}
```

Não inclua raízes sobrepostas. O instalador registra as raízes adicionais para
as próximas verificações. Configurações SQL, portas, senhas, Fleet, durabilidade
e estados de habilitação dos serviços são preservados. Mantenha durabilidade
ativa, group commit e as 13 opções experimentais desligados. Em standalone,
mantenha Fleet desligado; a atualização não o habilita.

## 2. Planejar a janela e baixar os pacotes

Em Fleet, planeje quórum e ordem de atualização dos hosts. Parar duas réplicas
de três remove o quórum de escrita: pause antes os produtores dependentes,
inclusive os remotos. Não faça reseed nem escolha outra origem de dados como
parte desta atualização. A publicação não compacta bancos automaticamente.

Na mesma sessão Bash, selecione o conjunto coerente e apenas os SDKs já instalados:

```bash
VERSION=0.5.27+schip1
BASE=0.5.15+schip3
TREE=1.0.0+schip3
PACKAGES=("libschipbase=$BASE" "libschiptree=$TREE" "libschip=$VERSION" "schipmyserver=$VERSION")
for name in libschipbase-dev libschiptree-dev libschip-dev; do
    if test "$(dpkg-query -W -f='${db:Status-Status}' "$name" 2>/dev/null || true)" = installed; then
        case "$name" in
            libschipbase-dev) PACKAGES+=("$name=$BASE");;
            libschiptree-dev) PACKAGES+=("$name=$TREE");;
            libschip-dev) PACKAGES+=("$name=$VERSION");;
        esac
    fi
done
apt-get -s --no-remove install "${PACKAGES[@]}"
apt-get --download-only --no-remove install "${PACKAGES[@]}"
```

Revise a simulação. Esses comandos não instalam nem reiniciam os serviços.
Na janela autorizada, execute:

```bash
apt-get --no-remove -o Dpkg::Options::="--force-confold" install "${PACKAGES[@]}"
```

O APT resolve dependências e valida os downloads pelos índices assinados.
Os pacotes novos também carregam o coordenador no preinst, para proteger
instalações que ainda tenham hooks antigos. Não instale servidor e biblioteca
de versões diferentes. A preservação da configuração não ativa durabilidade
que estivesse desativada: confira os valores no inventário e na configuração.

## 3. Conferência e recuperação

```bash
dpkg --audit
python3 /usr/lib/schip/schip-package-upgrade.py status
systemctl is-active schipmyserverd.service
```

`dpkg --audit` deve estar vazio. Em sucesso não permanece transação ativa em
`/var/lib/schip/package-maintenance/active.json`; nesse caso `status` não imprime
transação. O diretório do backup conserva manifesto, mapas retirados e resultado.
Confira todos os serviços previamente ativos e todos os processos C, não apenas
o servidor principal. Pelo cliente SQL já configurado, confira durabilidade,
as opções experimentais e `SHOW STATUS LIKE 'fleet%'` em cada réplica. Em Fleet,
valide escrita confirmada e leitura nas demais réplicas em banco descartável,
rollback e ausência de divergência. No Zabbix, confira login, painéis, histórico
recente e logs após a retomada. No Observium, aguarde um ciclo normal dos
switches com STP habilitado e confira `stp_bridge`, `stp_instances`,
`stp_ports`, os vínculos com interfaces e a ausência de novos erros SQL.
O módulo só grava dados STP que os equipamentos disponibilizam. Esta
atualização não habilita STP nem altera a configuração dos switches.

Se qualquer validação falhar, os bloqueios e o backup são conservados. Não
apague o marcador, mapas ou drop-ins para forçar a partida. Investigue o erro,
confira o espaço e a configuração, conclua a mesma coorte e só então retome:

```bash
dpkg --configure -a
dpkg --audit
python3 /usr/lib/schip/schip-package-upgrade.py finalize
```

Esses comandos retomam a validação; não ignoram erros. Não restaure somente
parte dos arquivos de banco ou misture bibliotecas antigas com novas. Uma
restauração exige novamente todos os consumidores parados e o backup frio
completo correspondente. A atualização não substitui seus backups regulares.

Leia também as [notas da versão](release-0.5.27.md), o procedimento de
[compactação com Fleet](fleet-compactacao-offline.md) e a correção de
[presença do redo](redo-presenca-criador.md). A validação desta entrega não
representa aprovação do ensaio de carga de 24 horas.
