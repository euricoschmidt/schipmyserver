# Retenção do histórico: lacunas e lista de livres — 19/10/2026

Correção nos fontes da libschip, validada em ambiente local isolado. Produção
continua na 0.5.19. Nenhum pacote, serviço, configuração ou dado em uso foi
alterado nesta investigação. A única leitura remota foi do backup frio já
existente do subspace, copiado para um diretório local privado.

## Causa reproduzida

`Tkey_nextrec()` verificava se um slot cujo primeiro recid era zero pertencia
à lista de livres, percorrendo essa lista inteira. Só depois verificava o
recid embutido e descartava o slot sem linha. Em tabelas Flat/Indexed, um recid
menor que um já prova que não há linha válida. Uma lacuna zerada fora da lista
pagava sua travessia completa inutilmente. O custo era O(slots zerados × livres),
além da leitura dos registros vivos. Isso também afetava `COUNT(*)`.

Na cópia fria, uma leitura independente dos arquivos identificou:

| Tabela | Slots | Recids zero | Entradas na lista de livres | Registros vivos |
| --- | ---: | ---: | ---: | ---: |
| history | 7.936.227 | 395.778 | 195.982 | 7.344.340 |
| history_uint | 5.718.717 | 289.463 | 108.920 | 5.320.334 |

Todas as entradas percorridas nas duas listas usavam o marcador compacto
negativo. Portanto, os slots zero encontrados estavam fora dessas listas.
O primeiro caso pode exigir aproximadamente 77,6 bilhões de passos na lista.
A origem individual dessas lacunas no histórico de produção não foi
reconstituída. Alocação esparsa e rollback são representados na massa sintética;
a correção não depende de atribuir cada lacuna a uma dessas operações.

## Correção

A leitura descarta imediatamente recid zero/negativo em tabelas com recid
embutido, antes de consultar a lista. Binary, Blob e Raw conservam o caminho
anterior, pois seus dados e cabeçalhos têm outra semântica. Não há mudança de
ABI, formato persistido, durabilidade ou protocolo Fleet. Não se compactam dados
nem se reescrevem lacunas para obter o ganho.

## Medições na cópia real

Mesmo binário SQL oficial 0.5.19, selecionando bibliotecas privadas pelo
`LD_LIBRARY_PATH`. O binário e os arquivos da produção não foram substituídos.
Também foi compilada uma biblioteca de controle da mesma árvore local,
imediatamente antes da guarda nova; ela reproduziu o timeout. Outras alterações
preexistentes da árvore ficaram constantes entre controle e biblioteca corrigida.
Essas compilações são artefatos de investigação, sem publicação de pacote.

| Consulta | Biblioteca oficial/controle | Biblioteca corrigida |
| --- | --- | ---: |
| COUNT(*) de history | timeout a 20s | 0,396s |
| itemid,min(clock) de history | timeout a 20s | 0,721s |
| itemid,min(clock) de history_uint | não cronometrada até o fim no controle | 0,576s |

O timeout é um limite inferior, não a duração total antiga. Os 176 grupos de
history e os 212 de history_uint coincidiram, por SHA-256, com mínimos calculados
em Python diretamente sobre os registros vivos dos arquivos. COUNT(*) também
coincidiu com a contagem independente. ORDER BY e MIN(clock+0) produziram os
mesmos mínimos no caso history.

## Regressões

- `make flatlacunascheck` na libschip: 600 mil slots com lacunas e listas
  compacta/legada, ida/volta, tabela vazia e Binary com dado zero válido.
  Controle sem a guarda excede o alarme de cinco segundos; corrigido passa.
- `make retencaocheck` no servidor: massa com 80 mil linhas vivas, 20 mil
  apagadas e 200 mil lacunas; três membros Fleet, durabilidade ativa, group commit
  desligado. Inclui MySQL e PostgreSQL lendo retenção, escritor no mesmo banco,
  escritor em outro banco, COMMIT, rollback e conferência final nas três réplicas.
  São 80 consultas, 80 commits e 40 rollbacks. O recibo registra as latências
  máximas separadamente para MySQL, PostgreSQL e os dois escritores.
- O teste Fleet de retenção passou a integrar `scripts/release_regressions.py`.
- A suíte SQL existente passou com 851 verificações e zero falhas.
- O gate completo passou nas 15 verificações, incluindo isolamento multibanco,
  timeout de leitura, reserva de workers PostgreSQL, três dialetos Fleet,
  DDL multibanco concorrente e clientes C nativos/automáticos do SDK.

Resultados e recibo completo da execução ficam em
`build/retention-investigation-20261019/` e
`build/retention-releasecheck-20261019/`. Os dados reais permanecem fora do
repositório em diretório privado local; os resultados não expõem valores coletados.

Uma nova versão precisará reconstruir o núcleo libschip e passar novamente pelo
gate com seus próprios pacotes. A receita anterior de atualização apenas do
Fleet não incorpora esta correção no motor.
