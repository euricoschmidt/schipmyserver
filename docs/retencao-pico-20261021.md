# Pico de 13,27 segundos na retenção — 21/10/2026

## Conclusão e limite do diagnóstico

A causa **exata do episódio em produção permanece não confirmada**. Não foi
reproduzido um pico espontâneo de 13 segundos no banco copiado. Nenhuma correção
especulativa foi aplicada ao motor; não há pacote novo nem implantação decorrente
desta investigação.

O registro original mostra `SELECT itemid,min(clock) FROM history GROUP BY itemid`
levando 13,2744566 segundos na réplica 1 do schip, na primeira validação após a
atualização. A repetição, com o mesmo limite de dez segundos e sem configuração
alterada, levou 0,779327 segundo nessa réplica e 0,949377 na réplica 2. O primeiro
registro foi preservado como falha, não reclassificado como aprovação.

Não há contadores de CPU, leituras físicas ou esperas correspondentes à execução
original. As consultas ao journal dos serviços e do sistema no intervalo
03:38–03:42 UTC não trouxeram entradas úteis. Ausência de entradas não demonstra
ausência de contenção. O helper antigo também interrompe ao falhar a asserção,
antes de persistir o hash e os detalhes de todas as consultas.

O slowlog MySQL existente mede `My_query_run`, dentro de `My_query`; o
estacionamento anterior no loop dos workers fica fora desse relógio. Portanto,
ausência de consulta lenta registrada não exclui uma espera percebida pelo
cliente. O diagnóstico precisa separar espera, abertura do banco e execução.

## Reprodução isolada com o mesmo banco

Foi lido somente o backup frio preexistente do schip:
`/home/schip-release-backups/0.5.25-20261021T033421.428861Z/backup/data-0/zabbix_pg`.
A transferência usou prioridade baixa de CPU e I/O; nenhuma consulta de carga,
mudança de configuração, parada ou instalação foi feita em produção. Uma tentativa
de transferência sem compressão foi interrompida; somente a segunda transferência
completa, com saída zero, foi usada. O original copiado permanece separado da
cópia de trabalho privada local.

O servidor e as bibliotecas são os artefatos qualificados da 0.5.25+schip1,
selecionados por `LD_LIBRARY_PATH` privado. Binário SHA-256:
`3c74e7994d659e8df9f44d0efc0cc87faf6582c162b57359a9d42708ebb159de`.
Durabilidade ativa, Fleet desligado no benchmark de escala, group commit e
experimentais desligados. Cada tabela foi medida em três processos reiniciados,
com três consultas por processo. `USE` fica fora do cronômetro, como no helper
da implantação; não há `COUNT(*)` nem outra consulta à tabela antes da primeira
retenção medida.

| Tabela | Linhas vivas na cópia | Grupos | Primeiras leituras após reinício | Maior leitura seguinte |
| --- | ---: | ---: | --- | ---: |
| history | 7.313.897 | 176 | 1,997 / 1,595 / 1,520 s | 0,980 s |
| history_uint | 5.271.924 | 212 | 1,398 / 1,210 / 1,185 s | 0,682 s |

Os 18 hashes coincidem com um cálculo independente sobre registros vivos dos
arquivos do backup, e com os hashes da validação após a implantação. O oráculo
respeita o número de slots do cabeçalho, sem interpretar a reserva final do mmap
como registros; valida a lista compacta de livres e não mostra valores coletados.

Na primeira leitura de history houve 1,68 segundo de CPU, aproximadamente
146 MB de leitura física e 40 MB de escrita contabilizada pelo kernel. Na
segunda leitura houve 0,98 segundo de CPU e zero leitura física. A abertura
inicial do banco e seus arquivos tem custo: `Tdb_open` abre as tabelas e índices
do catálogo, não apenas history. Um rastreio separado confirmou abertura e mmap
de arquivos; seus tempos incluem sobrecarga do tracer e foram excluídos da tabela.

O benchmark solicita `POSIX_FADV_DONTNEED` somente nos arquivos privados antes
dos reinícios. Isso é uma solicitação ao kernel, não garantia de cache totalmente
frio. O armazenamento local é Btrfs, diferente do armazenamento do schip, e o
benchmark grande não reproduz a topologia Fleet nem a carga concorrente completa
da produção. Os resultados demonstram que a massa e a primeira abertura, neste
ambiente, não bastaram para reproduzir o pico; não descartam contenção de I/O
no episódio original.

## Espera controlada e regressões

O novo `test/retencao_primeira_leitura_check.py` cria somente dados sintéticos:
80 mil linhas vivas, 20 mil exclusões confirmadas e 200 mil lacunas. Valida a
primeira retenção em três reinícios sem aquecimento prévio da tabela, nove hashes
contra o resultado esperado e limite de cinco segundos nessa massa.

Em seguida mantém uma alteração de history aberta em outra sessão. A retenção
deve esperar e devolver os mesmos mínimos depois de COMMIT ou ROLLBACK; não pode
ler dados não confirmados, consumir CPU em espera ativa ou bloquear outro banco.
Na execução diagnóstica com retenção deliberada da transação por 13 segundos:

| Liberação | Retenção percebida pelo cliente | CPU de todos os processos SQL | Leitura de outro banco durante a espera |
| --- | ---: | ---: | ---: |
| ROLLBACK | 13,019 s | 0,01 s | 2,934 ms |
| COMMIT | 13,041 s | 0,03 s | 0,630 ms |

Esse atraso foi **injetado**: comprova o mecanismo de espera e o isolamento,
mas não comprova que uma transação dessas estava aberta no incidente original.
Uma segunda execução com a duração curta padrão também passou após os ajustes
finais dos scripts.

Foi repetido o `test/retencao_lacunas_check.py` existente em três réplicas Fleet
locais com durabilidade ativa e experimentais desligados: 80 leituras MySQL/PG,
80 commits e 40 rollbacks passaram. Máximos de retenção: MySQL 27,785 ms e PG
30,950 ms. Não houve evidência de retorno do defeito antigo de percorrer a lista
de livres para cada slot zerado.

O teste novo integra `make retencaoprimeiracheck` e o gate
`scripts/release_regressions.py`, sem alterar os recibos congelados da versão
já publicada. A suíte completa de lançamento não foi repetida: não houve mudança
no código C do servidor ou da libschip.

## Evidências e próximo diagnóstico necessário

Resultados: `build/retention-spike-20261021/`. Os JSONs contêm tempos, contadores
e hashes; banco e rastreios ficam no subdiretório privado, fora dos arquivos de
regressão. Ferramentas reutilizáveis:

- `scripts/retention_first_read.py`: primeiras leituras, CPU, I/O, falhas de página
  e amostras de espera dos processos SQL; exige marcador de fixture privada e
  recusa socket já existente.
- `scripts/retention_snapshot_oracle.py`: conferência independente para os layouts
  de history/history_uint examinados; rejeita outros layouts e listas legadas.
- `test/retencao_primeira_leitura_check.py`: regressão sintética, sem acesso remoto.

Para fechar a causa histórica, faltam evidências simultâneas de uma recorrência:
tempo total no cliente, tempo de abertura/execução, espera por transação/fila,
CPU e I/O dos processos e pressão do armazenamento do host. Esta investigação
não habilitou instrumentação nem provocou nova carga no schip. Com os registros
existentes não é correto declarar o pico definitivamente explicado ou corrigido.
