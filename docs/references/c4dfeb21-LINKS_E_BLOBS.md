<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Links, Listas Encadeadas e Blobs

## Relacionamento nativo

Esta seção descreve os Pt/Lt nativos. As FKs SQL usam o formato agrupado v3:
até dois arquivos por tabela (`.fk.s.lkn` e `.fk.m.lkn`), com um slot fixo de
16 bytes por relação e registro. Identidades e gerações ficam no cabeçalho;
não há `.ready`. A chave SQL permanece no filho e o recid do pai é resolvido
em memória. Veja [FOREIGN_KEYS.md](649246aa-FOREIGN_KEYS.md).

SchipDB implementa relacionamento mestre/detalhe usando listas duplamente
encadeadas — mas os ponteiros da lista **não moram no registro**. Cada
relacionamento tem seu próprio arquivo externo `.lkn` (`{tabela}.{campo}.lkn`),
um array cru indexado 1:1 pelo recid da tabela que ele acompanha. Declarar,
remover ou alterar um relacionamento não muda o layout físico das tabelas
envolvidas — só cria/apaga o `.lkn` correspondente.

O lado filho usa um campo com flag `Pt`. Esse campo guarda só a chave do pai —
nenhum byte extra é reservado no registro para encadeamento.

O lado pai usa um campo `Lt`. Esse campo não ocupa espaço nenhum no registro:
é só um marcador de schema que diz "existe uma lista de filhos aqui" e dá nome
ao `.lkn` do lado pai.

```text
Pai (arquivo {tabela_pai}.Lt<filho>.lkn, 1 par por recid do pai)
  [0] = primeiro filho
  [1] = ultimo filho

Filho (arquivo {tabela_filha}.<campo_pt>.lkn, 1 par por recid do filho)
  [0] = proximo na lista do mesmo pai
  [1] = anterior na lista do mesmo pai
```

`Tflat_pointer_size` é `sizeof(Trec) * 2` — sempre 16 bytes por par, porque o
recid é fixo em `Trec` (8 bytes) em toda a biblioteca, inclusive nos índices
`Ix` via libschiptree.

Um campo `Pt` com `mat > 1` (array de relacionamentos — o mesmo filho podendo
pertencer a várias listas do mesmo tipo ao mesmo tempo) é suportado: o `.lkn`
do lado filho reserva `mat` pares por recid em vez de 1. O lado pai continua
com 1 par só, porque cada posição do array é uma lista independente do
mesmo pai.

## Montagem dos links

`Tdb_linkset` percorre os campos `Pt` da tabela filha e procura, na tabela pai,
um campo `Lt` ou `Type_blob` correspondente (`cdfile` de um apontando para o
outro). Quando encontra, abre os dois `.lkn`:

- `{tabela_filha}.{campo_pt}.lkn` — pares prev/next do filho, `mat` pares por
  recid;
- `{tabela_pai}.{nome_do_Lt}.lkn` — par head/tail do pai, 1 por recid.

Duas validações rodam nessa mesma varredura e **encerram o processo** se
falharem — um schema quebrado nunca chega a abrir:

- **`Pt` sem `Lt` correspondente**: se nenhum campo `Lt`/`Type_blob` no pai
  apontar de volta para o filho, a abertura termina com
  `Tdb_err_orphanpt`. Antes disso, o link ficava silenciosamente sem efeito e
  a falha real só aparecia depois, numa gravação.
- **Dois `Pt` no mesmo filho apontando para o mesmo pai**: a busca por `Lt`
  casaria os dois com o mesmo campo do pai — as duas listas se misturariam no
  mesmo `.lkn`. A abertura termina com `Tdb_err_ptdup` antes de chegar a esse
  estado.

Nenhuma das duas exige `-hash` nem qualquer flag para disparar: são erros de
schema, não de divergência de dataset.

## Escrita com link

`Tdb_write` trabalha em duas fases:

