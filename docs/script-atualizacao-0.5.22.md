# Script de atualizacao local para 0.5.22

Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.

Ferramentas: `scripts/schip-upgrade-0522.py` e
`scripts/schip-upgrade-0522-health.py`. Somente Debian 13/trixie amd64,
instalacao existente do schipmyserver, Python 3 e systemd. Precisa de
apt-get, dpkg/dpkg-deb, cp, ldd e acesso HTTPS ao repositorio oficial.
Nao instala nada em outros hosts e nao modifica o cluster remotamente.

A versao e fixa: `0.5.22+schip1.r20261020004901`. Os sete arquivos oficiais
tem SHA256 embutido no script; nenhum rebuild local substitui esses pacotes.
Instala runtimes e atualiza os SDKs que ja estavam instalados, preservando
configuracoes, credenciais, flags SQL e politica de habilitacao dos servicos.
Recusa downgrade e opcoes experimentais ativas. Fleet ativo precisa usar o
modulo v4 ja qualificado; versoes diferentes exigem roteiro de compatibilidade.

## Preparar o servidor e o inventario

Baixe o kit e confira seu checksum antes de extrair. Estes comandos somente
baixam/conferem os arquivos; nao iniciam a atualizacao:

```sh
curl -fSLO https://deb.schip.com.br/schipmyserver/0.5.22/upgrade-tools/schip-upgrade-0.5.22.tar.gz
curl -fSLO https://deb.schip.com.br/schipmyserver/0.5.22/upgrade-tools/schip-upgrade-0.5.22.tar.gz.sha256
sha256sum -c schip-upgrade-0.5.22.tar.gz.sha256
sudo install -d -m 0700 /root/schip-upgrade-tools
sudo tar -xzf schip-upgrade-0.5.22.tar.gz -C /root/schip-upgrade-tools --strip-components=1 --no-same-owner
```

O checksum tambem possui assinatura destacada `.sha256.asc`, feita com a mesma
chave oficial do repositorio APT. A impressao digital e
`E5D6D296F1DC1DC41FC854060BD84F82256E033E`.

Copie o kit para `/root/schip-upgrade-tools`, pertencente ao root e com modo
0700. O diretorio de trabalho/backup tambem precisa ficar em local confiavel,
fora de todas as raizes de banco e com espaco suficiente. Ele contem segredos
copiados das configuracoes; nao o exponha pelo servidor web.

`plan` baixa/conferе pacotes e mostra o inventario; **nao para servicos**.
Descobre instancias ativas, consumidores diretos da libschip, raizes padrao,
raizes registradas e bancos abertos fora da raiz SQL. Acrescente explicitamente
servicos inativos, instancias adicionais, produtores de rede e configuracoes.
O nome da unidade deve terminar em `.service`.

Exemplo para um servidor com Zabbix; omita o produtor se ele nao existir:

```sh
sudo python3 /root/schip-upgrade-tools/schip-upgrade-0522.py plan \
  --work /var/backups/schip-upgrade-0522 \
  --producer-unit zabbix-server.service
```

Opcoes repetiveis adicionais:

- `--root /srv/aplicacao/bancos`: raiz de bancos adicional.
- `--sql-unit schipmyserver-fleet2.service`: instancia SQL adicional.
- `--unit schipay.service`: outro consumidor, inclusive atualmente inativo.
- `--config /etc/aplicacao.conf`: configuracao adicional para backup/conferencia.

Revise o JSON exibido e a janela de manutencao. Pause cron, containers,
supervisores e produtores externos que possam abrir bancos ou retomar processos.
Consumidores fora de systemd bloqueiam o roteiro. SQL com motor/binario privado,
clientes estaticos ativos e bibliotecas privadas usando as mesmas raizes sao
recusados: resolva/relinke esses clientes antes. Programas estaticos ou privados
parados nao podem ser identificados automaticamente; nao os libere sobre mapas
v2 com o motor antigo. Essa revisao e a razao de `--inventory-reviewed`.

Em Fleet, planeje quorum e produtores antes de executar. Duas replicas no mesmo
host podem retirar o quorum de um cluster de tres. Trabalhe um host por vez,
mantendo a fonte autoritativa dos dados. O script nao configura ou desliga Fleet,
nao muda a topologia e nao copia dados de outro membro para cima da base local.

## Atualizar offline

```sh
sudo python3 /root/schip-upgrade-tools/schip-upgrade-0522.py apply \
  --work /var/backups/schip-upgrade-0522 --inventory-reviewed
```

A ordem e: bloquear partidas com drop-ins systemd persistentes; parar produtores,
outros consumidores e SQL; comprovar os bloqueios; copiar e verificar todas as
raizes frias; preservar runtime/configuracoes/inventario; sincronizar as copias;
retirar mapas v1 com a ferramenta oficial; registrar raizes adicionais; instalar
o conjunto coerente e preservar os arquivos originais de configuracao.

