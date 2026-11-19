# Picos de retenção após parada do Fleet — 22/10/2026

## Resultado

A causa dos dois picos de 14,082 e 12,623 segundos observados na implantação
da 0.5.26 foi identificada: recuperação de redo SQL remanescente da parada do
agente Fleet, seguida de reconstrução dos índices na abertura do banco. Esse
trabalho foi cobrado da primeira consulta `SELECT itemid,min(clock) FROM history
GROUP BY itemid`. Não foi uma espera de rede nem evidência de custo recorrente
da agregação já aberta.

Esta entrega é de diagnóstico e regressão. **O motor não foi corrigido, não há
novo pacote e a produção não foi alterada.** A regressão nova falha na versão
publicada, como deve ocorrer enquanto a causa não for corrigida. Não é correto
declarar o defeito resolvido ou aceitar o controle negativo como gate aprovado.

## Evidência contemporânea

O journal preexistente do schip foi consultado somente em leitura, no intervalo
22:50–23:02 UTC. Às 22:57:17 UTC, o worker 226159 registra 2.095 imagens
reaplicadas em dez tabelas, sem imagens ignoradas. Em seguida reconstrói os
índices de history (10.209.237 slots), history_uint (7.397.007 slots),
history_text, trends e outras tabelas. O conjunto termina às 22:57:29 UTC,
dentro do primeiro teste que excedeu dez segundos.

Às 22:59:59 UTC, o worker 226153 da outra réplica registra as mesmas 2.095
imagens, seguidas das mesmas reconstruções até 23:00:10 UTC. Essa é a medição
de 12,623 segundos com 12,069 segundos de CPU e 340.205.568 bytes de escrita
contabilizados no serviço. Esses contadores incluem toda a atividade do serviço;
o journal é a evidência que identifica o trabalho coincidente.

As falhas originais e os recibos da implantação continuam preservados. Esta
conclusão não fecha automaticamente o episódio de 13,274 segundos de 21/10,
para o qual não existiam registros contemporâneos equivalentes.

## Caminho de código

Em `libschip/fleet/fleet.c`, o caminho de parada do `Fleet_agente` espera a
aplicação drenar, espera sua sincronização, grava `fleet.estado`, anuncia parada
limpa e chama `_exit(0)`. Os handles de aplicação guardados em `A.bd` não passam
pelo fechamento nessa saída. `_exit` também não executa os handlers de `atexit`.

Os workers SQL fecham seus handles, mas o agente ainda conserva a trava de vida
do redo. Por isso o fechamento deles não é o último usuário e não pode concluir
o checkpoint final. Quando o agente sai, o kernel libera os descritores, mas
não executa `Trd_close`. Sobram segmentos `redo.<n>`.

Na abertura seguinte, `Trd_live_abre` consegue a trava exclusiva e interpreta
esses segmentos como recuperação. `Trd_reaplica` restaura imagens, refaz listas
livres e cria marcas `.reidx`; `Tdb_openfile` reconstrói os índices marcados.
Abertura do banco inclui outras tabelas além da que aparece na consulta.

## Reprodução isolada

Foi copiado somente o backup frio já existente do schip, com prioridade baixa
de CPU/I/O na transferência:
`/home/schip-release-backups/0.5.26-20261022T225030.737480Z/backup/data-0/zabbix_pg`.
O original local fica separado das cópias de trabalho. Não foram executadas
consultas de carga, instalação, reinício ou alterações na produção.

Copiar um backup muda os inodes. O redo valida o inode de cada arquivo antes de
reaplicar e, corretamente, ignora imagens com identidade diferente. Isso explica
por que a cópia sem adaptação não reproduzia a recuperação, mesmo contendo redo.
Essa limitação também afeta a interpretação do diagnóstico anterior.

`scripts/retention_relocate_redo_fixture.py` remapeia somente essas referências
na fixture descartável local e recalcula os CRCs, preservando as imagens de
registros. Exige marcador de fixture privada, trava exclusiva e recibo novo;
**não é ferramenta de restauração ou migração e nunca deve ser usada em produção**.
Foram remapeadas 2.095 imagens do segmento 131. O arquivo original foi preservado.

Foi usado o servidor publicado e o SDK qualificado 0.5.26+schip1, sem recompilar
o motor. Durabilidade ativa; Fleet, group commit e experimentais desligados no
benchmark de escala. O teste sintético separado usa Fleet em três réplicas.

| Caso | Primeira consulta | Consultas seguintes |
| --- | ---: | ---: |
| Cópia sem remapear inodes | 1,764 s | 0,952–0,967 s |
| Cópia com recuperação efetiva | 32,603 s | 0,937–0,986 s |
| Reinício seguinte, recuperação já concluída | 2,192 s | 0,951–0,983 s |

Na recuperação efetiva houve 29,63 segundos de CPU e cerca de 3,98 GB de escrita
contabilizada localmente. O armazenamento local Btrfs e a concorrência durante
o diagnóstico diferem do schip: esses números não são comparação de desempenho
entre hosts. O rastreio com strace é separado e seus tempos não entram na tabela.
Todos os seis resultados do caso com recuperação têm 176 grupos e o mesmo hash
da medição de produção: `90fe22a183d9a68b8fd07ff04446238f199c1d9424e41a0808a161168d3515df`.

## Regressão e limites

`test/fleet_retencao_parada_check.py`, acessível por
`make fleetretencaoparadacheck`, semeia dois bancos e três réplicas locais, faz
COMMIT/ROLLBACK em cada origem e confere valores exatos, agregação, índice
secundário e convergência antes e depois de reiniciar. O controle sem Fleet
termina sem redo; as três réplicas Fleet anunciam parada limpa mas deixam dois
segmentos cada, e substituem índices ao reabrir.

O modo normal **falhou** no requisito de parada sem redo da 0.5.26. A execução
com `--expect-defect` confirmou a reprodução; ela não serve para aceitar release.
O alvo novo é diagnóstico explícito; não altera recibos congelados nem disfarça
uma falha como gate aprovado.

As regressões existentes de primeira leitura e espera por COMMIT/ROLLBACK
passaram. A regressão Fleet de lacunas também passou: 80 leituras MySQL/PG,
80 commits e 40 rollbacks; máximos 32,105 ms (MySQL) e 35,230 ms (PG).

A correção futura precisa concluir o fechamento/checkpoint do redo dos handles
do agente depois de drenar a aplicação e sincronização, respeitando outros
usuários vivos e os limites de encerramento do supervisor. Não se deve apagar
redo manualmente, pular recuperação, desabilitar durabilidade ou apenas aumentar
o timeout da consulta. A validação deverá incluir parada limpa, falha injetada,
reinício, múltiplos bancos e consumidores C antes de preparar outro pacote.

Evidências locais: `build/retention-spike-0526-20261022/summary.json` e arquivos
adjacentes. Bancos, arquivo do backup e journal ficam no subdiretório `private/`.
