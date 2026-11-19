# Compactacao fisica de replicas Fleet

Validacao local em 20/10/2026, com tres replicas, dois bancos, durabilidade
ativa, group commit desligado e opcoes experimentais desligadas.
Nenhuma instalacao ou alteracao foi feita em producao.

Os cenarios Fleet passaram. A divergencia de valor encontrada na suite C
concorrente foi isolada e corrigida: o criador de um banco nao conservava a
trava de presenca do redo, permitindo que outra abertura reaplicasse imagens
antigas sobre uma transacao viva. O teste deterministico reproduz a falha
anterior mesmo sem reciclar blocos `.var`. A criacao agora conserva a mesma
protecao de uma abertura, e falhas dessa protecao recusam o handle.
Ver [causa, correcao e testes](redo-presenca-criador.md).
As alteracoes continuam locais; nao houve publicacao nem implantacao.

## Comportamento e correcoes locais

`dbschip-admin -o trim` reorganiza os arquivos de uma replica. O Fleet replica
imagens logicas, incluindo os valores longos; offsets e tamanho dos heaps
podem diferir entre replicas. O trim nao e uma operacao distribuida e nao
deve produzir transacoes de UPDATE nem executar gatilhos.

O novo `--offline`, exclusivo de `trim`, conserva as travas `fleet.no.lock`
e `fleet.local.lock` enquanto opera, recusando hospedeiro ativo ou clientes
C conectados. Somente depois disso evita a associacao automatica ao agente.
A compactacao de cada campo exige tambem exclusividade no mapa da tabela.
O codigo sincroniza os dados e drena redo antes de mover offsets, preserva
uid/gid/modo do heap e sincroniza os arquivos e a publicacao no diretorio.
O formato `.var` e a ABI publica nao mudaram.

Foi reproduzida uma falha independente do trim: apos uma copia Fleet,
um gatilho AUTO_INCREMENT podia gerar ID ja existente. O controle sem trim
tambem falhou. A aplicacao de imagens agora eleva a sequencia local ate os
valores explicitos replicados, sem gerar outro valor ou substituir zero e
IDs negativos. Ha regressao especifica em `writeset_recid_check.c`.

## Procedimento que o teste exercita

1. Conferir integridade, posicao aplicada, membros saudaveis e quorum.
2. Parar somente a replica escolhida e fechar seus clientes C. Em hosts com
   duas replicas, nao parar ambas quando isso retirar a maioria do cluster.
3. Fazer backup frio completo da raiz, com configuracao, identidade, estado,
   logs e todos os bancos. Nao copiar sockets como se fossem dados.
4. Com a replica parada, compactar os bancos selecionados com o servidor e
   as bibliotecas da mesma revisao. Exemplo, **apenas depois do backup**:

   ```sh
   SCHIP_DBROOT=/caminho/da/replica dbschip-admin -d banco -o trim --offline
   ```

5. Conferir codigo de saida e valores/indices numa copia de validacao antes
   de reingressar a replica. Auditoria deve permanecer identica.
6. Reabrir com Fleet, aguardar recuperacao do atraso e conferir novamente
   dados, quorum, ausencia de divergencia e novas escritas pela replica.
7. Somente entao passar a proxima replica.

**Interrupcao ou erro durante o trim exige manter a replica parada e
restaurar o backup frio completo.** A atualizacao dos registros e a troca do
heap envolvem arquivos distintos e nao sao atomicas em caso de queda.
Um teste injeta EIO no rename depois da escrita dos offsets, exige retorno
de erro, restaura o backup e repete a manutencao. Nao ha promessa de retomar
automaticamente um trim interrompido nem de compactacao online.

## Regressao isolada

```sh
make fleetcompactcheck OBJ_DIR=build/var-reuse-server \
  SCHIP_LIB="$PWD/build/var-reuse-isolated/lib" \
  FLEET_COMPACT_ADMIN="$PWD/build/var-reuse-isolated/bin/dbschip-admin"
```

O servidor e o admin privados precisam estar compilados previamente.
`test/fleet_compact_check.py` aceita tambem `--control-no-trim`. O teste usa
portas locais e raizes novas em `/var/tmp`, conserva backups e evidencias,
e limpa somente os processos que criou. Verifica cada replica, hashes
logicos por comparacao integral de linhas, indices longos, auditoria,
rollback, backlog, escritas em cada origem, queda forcada e reinicio total.
As quedas forcadas exercitaram **recuperacao por copia de doador**, nao uma
suposta recuperacao local do heap compactado. Sao necessarios doadores e
quorum disponiveis. O ensaio nao substitui carga real prolongada.
