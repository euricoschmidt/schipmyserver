<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Concorrencia e Locks

## Objetivo

SchipDB usa arquivos mapeados em memoria compartilhada. Isso permite que mais de
um processo abra o mesmo banco, mas exige protecao nas operacoes que alteram
estrutura: escrita, rewrite, delete, lista de deletados, contador e links.

## Header compartilhado

O header `Tschiptree_map_header` fica no inicio do arquivo:

```c
typedef struct {
    int magic, keylen;
    Trec version, count, users, hdrlen, deleted[2];
    uchar node;
    pthread_mutex_t mutex;
} Tschiptree_map_header;
```

Campos importantes:

- `count`: ultimo registro/no logico.
- `users`: quantidade de mapeamentos abertos.
- `deleted[0]`: head da lista de deletados.
- `deleted[1]`: tail da lista de deletados.
- `mutex`: lock robusto compartilhado entre processos.

## Ativacao dinamica

`Tschiptree_map_lock` so tenta bloquear quando `h->users > 1`. Se apenas um usuario
esta com o arquivo aberto, a funcao retorna sem tomar lock. Isso reduz custo no
caso comum de processo unico. O mesmo teste (`h->users > 1`) aparece de novo,
independentemente, dentro de `Tschiptree_action` — os dois lugares precisam
ser lidos como uma unica otimizacao, nao dois mecanismos separados.

```text
users <= 1  -> sem lock pesado      (REMOVIDO em 2026-08-20)
users > 1   -> pthread_mutex robusto compartilhado
```

> **FECHADA em 2026-08-20.** O atalho `users <= 1` saiu: toda mutacao passa
> pela trava, e quem realmente esta' sozinho pede isso de forma explicita com
> `Tschiptree_flg_nolocks`. A janela descrita abaixo era real e foi MEDIDA
> antes da correcao -- 8 escritores abrindo ao mesmo tempo perdiam 2 registros
> em 30 execucoes, e uma barreira antes das escritas fazia o sintoma sumir,
> confirmando que a janela era a transicao de abertura. Custo de fechar,
> medido em processo unico com 2 milhoes de insercoes: 237 -> 254 ns por
> insercao (~7%) e ZERO na leitura, que nunca travou. O texto abaixo fica como
> registro do que era o problema.

> **Janela conhecida:** a leitura de `h->users` para essa decisão não é
> protegida pelo mutex (só a *escrita* de `users`, dentro de `Tschiptree_open`,
> é). Isso deixa uma janela estreita, só possível durante a transição de "um
> processo sozinho" para "dois processos": o processo A, sozinho (`users==1`),
> decide pular o lock e começa uma operação; nesse meio-tempo o processo B
> termina de abrir o mesmo arquivo (`users` vira 2) e começa sua própria
> escrita, que corretamente tenta o lock — mas a operação de A, já em
> andamento sem lock, não é excluída por ele. Uma vez que `users >= 2` de
> forma estável, a otimização passa a sempre travar e o risco desaparece. Na
> prática isso só é alcançável no exato instante em que múltiplos processos
> abrem o mesmo banco quase simultaneamente — por exemplo, vários workers de
> um pool pre-fork subindo ao mesmo tempo e escrevendo no primeiro request.
> Não é um bug novo introduzido por acidente: é uma otimização deliberada
> (evita o custo de um mutex robusto pshared no caminho comum de processo
> único) com uma janela de corrida que ainda não foi fechada. Se a aplicação
> depende de múltiplos processos escrevendo desde o instante em que o banco é
> criado/aberto pela primeira vez, considere serializar essa primeira abertura
> (ex.: só o processo pai abre/semeia o banco antes de fazer fork dos
> workers).

## Mutex robusto

O mutex e criado com:

- `PTHREAD_PROCESS_SHARED`: pode ser usado entre processos.
- `PTHREAD_MUTEX_ROBUST`: permite recuperar quando um processo morre segurando o lock.

Quando `pthread_mutex_lock` retorna `EOWNERDEAD`, a rotina chama
`pthread_mutex_consistent` e continua.

## Lock de vida do arquivo

Na abertura, a `schiptree` usa `fcntl` para detectar se ainda existem processos com
o arquivo vivo. Isso ajuda a corrigir `users` quando o ultimo processo anterior
morreu sem fechar corretamente.

## Sinais

Durante a regiao critica, `Tschiptree_setlock` bloqueia sinais como `SIGINT`,
`SIGTERM` e `SIGUSR1`. Isso reduz a chance de interrupcao no meio de uma
atualizacao estrutural.

