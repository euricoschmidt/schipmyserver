# Atualização do Observium para 0.5.22

Em 19/10/2026 (horário de Brasília), foi atualizada a instalação de produção
`root@observium`, Debian 13 amd64, sem Fleet. Foi utilizada a versão oficial
`0.5.22+schip1.r20261020004901`, com os quatro pacotes de execução fixados pelo
kit publicado. Não foi instalado o candidato `+schip2` de atualização automática,
que ainda precisa concluir sua qualificação. Não houve compilação do motor nem
alteração de outros servidores nesta implantação.

## Procedimento e preservação

- Origem: servidor/core `0.5.16~fase0.22+schip1`; oito workers.
- Inventário por `/proc`: nove processos do serviço SQL, sem consumidores C
  externos identificados. Fleet e as opções experimentais estavam desligados.
- Produção: `/var/lib/schipmyserver`, bancos `observium` e `mysql`, cerca de
  2,9 GiB alocados. Dois arquivos históricos de banco existentes também foram
  incluídos no backup; não continham mapas de travas a migrar.
- Foram parados cron, PHP-FPM e rsyslog (que executa o receptor PHP do Observium)
  antes do SQL. Bloqueios systemd impediram partidas durante a manutenção.
- Backup frio: `/var/backups/schip-upgrade-observium-0522/backup` no host.
  Conteúdo, permissões, propriedade, links e atributos foram conferidos pelo kit.
  Arquivos antigos dos pacotes e metadados dpkg foram preservados adicionalmente
  em `old-package-files.tar`, no mesmo diretório de trabalho.
- Migração offline dos mapas v1, instalação conjunta do servidor e bibliotecas,
  restauração da configuração original e validação dos hashes dos pacotes, links,
  dependências ELF, estado dpkg e dados antes da partida.
- SQL ficou parado de 23:17:20 a 23:20:24; PHP voltou às 23:20:28. Coletores e site
  foram liberados somente após a verificação SQL e a conexão pela configuração
  de banco do próprio Observium.

## Compatibilidade do verificador

O systemd 257 deste host apresenta `Conditions=[unprintable]`. A primeira
verificação interrompeu a execução antes do backup/instalação. Um adaptador
local lê `ConditionPathExists` por `systemctl cat`, preservando a exigência do
bloqueio. Uma tentativa real de partida confirmou `ConditionResult=no` e serviço
inativo. O adaptador foi preservado junto às evidências.

O carregamento do auxiliar Python também criava um `.pyc` na árvore extraída e
o verificador o confundia com conteúdo do pacote. Foi removido somente esse
cache gerado na extração e desativada a geração de bytecode no adaptador, antes
de repetir a validação. Nenhum arquivo do motor ou dado foi alterado para
contornar as verificações.

As duas correções foram incorporadas ao fonte do kit, com regressões específicas:
18 testes passaram. A verificação adicional com os sete arquivos oficiais e
resolução ELF também passou, em ambiente isolado com dpkg/systemd simulados.
Isso não publica uma nova revisão do kit ou qualifica o candidato automático.

## Resultado e limites

- Servidor SQL, PHP-FPM, cron e rsyslog ativos; sem reinício automático do SQL
  durante a observação inicial. `dpkg --audit` vazio; sem bloqueios ou manutenção
  APT pendente.
- Conexão SQL e acesso usando a configuração PHP do Observium aprovados.
  Preservados 132 nomes de tabelas, 38 dispositivos e 1.988 portas.
- Mapa ativo de `observium` na versão 2. Dados conferidos contra a cópia fria
  antes da partida; isso não equivale a testar todas as consultas da aplicação.
- Página local respondendo HTTP 200; configurações e portas 3316/5416/1416
  preservadas. Não foi realizada navegação com sessão de usuário autenticada.
- Fleet continua desligado; experimentais e group commit não foram habilitados.

Condições anteriores preservadas: `SCHIPMY_SYNC_ON_COMMIT` não estava habilitado
(o padrão standalone é desligado), e o servidor registra ausência de senha
global. Não foram alteradas autenticação ou política de durabilidade nesta
atualização. A execução PHP também emitiu avisos sobre caminhos MIB em
`/opt/observium/mibs`; os arquivos da aplicação não foram modificados pelo kit.

Evidências locais: `build/releases/observium-0.5.22-20261019/`, incluindo resultado,
inventário, logs e adaptador. Backups completos permanecem somente no host.

## Compactação de `devices.device_state.var`

Compactação autorizada e concluída às 23:34 de 19/10, após teste em duas cópias
isoladas. A comparação SQL de todas as colunas de `devices`, ordenadas por
`device_id`, confirmou conteúdo idêntico antes/depois, tanto no teste quanto
na operação real. O exportador `dbschip-admin -o dump` falhou com SIGSEGV somente
na cópia isolada; a validação utilizou o protocolo SQL e o cliente MariaDB.
Esse defeito do exportador permanece pendente e não foi contornado no motor.

Na produção, os produtores foram parados e drenados, o SQL foi parado, os
bloqueios de partida foram comprovados e uma cópia fria completa foi conferida
por hashes antes de executar `dbschip-admin -d observium -t devices -o trim`.
O utilitário executou com UID/GID do proprietário dos dados; proprietário,
permissões e atributos do arquivo foram preservados. O campo caiu de
3.260.335.248 para 622.748 bytes. O hash SQL de todas as colunas dos dispositivos
foi igual antes/depois. Os aplicativos só foram liberados após essa comparação
e a verificação de conexão pela configuração PHP do Observium.

Backup atual da operação no host:
`/var/backups/schip-observium-compact-20261019/data-before`.
Resultados e logs ficam ao lado dele. As duas cópias de teste foram removidas.
Os 38 valores atuais foram desserializados corretamente após a retomada;
serviços ativos, sem reinícios automáticos do SQL ou erros novos no journal.

A causa permanece pendente no motor: a free-list de `Tflat` reaproveita slots
de registros apagados, enquanto `Tvarlen_write` acrescenta os valores externos
alterados ao fim do `.var`. O commit `fdc6435`, de 27/09/2026, retirou a
sobrescrita do bloco externo em transações porque alterava a imagem anterior
usada por índices, gatilhos e comparação de alterações. Não foi implementada
a devolução posterior dos blocos obsoletos a um alocador de espaço livre.
Isso é uma lacuna em relação ao reaproveitamento previsto no projeto.
A compactação recupera o espaço acumulado; as novas coletas já voltaram a
acrescentar blocos, como esperado com a implementação atual. A correção
definitiva deve preservar rollback, referências antigas, concorrência e
recuperação de falhas, sem simplesmente restaurar a sobrescrita insegura.
