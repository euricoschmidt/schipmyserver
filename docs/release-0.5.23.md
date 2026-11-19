> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Schipmyserver 0.5.23

Versao qualificada e implantada no schip e no subspace; pacotes oficiais
acompanhados do [guia de atualizacao com backup frio](atualizacao-0.5.23.md).
Servidor, libschip e SDK: `0.5.23+schip2`, ABI publica 3 e mapas de travas v2.
As dependencias base/tree e o importador permanecem os oficiais anteriores.
As alteracoes de importacao em lote e de sincronizacao adiada de sequencias
presentes na arvore de desenvolvimento nao fazem parte desta entrega.

A revisao `+schip2` conserva todos os binarios e bibliotecas qualificados
da `+schip1`. Corrige apenas o empacotamento/manutencao: ignora templates
systemd sem instancia, consulta o arquivo efetivo quando Conditions e
exibido como `[unprintable]`, e preserva FIFOs e sockets no backup por seus
metadados, sem abrir IPCs nem tentar ler seu conteudo. Base/tree recebem
revisao `+schip3` para incorporar o mesmo coordenador em todos os pacotes.

## Correcoes

Blocos externos `.var` liberados por UPDATE, DELETE ou rollback podem voltar
a ser usados. Antes disso, a biblioteca espera uma janela sem outras
transacoes, verifica referencias vivas, preserva os buffers e desfazeres,
sincroniza os dados e elimina imagens antigas do redo de forma duravel.
Uma trava por intervalo arbitra a posse entre processos. Falhas nessa
certificacao mantem a escrita por acrescimo, sem reutilizar blocos inseguros.
O arquivo auxiliar `.var.free` e apenas uma dica: identidade, integridade e
referencias sao verificadas novamente; ausencia ou corrupcao nao perde dados.
Nao ha mudanca de formato dos registros ou das estruturas publicas.

O criador de um banco passa a conservar a mesma trava de presenca do redo
que um processo que abre um banco existente. Isso impede outro processo de
reaplicar imagens confirmadas sobre uma alteracao ainda nao confirmada.
Falhas de obtencao dessa trava agora recusam a abertura/criacao.
Tambem foi corrigida uma leitura alem do registro na codificacao de chave
unica com um campo de texto externo, detectada pelo AddressSanitizer.

Falhas de escrita de texto externo, incluindo falta de espaco, passam a
retornar erro no SQL em vez de sucesso sem aplicar a alteracao. A regressao
injeta ENOSPC em UPDATE e INSERT, nos modos estrito e permissivo, e verifica
rollback, preservacao dos dados/indice e retomada das escritas.

A compactacao offline preserva valores e indices, sem disparar UPDATEs ou
gatilhos. Com Fleet, use `dbschip-admin --offline -o trim` somente na raiz
da replica completamente parada, uma replica por vez, mantendo o quorum.
O comando recusa consumidores ativos e retorna erro quando a compactacao
falha. Imagens replicadas atualizam o contador local AUTO_INCREMENT sem
gerar outro identificador, inclusive depois de recuperacao por copia.

## Atualizacao e operacao

Inventarie todas as raizes e consumidores C/SQL. Preserve backup frio e os
pacotes anteriores antes da atualizacao. O coordenador APT/dpkg conserva o
fluxo de parada, backup frio verificado, migracao offline dos mapas antigos,
preservacao da configuracao e validacao antes de liberar os servicos.
Mapas v2 existentes nao precisam ser convertidos novamente. Consumidores
estaticos precisam ser religados com o SDK novo para receber as correcoes.
Instale servidor e libschip da mesma versao; nao misture a coorte.

Durabilidade deve permanecer ativa. Group commit e as 13 opcoes
experimentais permanecem desligados na configuracao distribuida. A
atualizacao preserva a configuracao do administrador; nao habilita Fleet
automaticamente nem troca portas, senhas ou raizes.

Consulte [o procedimento de compactacao](fleet-compactacao-offline.md) e
[a correcao de presenca do redo](redo-presenca-criador.md). Compactar nao e
uma transacao atomica entre os arquivos de registros e `.var`: se houver
interrupcao ou erro durante a movimentacao, mantenha a replica parada e
restaure o backup frio completo antes de reabrir. A compactacao e local;
Fleet replica os valores logicos, sem exigir offsets fisicos iguais.

## Qualificacao e limites

Os gates da entrega verificam isolamento entre bancos, protocolos SQL,
chaves compostas, insercoes concorrentes, mapas, SDK C e replicacao Fleet.
Incluem reaproveitamento com rollback/savepoints, gatilhos, indices,
concorrencia, reinicio, dicas invalidas e recuperacao apos queda, alem de
compactacao de cada replica, falha injetada, restauracao e recuperacao por
copia. Os resultados e hashes efetivos ficam no manifesto da entrega;
esta descricao nao substitui um resultado de aceitacao aprovado.

A reciclagem pode ser adiada quando nao existe janela sem transacoes
concorrentes. Ela nao elimina todo o lixo historico: para isso permanece
a compactacao offline. O ensaio de 24 horas continua sem aprovacao;
esta versao nao certifica toda a carga, conexoes e regras das empresas.