## Operacoes protegidas

As rotinas principais que usam lock do mapa:

- `Tdb_write`
- `Tdb_rewrite`
- `Tdb_delete`
- operacoes da `schiptree` quando nao marcadas com `Tschiptree_flg_nolocks`

## Evitando lock duplo

Quando o flat ja esta protegido por `Tschiptree_map_lock`, a atualizacao dos indices
recebe `Tschiptree_flg_nolocks`. Assim o codigo evita bloquear novamente dentro da
`schiptree` para a mesma operacao de alto nivel.

Esse ponto e importante porque `Tdb_write`, `Tdb_rewrite` e `Tdb_delete` podem
alterar o flat e varios indices como uma unica operacao logica.

## Escopo de atomicidade

As operacoes de escrita protegem a consistencia interna de:

- registro flat;
- indices da tabela;
- lista de deletados;
- links pai/filho atualizados pela propria operacao.

### Transacao multi-comando

`Tdb_begin()`, `Tdb_commit()` e `Tdb_rollback()` agrupam varias escritas numa
transacao unica (`Tdb_intrans()` diz se ha' uma aberta). O desfazer e' por
imagem-anterior guardada em memoria: cada `Tdb_write`/`Tdb_rewrite`/
`Tdb_delete` registra o estado do registro antes de altera-lo, e o rollback
reaplica na ordem inversa.

Os locks tomados durante a transacao **nao sao liberados** no fim de cada
operacao, como no modo normal -- ficam retidos ate' o commit ou o rollback,
com teto de `Tdb_trans_max_locks` tabelas simultaneas (`src/dbschip.c`). E' o
que faz `SELECT ... FOR UPDATE` valer alguma coisa: sem reter, a linha travada
estaria livre no comando seguinte.

**Tabelas com `Pt`/`Lt` participam da transacao.** Antes da primeira mudanca
em cada celula `.lkn`, a transacao guarda sua imagem anterior em memoria; o
rollback restaura registros, caudas variaveis e ponteiros de lista na ordem
inversa. Se nao houver memoria para registrar essa imagem, a escrita falha
antes de alterar o ponteiro. A garantia continua sendo de rollback enquanto o
processo esta vivo; queda de maquina no meio da transacao ainda exige WAL ou
reconstrucao a partir do razao.

As FKs SQL agrupadas também registram as células alteradas no journal de
transação/savepoint. Todas as vistas de um arquivo usam o mesmo owner e o
índice absoluto do slot, evitando imagens anteriores independentes da mesma
célula. Rebuild exige transação sem escritas pendentes, serializa DDL, trava
mapas e publica nova geração do esquema. Invalida os mapas antigos antes de
renomear os arquivos; gerações diferentes entre pai e filho usam fallback.
Essa proteção da publicação não é uma promessa adicional de recuperação de
qualquer transação após queda. Ver [FOREIGN_KEYS.md](649246aa-FOREIGN_KEYS.md).

**Campo de comprimento variavel NAO e' recusado** (este texto dizia "ou blob"
e estava errado desde o formato `Tvarlen`). O transbordo vai para
`<tabela>.<campo>.var` em modo append e o registro guarda offset e tamanho:
desfazer o registro restaura o offset antigo, que continua apontando para o
conteudo antigo. O transbordo da operacao abortada vira espaco ocioso, que a
compactacao recolhe.

### O que a transacao NAO garante

Vale ser explicito, porque o nome "transacao" sugere mais do que ha' aqui:

- **Durabilidade e' OPCIONAL e vem desligada.** Por padrao `Tdb_commit()` nao
  sincroniza nada: as escritas ja' foram para o mapa e quem decide quando a
  pagina desce e' o kernel. Ligando `Tdb_sync_commit` (no servidor,
  `SCHIPMY_SYNC_ON_COMMIT=1`), o commit desce dado e indices das tabelas
  tocadas. Medido em disco real (RAID1 NVMe): autocommit linha a linha cai de
  85.429 para 1.057/s, mas em LOTE vai de 89.442 para 79.049/s -- o custo e'
  por COMMIT, e a transacao com muitas linhas o amortiza. O MariaDB paga o
  mesmo: 25.442/s sem durabilidade contra 1.612/s com
  `innodb_flush_log_at_trx_commit=1`.
