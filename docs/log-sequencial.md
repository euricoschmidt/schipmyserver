<!-- Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.
Documentacao proprietaria e confidencial. -->

# Log sequencial de refazer (fase 0 do Fleet)

13/10/2026. Objetivo: no modo durável (`SCHIPMY_SYNC_ON_COMMIT=1`) o commit
desce **um** arquivo sequencial em vez de ~6 arquivos de dados e índices. O
Galera/InnoDB faz 5.611 TPS em write_only durável; o schip, 3.051 com o
sincronizador único — a diferença é o número de arquivos por transação.

## O que é e o que não é

É um log de **refazer** (redo). No commit vão para o log as imagens NOVAS dos
slots que a transação alterou; só o log recebe `fdatasync`. Os arquivos de
dados descem quando o kernel quiser. Depois de queda, a primeira abertura do
banco reaplica o log.

Não é um WAL de desfazer: a escrita continua indo direto ao `mmap` antes do
commit, e o kernel pode levar ao disco a escrita de uma transação que depois
cai. A atomicidade depois de queda fica como hoje. O que muda é só o custo da
durabilidade do que foi confirmado.

## O que a transação altera e como cada parte fica durável

| parte | onde | durável por |
|---|---|---|
| slot do registro (ins/upd/del) | arquivo plano | **imagem no log** (lista do desfazer: tabela + recid) |
| ponteiros da lista livre, `count` | cabeçalho e slots vizinhos | **reconstruídos** na recuperação a partir dos slots |
| índices | `.idx` | **refeitos** na recuperação (`Tflat_reindex`) para as tabelas do log |
| cauda de texto longo | `.var` (append + sobrescrita) | `fdatasync` no commit (já era necessário — ver lacuna 1) |
| célula Pt/Lt | `.lkn` | `fdatasync` no commit (lista `Tdb_linkundo` — ver lacuna 2) |
| ligação de FK | `fkfiles` | `fdatasync` no commit (como hoje) |
| catálogo / DDL | vários | DDL força checkpoint antes; log nunca atravessa DDL |

Na carga do sysbench (CHAR fixo, sem Pt/Lt nem FK) o commit desce só o log.

## Lacunas já existentes no modo durável (corrigidas junto)

1. `.var` nunca recebia `fsync` (nem `Tdb_sync`, nem a thread do servidor):
   texto que transborda do registro podia não estar no disco quando o OK saía.
2. `.lkn` de Pt/Lt também não (o `Tdb_sync` só via `fkfiles`).

## Formato

Segmentos `<catalogo>.redo.<n>`, escritos com `O_APPEND` (uma entrada = um
`write`, atômico entre processos). Entrada: magia, tamanho, CRC32C, geração do
esquema, itens `{caminho relativo, inode, offset do cabeçalho, recsize, recid,
imagem}`. Recuperação para na primeira entrada truncada ou com CRC errado.

A entrada é gravada DENTRO do commit, antes de soltar as travas de linha: quem
altera a mesma linha depois grava depois no log. O `fdatasync` do log vem
depois (commit agrupado); um `fdatasync` cobre todas as entradas anteriores, e
o sincronizador único entre workers agrupa quem chega junto.

## Checkpoint

Estado no `<catalogo>.locks` (região compartilhada): segmento ativo e
escritores em voo por segmento. Quando o ativo passa do limite
(`SCHIP_REDO_MAX`, padrão 64 MB): gira para o próximo, espera os escritores do
antigo, lê o antigo para saber as tabelas, desce todos os arquivos delas
(dado, índices, `.var`, `.lkn`) e apaga o segmento. Roda numa thread, um por vez
no banco.

Desde 13/10 à noite (ver "Estado em 14/10" abaixo): a posição de cada entrada
é reservada por contador atômico em `redo.ctl` (`pos[]`, controle v2) e gravada
com `pwrite`; segmento processado vira `redo.livre.<n>` (até 2) e é
reaproveitado no giro seguinte (sobrescrever blocos já escritos: `fdatasync`
0,54 ms contra 1,29 ms de append no disco do subspace); segmento novo sem livre
é PRÉ-ALOCADO com zeros pela thread do checkpoint antes de publicar; e o
checkpoint é PREGUIÇOSO: os segmentos giram, mas só o excesso sobre
`SCHIP_REDO_SEGS` (padrão 8) é processado e reciclado (escrita parcial no log
processa todos).

## Recuperação