1. Fase 1 (`Tdb_flg_link_fase1`): só valida/auto-cria o pai (se a tabela pai
   for `Auto` e a FK vier vazia). Nenhum ponteiro é escrito ainda — o recid do
   filho só existe depois do passo 2, e é ele que indexa o `.lkn`.
2. Grava o filho e seus índices (`Tflat_writerec`).
3. Fase 2 (`Tdb_flg_link_fase2`): com o recid do filho conhecido, acha a
   cauda atual do pai, encadeia o novo filho (`.lkn` do filho) e atualiza o
   pai e o vizinho antigo (`.lkn` do pai e, se preciso, `.lkn` do próprio
   vizinho). A escrita no `.lkn` já é a persistência — não há um segundo
   `Tdb_rewrite`/`Tflat_writerec` para "salvar" o ponteiro depois.

Isso garante que o filho entre na lista correta do pai no momento da inserção.

## Rewrite com mudança de pai

`Tdb_rewrite` compara imagem antiga e atual dos campos `Pt`.

Se a chave do pai mudou:

1. remove o filho da lista antiga (`Tdb_deletelink`);
2. valida/prepara a lista nova;
3. regrava o registro;
4. encadeia na lista nova.

Índices também são removidos e regravados quando a chave indexada muda.

## Delete com cascata/listas

`Tdb_delete`:

- lê o registro;
- percorre campos `Lt` e deleta filhos ligados;
- remove índices;
- remove o registro das listas em que participa (`.lkn` do pai e dos
  vizinhos, via `Tdb_deletelink`);
- marca o registro como deletado no flat.

Assim a tabela não fica apontando para filhos removidos nem para pais removidos.

Todo recid novo, ao ser gravado (`Tdb_write`), já ganha seu par zerado em cada
`.lkn` onde a tabela é o lado pai — mesmo antes do primeiro filho existir.
Isso garante que o `.lkn` sempre tenha exatamente o mesmo número de recids que
a tabela que ele acompanha, sem precisar de checagem de limites na leitura.

### Por que o filho apagado ainda "sabe" o próximo

`Tdb_deletelink` apaga um filho da lista **religando os vizinhos** (o mestre
passa a apontar para o vizinho, ou o vizinho passa a apontar para o outro
vizinho) — mas deliberadamente **não zera o próprio par prev/next do filho
apagado**. Isso é o que permite a `Tdb_delete(pai)` continuar a cascata: o
cursor do `Tdb_forlist` que está "parado" no filho recém-apagado ainda lê,
naquele mesmo par (agora órfão mas intacto), o recid do próximo irmão, e
segue para ele. Só um `Tdb_write` que reciclar aquele recid mais tarde zera o
par de verdade (via `Tlnk_zero`, na primeira linha de `Tdb_write`).

### Lock cobre a cascata inteira, não cada filho isolado

`Tdb_lock_all` (usado por `Tdb_write`, `Tdb_rewrite` e `Tdb_delete`) trava a
tabela chamada, os mestres `Pt` que a operação vai mutar **e também os filhos
`Lt`**. O motivo dos filhos `Lt` entrarem na lista é exatamente a cascata
acima: sem eles, cada `Tdb_delete(filho)` dentro do laço travava e destravava
a tabela filha individualmente, deixando uma janela destravada entre uma
iteração e a próxima. Nessa janela, outro processo podia reciclar o recid que
acabou de ser apagado (escrevendo um filho novo ali) e zerar, via
`Tlnk_zero`, o exato par prev/next que a cascata ainda ia ler para achar o
próximo irmão — perdendo o rastro e deixando o restante dos filhos órfão
(pai já apagado, filho nunca chegou a ser apagado). Como o lock por tabela é
idempotente dentro do mesmo processo (`m->lock`), travar a tabela filha uma
vez no início da cascata mantém o lock por toda a duração do laço, incluindo
as chamadas recursivas de `Tdb_delete` para netos.

## Navegação com `Tdb_forlist`