- **Falha de flush PROPAGA.** `Tdb_sync` devolve `ERRO`, `Tdb_commit` repassa e
  o servidor responde erro ao cliente -- e a marca `sync_dirty` do arquivo so'
  cai quando o flush deu certo, para a proxima sincronizacao tentar de novo.
  Na primeira versao o retorno era ignorado e a marca caia mesmo em falha: em
  ENOSPC ou EIO o cliente receberia COMMIT com sucesso e o arquivo seria pulado
  depois.
- **Atencao ao medir:** `msync(MS_SYNC)` sozinho voltava em menos de 1 us, ou
  seja sem mandar nada ao dispositivo; quem garante e' o `fdatasync` do
  descritor. E banco em `tmpfs` (`/tmp` em muitas maquinas) faz `msync` e
  `fdatasync` virarem no-op: medir durabilidade ali da' "custo zero", que e'
  falso.
- **Nao ha' atomicidade apos queda.** Como as escritas vao direto, uma queda no
  meio deixa aplicado o que ja' foi gravado; o desfazer vive so' em memoria.
- **A isolacao vale entre PROCESSOS desde 2026-08-20.** Antes valia so' dentro
  do worker: duas conexoes em workers diferentes nao se enxergavam, e a
  garantia dependia de em qual worker a conexao caiu. Medido: a conexao B lia
  o valor nao confirmado da transacao aberta em A. Hoje `Tdb_begin` grava o PID
  do dono numa palavra `MAP_SHARED` (`<catalogo>.trans`), e quem nao e' o dono
  espera. Verificado: B bloqueia enquanto A esta' em transacao, acorda no
  `rollback` e le' o valor anterior -- esperou exatamente o tempo que A segurou.
- **Dono morto nao trava o banco.** A palavra guarda PID; se ele nao responde a
  `kill(pid, 0)` ela e' limpa. Verificado matando o cliente no meio da
  transacao: o banco volta a responder.
- **A posse e' tomada por compare-and-swap, e a falha ABORTA o `BEGIN`.** A
  primeira versao descartava o resultado do CAS: dois processos podiam passar
  juntos pela verificacao do servidor e ambos seguir com transacao LOCAL, cada
  um se achando o dono. Medido com `make transowncheck`: **8 de 8 processos
  ganhavam o BEGIN**; corrigido, 1 de 8. Quem perde recebe `Tdb_err_reclock`.
- **Isto e' SERIALIZACAO por banco, nao isolamento fino.** Transacao longa
  segura todas as consultas daquele banco, e nao substitui MVCC. Fora de
  transacao a leitura continua sem lock nenhum.
- **O custo e' de espera, nao de CPU.** Consultar e' ler uma palavra mapeada,
  sem syscall. O benchmark de um cliente so' NAO mede este custo, porque o
  bloqueio entre processos nunca dispara ali; ele aparece quando um worker
  segura transacao e outro quer o mesmo banco, e ai' e' proporcional a duracao
  da transacao.

O que continua faltando para ACID: durabilidade e atomicidade apos queda (ver
acima). `rollback` e' confiavel e ninguem mais le' o nao-confirmado, mas uma
queda de energia ainda deixa aplicado o que ja' foi gravado.

`Tdb_lock_all` (o helper usado por `Tdb_write`, `Tdb_rewrite` e `Tdb_delete`)
trava a tabela da chamada, os mestres `Pt` que ela referencia **e os filhos
`Lt`** (tabelas que apontam de volta para ela via `Pt`). Os filhos entram na
lista por causa do `Tdb_delete` em cascata (ver "Delete com cascata/listas"
em [LINKS_E_BLOBS.md](c4dfeb21-LINKS_E_BLOBS.md)): sem eles, cada filho apagado dentro
do laço de cascata soltava o lock da tabela filha ao retornar, abrindo uma
janela entre um filho e o proximo onde outro processo podia reciclar o recid
recem-apagado e corromper o ponteiro que a cascata usa para achar o proximo
irmao. O lock e idempotente por processo (`m->lock`), entao travar a tabela
filha uma vez no inicio mantem o lock por toda a cascata, inclusive as
chamadas recursivas para netos.

## Fechamento

`Tschiptree_map_close` decrementa `users`, sincroniza o mapa com `msync` e, se for o
ultimo usuario, reduz o arquivo para o tamanho logico:

```text
offset + count * recsize
```

Depois libera lock de vida, desfaz o `mmap` e fecha o descritor.

---

### Propriedade Intelectual e Contato

**libschip** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*