Depois confere hashes e links dos arquivos instalados, versoes, dependencias ELF,
pendencias dpkg, configuracao, habilitacao de unidades, ausencia de consumidores,
mapas compativeis e dados inalterados durante a operacao offline. Modos, donos e
atributos estendidos das copias tambem sao comparados. Links externos em raizes
de dados e arquivos especiais inesperados impedem uma copia incompleta.

**Mesmo em sucesso, apply deixa os servicos parados e bloqueados.**
O conteudo anterior esta em `backup/data-N`, com manifestos e recursos adicionais;
`map-backups` preserva cada tentativa de migracao. `state.json` registra as etapas;
`commands.log` contem diagnosticos privados. Tenha tambem os instaladores antigos
para um eventual retorno de versao: o script nao recria pacotes antigos.

Uma conferencia offline adicional pode ser solicitada sem liberar servicos:

```sh
sudo python3 /root/schip-upgrade-tools/schip-upgrade-0522.py verify \
  --work /var/backups/schip-upgrade-0522
```

## Preparar a verificacao SQL/Fleet

A validacao SQL exige que o servidor ja esteja iniciado; ela acontece **antes
das aplicacoes**, apos todas as verificacoes offline. O verificador incluso
faz apenas `SELECT 1` e consulta estado Fleet. Use cliente `mariadb` ou `mysql`
instalado previamente e arquivos de conexao root-only, sem senha na linha de
comando. Crie um arquivo `[client]` por instancia com socket/porta, usuario e
senha locais. Esses arquivos e o JSON abaixo precisam pertencer ao root, modo
0600 ou 0400. Nao use credenciais de exemplo em producao.

Exemplo `/root/schip-upgrade-tools/health.json`, para UMA instancia Fleet:

```json
[{"client_config":"/root/schip-upgrade-tools/sql-client.cnf","fleet":true}]
```

Em standalone, use `false`. Havendo duas instancias locais, inclua as duas
entradas e seus respectivos arquivos de conexao. O verificador exige SQL pronto,
Fleet ativo conforme informado, quorum, ausencia de divergencia e pendencias.

Crie `/root/schip-upgrade-tools/health-check` como root, modo 0700:

```sh
#!/bin/sh
exec python3 /root/schip-upgrade-tools/schip-upgrade-0522-health.py \
  --config /root/schip-upgrade-tools/health.json
```

Tambem pode fornecer outro executavel local root, protegido contra escrita de
grupo/outros, que confira todas as instancias e retorne zero somente se estiverem
saudaveis. Ele tem limite de 120 segundos; o verificador incluso aguarda ate
aproximadamente 75 segundos por prontidao, com timeout por conexao.

## Retomar em duas fases

```sh
sudo python3 /root/schip-upgrade-tools/schip-upgrade-0522.py start \
  --work /var/backups/schip-upgrade-0522 \
  --health-check /root/schip-upgrade-tools/health-check
```

O script refaz a validacao offline, libera somente as instancias SQL anteriormente
ativas e compara suas flags efetivas de Fleet/durabilidade/group commit/workers.
Depois executa o health-check. Somente em sucesso libera as aplicacoes que estavam
ativas; servicos anteriormente inativos continuam inativos. Falha de quorum,
flags, health-check ou partida de aplicacao restabelece bloqueios e para os
servicos iniciados pelo roteiro. Nenhum dado e restaurado automaticamente.

Depois confira replicacao de uma transacao/rollback em base temporaria, coleta,
retencao, logs e navegacao do aplicativo. O health-check incluso e de prontidao;
ele nao certifica integridade de todas as tabelas, toda a carga ou regras do Zabbix.
O ensaio agregado de 24 horas continua sem aprovacao.

## Falhas e retomada

```sh
sudo python3 /root/schip-upgrade-tools/schip-upgrade-0522.py status \
  --work /var/backups/schip-upgrade-0522
```

Preserve o diretorio e os bloqueios. Apos corrigir a causa, `apply` continua
etapas concluidas e `start` pode repetir uma tentativa de retorno recusada.
Copias/snapshots parciais divergentes exigem inspecao: nao sao apagados ou
sobrescritos automaticamente. Configuracoes novas inesperadas tambem impedem
a liberacao ate serem revisadas. Nao altere `state.json` para pular verificacoes.
Os bloqueios permanecem apos reboot; retome usando o mesmo diretorio de trabalho.

Nao coloque motor antigo sobre mapas v2. Qualquer rollback exige nova parada,
pacotes/mapas coerentes e reconciliacao de escritas posteriores ao backup.

## Testes

O teste `test/upgrade_0522_check.py` exercita o fluxo e falhas com systemd/dpkg
simulados, copias reais e migracao real de mapas em diretorios temporarios.
`test/upgrade_0522_artifacts_check.py` repete o fluxo com os sete pacotes oficiais
e confere dependencias ELF verdadeiras, sem instalar pacotes no sistema.
Nenhum outro servidor foi atualizado para preparar este kit.
