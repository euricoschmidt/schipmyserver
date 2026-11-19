# Fechamento do redo na parada do agente Fleet

Correção integrada à 0.5.27+schip1 e implantada no schip, subspace e Observium.
Para atualizar outros servidores, siga o [procedimento com backup frio](atualizacao-0.5.27.md).
Esta nota preserva abaixo o diagnóstico e os ensaios iniciais do candidato
privado sobre a coorte 0.5.26+schip1, realizados antes da implantação.
O diagnóstico original está em `retencao-pico-20261022.md`.

## Comportamento corrigido

O agente encerrava com `_exit()` depois de sincronizar a aplicação e gravar o
estado Fleet, sem fechar os handles de banco que pertencem à thread de aplicação.
Os workers SQL já tinham fechado seus handles, mas o agente ainda conservava a
presença do redo. Ninguém executava o checkpoint do último usuário. A primeira
consulta depois do reinício reaplicava o redo e reconstruía índices de milhões
de registros, pagando o custo de recuperação no tempo da consulta.

A thread de aplicação agora pode ser encerrada e aguardada com `pthread_join`.
O agente primeiro colhe toda a aplicação certificada. Sem entregar novos jobs,
solicita a parada dessa thread, que espera a fila de sincronização esvaziar e
fecha seus próprios bancos. O estado Fleet só é gravado depois de a thread
retornar sem erro. Não há cancelamento de thread durante transação ou flush.

O fechamento verificado do redo (`Trd_close_checked`, interface privada) espera
um checkpoint de fundo que ainda possua seu mapa próprio e reporta falhas ao
agente. O `Trd_close` anterior continua disponível como wrapper, sem mudança na
API pública, nos layouts de estruturas ou no formato persistente.

O checkpoint passou a incluir os índices com nomes atuais
`@<tamanho>_<tabela>.*`, além dos dados, conteúdos externos e ligações. O prefixo
inclui o tamanho do nome e seu separador, sem confundir tabelas de prefixos
parecidos. Falhas de abertura/sincronização impedem o descarte do segmento
correspondente. O fechamento verifica também a remoção dos segmentos e a
sincronização do diretório antes de declarar sucesso.

## Concorrência e falhas

Se outro usuário mantém o banco aberto, a trava OFD impede o fechamento de
remover seu redo. O último usuário vivo continua responsável pelo checkpoint
final. O agente não espera transações desse outro processo nem apaga seu log.
O teste nativo de lease exercita essa cerca diretamente; a suíte do SDK C
também exercita consumidores reais pelo módulo automático Fleet.

Falha na fila de sincronização ou no fechamento durável impede a gravação de
novo estado de parada limpa. Não se ignora redo, não se desabilita durabilidade
e não se apagam logs manualmente para tornar o teste rápido. O limite de parada
do supervisor continua existindo: uma queda, erro de armazenamento ou término
forçado pode legitimamente exigir recuperação na próxima abertura.

Isso corrige a omissão do fechamento na parada normal; não promete ausência de
recuperação após uma queda nem tempo máximo de resposta sob qualquer condição
do disco. O caso de 13,274 segundos de 21/10 continua sem confirmação individual
equivalente aos registros contemporâneos dos dois episódios de 22/10.

## Regressões

Os testes novos fazem apenas operações locais em dados sintéticos:

- Três réplicas, dois bancos, escritas em cada origem, COMMIT e ROLLBACK,
  valores exatos, agregação, índice secundário e convergência antes e depois
  de reiniciar. A parada normal não deixa segmentos nem substitui índices.
- Handles nativos mantidos abertos durante a parada: redo fica retido e só
  desaparece depois do fechamento do último handle.
- Transações SQL abertas na parada: a drenagem fecha as conexões e desfaz as
  alterações não confirmadas; os valores originais permanecem nas réplicas.
- Falhas de `fdatasync` injetadas separadamente nos dados e nos índices:
  redo necessário é preservado, não há novo estado limpo e a recuperação
  conserva os valores confirmados.
- Checkpoint retido: o agente continua vivo e não grava estado até o flush
  ser liberado. Um teste C adicional retém o checkpoint de fundo por 350 ms
  e confirma que o último fechamento espera e termina sem segmentos.
- Controle negativo com a 0.5.26 publicada: reproduz a sobra de redo e a
  reconstrução. `--expect-defect` é diagnóstico, nunca aprovação de release.

Também são repetidos os testes existentes de fila de sincronização, rollback
durável após falha injetada, parada limpa sem Fleet, retenção concorrente
MySQL/PostgreSQL, SDK C automático, três reinícios totais sob carga e queda do
líder com recuperação por cópia. O AddressSanitizer cobre os dois objetos
alterados (`dbredo.o` e `fleet.o`) nos cenários de parada/reinício e rollback
durante a parada; isso não equivale a instrumentar todas as bibliotecas antigas.

Os cenários centrais foram incluídos em `scripts/release_regressions.py` para
os próximos pacotes. Os alvos `fleetretencaoparadacheck` e
`redoclosecheckpointcheck` permitem execução específica com o SDK atualizado.
Os recibos congelados da 0.5.26 publicada não foram reescritos.

## Reprodução do candidato privado

No ambiente de desenvolvimento que contém a coorte 0.5.26 preservada:

```sh
python3 scripts/fleet_redo_close_build.py --output build/fleet-redo-close-local
python3 scripts/fleet_redo_close_validate.py build/fleet-redo-close-local --scratch "$HOME/.schip-fleet-redo-tests"
python3 scripts/fleet_redo_close_asan.py --candidate build/fleet-redo-close-local
```

O build recusa sobrepor seu SDK, recompila apenas os objetos de redo/Fleet sobre
as bibliotecas congeladas e monta um servidor privado. Não executa instalação,
SSH ou publicação. Servidor, núcleo e módulo Fleet novos precisam permanecer
juntos; não usar o módulo novo com o núcleo antigo.

Uma rodada de estresse local esgotou `/var/tmp` e registrou erros de conteúdo
externo. Ela foi interrompida, preservada como falha e não integra a aprovação.
As cargas pesadas foram repetidas em `/home`, com espaço disponível. O runner
agora exige scratch explícito e verifica pelo menos 8 GiB livres antes de rodar.
Fixtures próprias inativas foram preservadas em outro volume; não houve limpeza
de arquivos de terceiros nem alterações em servidores de produção.

Evidências finais: `build/fleet-redo-close-20261022/summary.json`.
O candidato final está em `attempt2/`; os testes finais estão em
`attempt2/validation-home/` e `attempt2/asan/`. Tentativas anteriores e a falha
de ambiente continuam separadas, inclusive `attempt2/environment-interruption.json`.