Na abertura do banco, quem pega a trava exclusiva de `<catalogo>.redo.lock`
(ninguém vivo usando) reaplica: imagens nos slots com `pwrite`; por tabela
tocada, `count` ≥ maior recid, lista livre refeita por varredura (slots com
marca de apagado, inclusive remoção adiada), marca `<tabela>.reidx` que faz a
abertura da tabela refazer os índices. Item cujo inode não confere (arquivo
substituído) é ignorado. Depois: `fdatasync` dos tocados, do diretório, e
apaga os segmentos.

## Chaves

- Só com escrita paralela (`Tdb_concorrente`) e modo durável.
  `SCHIP_REDO=off` volta ao commit que desce os arquivos.
- Teste de queda: snapshot dos dados, transações, `kill -9`, restaura os
  arquivos de dados do snapshot (simula escrita que não chegou ao disco),
  mantém os segmentos, sobe e confere que todo commit confirmado está lá.

## Estado em 13/10/2026 (0.5.16~fase0.15)

Implementado como desenhado (libschip `dbredo.c`; `Tdb_sync` monta a entrada
a partir do desfazer; servidor usa `Tdb_sync_adiar` + `Tdb_sync_lista`), com
estas correções vindas dos testes:

- **Parada limpa não deixa log.** O último a fechar o banco (consegue a trava
  exclusiva de `redo.lock` depois de soltar a própria) faz o checkpoint e apaga
  os segmentos. Sem isso, a abertura seguinte reaplicava imagens velhas por
  cima do que outro escritor sem log gravou no meio: no subspace, a fase0.13
  rodou entre duas sessões duráveis e a reaplicação de 49.034 imagens
  ressuscitou linhas removidas — chave primária duplicada, tabela sem abrir.
  `test/redo_parada_limpa_check.sh` reproduz com o build anterior.
- O primeiro segmento é criado pelo append: `fsync` do diretório junto.

Risco que sobra: **queda** com o modo durável, depois uma versão SEM log
gravando na base, depois uma versão com log abrindo — reaplica imagens velhas.
Toda versão com esta libschip reaplica antes de abrir, então o risco é só
voltar para um binário antigo depois de uma queda.

Testes: `test/redo_log_check.sh` (queda simulada; principal e `CKPT=20000`;
`REDO=off` como controle que tem de falhar), `test/redo_parada_limpa_check.sh`,
`test/redo_rollback_check.sh` (14/10).
Não mudam: atomicidade depois de queda (escrita em voo pode ficar no disco),
`AUTO_INCREMENT` ainda faz `fsync` do `.seq` por linha no modo durável.

## Estado em 14/10/2026 (0.5.16~fase0.19, instalada em schip e subspace)

- **Reciclagem, pré-alocação e checkpoint preguiçoso** (seção Checkpoint).
  Cada entrada leva o número do segmento + 1: entrada de um uso anterior do
  arquivo não casa. A reciclagem nunca atravessa reinício — a recuperação, com
  a trava exclusiva, apaga os livres (senão um livre voltaria com o mesmo
  número e as entradas velhas passariam por válidas). Queda com o controle v1
  ainda reaplica o formato antigo.
- **COMMIT não desce tabela que não tocou.** O commit sincronizava toda tabela
  marcada suja, inclusive sujeira de ROLLBACK e da liberação adiada de slot;
  coberto pelo log, agora pula essas (lista livre e contagem a recuperação
  refaz). Para isso o **ROLLBACK registra no log as imagens que restaurou**
  (`Tdb_redo_imagens`, sem fsync próprio): `test/redo_rollback_check.sh`
  derruba o servidor com a restauração fora do disco e falha sem esse registro.
- **Fleet:** o agente aplica com o commit adiado (`Tdb_sync_adiar`) e uma
  thread junta os `fdatasync` da aplicação — antes eles rodavam no laço do
  agente (18-37% do tempo dele).
- **Teste de queda consertado:** `derruba KILL` congela o supervisor (SIGSTOP)
  antes de matar — senão ele refazia um worker que ficava órfão com a porta, e
  a rodada seguinte (o controle `REDO=off`) conversava com ele e "passava" sem
  rodar.
- **Medição:** o disco do subspace (Samsung 980 de consumo em RAID1) degrada
  depois de escrita sustentada (~6 GB): um dos dois fica ~95% ocupado e o
  `fdatasync` espera por ele; o Galera cai 38% com o mesmo volume. Medição
  durável logo após carga pesada precisa de pausa (`PAUSA_S`, 90 s).