A macro pública:

```c
#define Tdb_forlist(pfile, flink, fg) \
    for(Tdb_startlink(pfile, flink, fg); Tdb_linknext(pfile, fg) > 0;)
```

Exemplo:

```c
Tdb_forlist(pedido, f_teste_cliente, Tflat_flg_next) {
    /* pedido->f->rec contem o proximo pedido do cliente corrente */
}
```

Direções:

- `Tflat_flg_next`: primeiro para último.
- `Tflat_flg_prev` ou flags equivalentes de navegação: último para primeiro,
  quando o fluxo usa a direção reversa.

## Vantagem sobre busca por FK

Em um modelo relacional tradicional, para listar filhos de um pai costuma-se
buscar por índice de chave estrangeira. No SchipDB, o pai já tem a entrada da
lista (no seu `.lkn`) e cada filho aponta para o próximo (no `.lkn` dele). A
navegação é proporcional ao número de filhos daquele pai, não ao tamanho da
tabela filha.

## Blobs

Campos `Type_blob` são tratados como subtabelas auxiliares — e essa relação
"tabela original ↔ subtabela de chunks" usa exatamente o mesmo mecanismo de
`.lkn` descrito acima: o campo `Type_blob` funciona como o lado `Lt` (seu
`.lkn` guarda o primeiro/último chunk), e o campo `id` da subtabela funciona
como o lado `Pt` (seu `.lkn` guarda o encadeamento entre chunks).

Ao abrir uma tabela com blob:

1. `Tdb_openfile` cria um `Tfile` auxiliar.
2. O nome da subtabela combina tabela e campo.
3. A subtabela usa schema `a_blob`.
4. `Tdb_linkset` liga a subtabela ao registro dono, abrindo os dois `.lkn`.

## Escrita de blob

`Tblob_write` divide o buffer em blocos. Cada bloco é um registro da subtabela
blob — só o "id" (a FK para o registro dono) precede o payload no registro do
chunk agora; o encadeamento prev/next entre chunks vive no `.lkn` do campo
`id`, gerenciado por `Tdb_writelink`, não mais em bytes embutidos logo após o
payload. Se já existem blocos ligados, eles são reutilizados e reescritos; se
falta espaço, novos blocos são adicionados ao fim e ligados ao dono.

## Leitura de blob

`Tblob_read` percorre a lista de blocos com `Tdb_forlist`, concatena os blocos
em um `Tbuf` e retorna o conteúdo.

## Delete de blob

`Tblob_delete` zera o tamanho (`bsize`) e regrava o registro mestre. Os blocos
podem ser reaproveitados em escrita posterior.

## Backup e restauração

O dump binário (`-o backup`) grava o `recid` na frente de cada registro, e é
isso que permite restaurar `Pt`/`Lt`: o `Pt` guarda o `recid` do pai, que
continua valendo no destino. O `Lt` não gera byte por registro — a lista mora
no `.lkn` —, mas é descrito no cabeçalho, senão o schema recriado perde o lado
mestre e o `Pt` do filho fica órfão.

Os `.lkn` são reconstruídos no fim da restauração, com o mesmo trio do comando
`manut`: `Tdb_linkset()` → `Tdb_linkclear()` → percorrer religando com
`Tdb_writelink()` nas duas fases. No fim, e não durante a carga, porque um
filho pode ser gravado antes do pai.

Blob vai no dump via `Tblob_read`; na volta, `Tblob_write` roda **depois** do
`Tdb_write`, porque ele reescreve o registro mestre com o ponteiro da cadeia.

> `Tfile_fieldbyname()` **não acha coluna blob**: ela passa por `Tvar_valid()`,
> que recusa `Type_blob` e `Lt` de propósito. Quem precisa desses campos varre
> `p->F` direto.

Detalhes em [BACKUP.md](9dc9c8a1-BACKUP.md).

---

### Propriedade Intelectual e Contato

**libschip** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*
