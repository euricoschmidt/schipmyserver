# Presenca do criador e recuperacao concorrente de redo

Correcao local de 20/10/2026; sem alteracao de producao.

## Causa e reproducao

`Tdb_open` conservava uma trava OFD compartilhada em `sets/redo.lock` ate
fechar o handle. `Tdb_new` pulava a recuperacao, mas tambem deixava de tomar
essa trava. Enquanto o criador continuava gravando, outro processo podia
obter a exclusiva, considerar o log abandonado e reaplicar imagens antigas.
Isso independia da reciclagem de blocos externos.

Na falha intermitente capturada, a atualizacao apontava para o offset
4588644; a leitura fisica posterior encontrou novamente 4572256 e o valor
confirmado anterior. Era a imagem da linha voltando, nao uma sobrescrita do
payload no mesmo offset. A reducao deterministica confirma o mecanismo:
criar, confirmar valor 111, atualizar para 222 sem COMMIT e abrir/fechar em
outro processo. Antes da correcao, o valor volta indevidamente a 111.

## Correcao

A criacao conserva a trava compartilhada assim que os mapas de catalogo
estao disponiveis, antes de publicar o handle e das transacoes de usuario.
Esse caminho nao reaplica o proprio log. O abridor comum so recupera quando
consegue a exclusiva. Abertura e criacao retornam falha se nao conseguirem
obter ou conservar a protecao; nao entregam um handle desprotegido.

Nao houve mudanca no formato dos registros, do redo ou da ABI publica.
Nao foi acrescentada sincronizacao por escrita: a trava cobre a vida do
handle. O rollback e a barreira duravel dos commits permanecem ativos.

## Verificacoes

- Caso deterministico com controle negativo da biblioteca anterior, seguido
  de rollback para 111 na biblioteca corrigida.
- Recusa de abertura/criacao com `redo.lock` inacessivel.
- Suite `.var` normal e AddressSanitizer, C/SQL, indices, gatilhos,
  savepoints, falhas de flush, reinicio e recuperacao apos queda.
- Repeticao da sequencia original com criador vivo e dois escritores com
  fluxos de valores diferentes; consulta exata antes de cada COMMIT.
- Suites existentes de transacao, sequencias, writesets, leituras SQL
  concorrentes, texto indexado, redo/rollback e parada limpa.
- Fleet isolado com tres replicas, compactacao offline, recuperacao por
  doador, backlog e escritas depois de cada retorno.

O roteiro de perda de paginas desde S0 usa texto fixo CHAR. O coletor
`.var` pode fazer checkpoint mesmo sem atingir o limite do redo: descartar
essas paginas ja sincronizadas e voltar a um S0 mais antigo nao simula uma
queda valida. O roteiro CKPT conserva VARCHAR e os checkpoints reais sem
voltar dados para tras. Ambos os modelos sao conferidos; com redo desligado,
o controle da perda de paginas deve falhar. Os logs da tentativa com o S0
invalido permanecem preservados, sem serem classificados como aprovacao.

Os resultados consolidados ficam em `build/var-contention-validation/`.
Esta verificacao isolada nao equivale a um ensaio prolongado de producao.
