<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Teste diferencial aleatório (`make fuzzcheck`)

## Por que ele existe

Em 31/08/2026, com os dois corpora em **100%** (532/532 no PostgreSQL,
502/502 no MySQL), estavam vivos ao mesmo tempo:

- `SELECT a.*, b.col` descartando as colunas depois da estrela
- `SELECT DISTINCT i.*` colapsando 3 linhas em 1
- índice `UNIQUE` com nulo fazendo `WHERE col = X` devolver zero e `DELETE`
  apagar zero **com sucesso**

Todos foram achados por **aplicação em produção**, não por teste. A conclusão é
desconfortável e precisa estar escrita: *o corpus cobre o que alguém lembrou de
escrever*. Ele é excelente contra regressão e cego para o que nunca ocorreu a
ninguém.

Este teste ataca exatamente esse ponto: gera consultas por combinação e compara
com as referências reais.

## Como compara

Cada motor contra a **sua** referência:

```
schipmyserver (porta PostgreSQL)  x  PostgreSQL 17 real
schipmyserver (porta MySQL)       x  MariaDB 11 real
```

Isso não é detalhe. As divergências **legítimas** entre PostgreSQL e MySQL —
ordem dos nulos, caixa no `LIKE`, divisão inteira, collation — apareceriam como
defeito num teste que comparasse os dois entre si. Comparando cada um com a sua
própria referência, elas se cancelam.

## Três categorias, não uma

| categoria | significado |
|---|---|
| `DIVERGE` | **linhas diferentes** — dado errado, sempre defeito |
| `ORDEM` | mesmas linhas, ordem diferente — pode ser a collation binária, que é [escolha declarada](DIALETO_POSTGRES.md) |
| `RECUSA` | a referência responde e o motor recusa — lacuna de sintaxe |

Separar importa: misturar collation com dado errado afoga o sinal que mata.

## Determinismo

Tudo sai de uma semente. Uma divergência se reproduz com

```sh
python3 test/fuzzdiff.py --seed 7 --only 106
```

e o relatório agrupa por **causa**, não por caso — dezenas de achados costumam
ser o mesmo defeito repetido, e o que se quer é quantos defeitos distintos há.

## Duas armadilhas que já morderam

1. **Empate no `ORDER BY` com `LIMIT`.** `ORDER BY 1 LIMIT 3` sobre coluna com
   valores repetidos escolhe linhas arbitrárias, e os dois motores podem
   escolher diferente sem nenhum estar errado. O gerador acrescenta `, a.id`
   como desempate sempre. Sem isso, 7 dos achados eram falsos.
2. **Enfeite do cliente.** O cliente `mysql` escreve aviso de SSL e uma linha
   de traços na saída de erro; capturar a primeira linha pegava o enfeite em
   vez da mensagem, e o agrupamento por causa explodia de 8 para 56.

## Uso

```sh
make fuzzcheck                        # 200 casos, semente 1
make fuzzcheck FUZZ_N=1000 FUZZ_SEED=99
```

Precisa das duas referências no ar (`PGREFPORT`, `MYPORT` no Makefile). Sai com
código diferente de zero quando há achado — enquanto houver defeito conhecido,
este alvo fica vermelho de propósito.

## O que já encontrou

Primeira rodada, 500 comparações, corpus em 100%:

| achado | situação |
|---|---|
| `ORDER BY <n>` com `*` na lista (35 de 41 achados) | **corrigido** |
| **condição negada posicionando índice** — `NOT BETWEEN` devolvia 0 de 11 | **corrigido** |
| `NOT LIKE` / `NOT REGEXP` na árvore de expressões | **corrigido** |
| `BETWEEN` na árvore de expressões | **corrigido** |
| junção por vírgula com `OR` no topo: 56 linhas contra 60 | aberto |
| ordem dos nulos no `ORDER BY` sobre `GROUP BY` | aberto |

O segundo é o mais instrutivo: `sql_choose_scan_on` só conferia `is_not` no
`IN`. Nos demais operadores o plano posicionava o índice **pela faixa** e o
filtro negava depois — a varredura visitava exatamente as linhas que a consulta
queria excluir. Nenhum teste do corpus escrevia `NOT BETWEEN` sobre coluna
indexada.

Depois dessas correções, em 290 comparações: recusas de 16 para **2**.

## Segunda rodada: o gerador ganhou subconsultas (2026-08-31)

A lacuna era gritante — o gerador **não emitia subconsulta nenhuma**. Por isso
o defeito mais grave conhecido (subconsulta correlata na mesma tabela nunca
casa nada) foi descoberto por aplicação em produção, não por teste.

Passou a gerar subconsulta nos quatro eixos que fazem diferença — correlata ou
não, mesma tabela ou outra, `EXISTS`/`IN`/escalar, negada ou não — mais
auto-junção e `HAVING` sobre expressão.

**Na primeira rodada de 60 casos, quatro achados novos:**

| achado | tipo |
|---|---|
| `FROM t a JOIN t b ON b.n = a.id` → 60 onde o PostgreSQL dá 21, e `b` lê a mesma linha que `a` | **dado errado** |
| referência correlata dentro de `IN (SELECT …)` não resolve o apelido externo | recusa |
| `IN (SELECT …)` dentro de expressão complexa | recusa |
| ordem dos nulos no `ORDER BY` sobre `GROUP BY` | ordem |

O primeiro tem uma pista forte: **a mesma junção escrita por vírgula devolve
21**, o que mostra que os buffers privados de `sql_self_prepare` funcionam e
que o defeito é específico do caminho do `ON`.

### A lição que se repete

Cada família que entra no gerador acha defeito na primeira rodada. Isso não é
sorte — é a medida de quanto do espaço de consultas ainda não tem teste. As
famílias que ainda faltam: `UPDATE`/`DELETE` com as mesmas formas, `UNION`,
`CASE` aninhado, datas e `NULL` em agregação com `GROUP BY` múltiplo.

## Terceira rodada: dois defeitos a menos, e o relatorio limpo

Corrigidos a partir dos achados da segunda rodada:

| achado | |
|---|---|
| auto-junção com `ON` casando cada linha consigo mesma (60 contra 21) | **corrigido** |
| ordem do nulo no `ORDER BY` sobre `GROUP BY` | **corrigido** |

E uma terceira armadilha do harness foi fechada: com junção, o desempate
`a.id` **não basta** — o empate volta pelo lado de lá. Sem `b.bid` no
`ORDER BY`, os dois motores escolhiam linhas diferentes dentro do mesmo grupo
de empate, e isso aparecia como divergência de dado. Era a última fonte de
falso positivo.

Depois disso, em quatro sementes:

```
semente 909   136 comparacoes  0 com DADO diferente
semente 202   110 comparacoes  0 com DADO diferente
semente 777   117 comparacoes  0 com DADO diferente
semente   5   113 comparacoes  1 com DADO diferente  <- collation
```

O único que resta é `ORDER BY` sobre coluna de texto com `LIMIT`: a ordenação
binária corta em ponto diferente da do PostgreSQL. É a
[divergência declarada](DIALETO_POSTGRES.md), não defeito.

As recusas que sobram são lacunas reais e **barulhentas**: referência
correlata dentro de `IN (SELECT …)`, `IN (SELECT …)` dentro de expressão
complexa, e junção por vírgula cujo `OR` vive na árvore de expressões.

## Quarta rodada: as recusas

| achado | |
|---|---|
| junção por vírgula com `OR` **na árvore** de expressões | **corrigido** |
| `HAVING SUM(n) + 0 <> -1` — aritmética sobre agregado | **corrigido** |
| `IN (SELECT …)` correlacionado | **recusa clara**, apontando `EXISTS` |
| `IN (SELECT …)` dentro de expressão complexa | aberto |

O segundo tinha a mesma forma do primeiro defeito de `BETWEEN`: o analisador
simples é quem permite escolher índice, então ele vem primeiro, e **o que ele
não entende tem de recuar para a árvore**. O `WHERE` fazia isso há tempo; o
`HAVING` não tinha o recuo.

O terceiro não virou correção porque não deve virar meia-correção: `IN (SELECT)`
é resolvido **uma vez, antes da varredura** — por isso nunca sofreu do cursor
compartilhado. Torná-lo correlacionado o faria funcionar com tabela diferente e
**errar em silêncio** com a mesma tabela, herdando o defeito aberto. Uma recusa
que diz o que fazer vale mais que uma resposta que às vezes mente.

### Estado em quatro sementes

```
semente 909   116 comparacoes  0 com DADO diferente  3 recusadas
semente 202   110 comparacoes  0 com DADO diferente  1 recusada
semente 777   117 comparacoes  0 com DADO diferente  2 recusadas
semente   5   113 comparacoes  1 com DADO diferente  4 recusadas   <- collation
```

Recusas: de **16** na primeira rodada para **1–4**. Divergência de dado: de
seis causas distintas para uma, e essa é a collation binária declarada.

## Quinta rodada: o EXISTS que não filtrava nada e mudava o resultado

Com N maior, o gerador alcançou uma forma que ele nunca tinha emitido:

```sql
SELECT a.n, COUNT(a.n) FROM fz_a a JOIN fz_b b ON b.aid = a.id
WHERE EXISTS (SELECT 1 FROM fz_b q WHERE q.aid > 0)
GROUP BY a.n ORDER BY 1;
```

| | contagens |
|---|---|
| sem o `EXISTS` | 14 12 12 15 13 |
| com o `EXISTS` | 10 9 9 11 10 |

**O `EXISTS` é não-correlato e sempre verdadeiro.** Devia ser filtro nenhum, e
apagava 25% das linhas. PostgreSQL 17 e MariaDB 11 concordavam entre si — o
erro era nosso.

### Duas tentativas, e por que a primeira não bastou

A subconsulta avaliada por linha já tinha um resguardo: salvar e devolver a
imagem e a posição da tabela de fora. Mas ele valia **só para a tabela do
`FROM`**. Generalizei para todas as tabelas do plano — e **não mudou nada**.

O motivo é que o laço de junção itera com `Tkey_for`, e a posição dele vive na
**chave/árvore**, não em `rec`/`lastrec`. Salvar a imagem não devolve o cursor.

### O que funcionou já estava no código

`sql_sub_precalcula` resolve **uma vez, antes da varredura**, toda subconsulta
que não cita alias da consulta de fora — e por isso a subconsulta escalar nunca
sofreu deste problema. Ela só não valia para o `EXISTS`.

Quem não depende da linha de fora não precisa rodar por linha; rodando uma vez,
não há cursor para atropelar. O caso **correlato** continua por linha, como
antes — conferido contra o MariaDB em sete formas de `EXISTS`/`NOT EXISTS`.

A lição repete a das rodadas anteriores: **o remédio certo já existia no
código, aplicado a um caso vizinho.** Vale procurar o padrão antes de inventar
um.

## Sexta rodada: o cursor da árvore, não só a imagem

O conserto do `EXISTS` içado (quinta rodada) resolveu o caso não-correlato,
mas uma nova forma no gerador (junção tripla) expôs o mesmo mecanismo por
outro ângulo: subconsulta **correlata**, sobre uma tabela que também é alias
do `JOIN`, corrompendo a posição do laço externo.

```sql
SELECT a.s, AVG(a.d) FROM fz_a a JOIN fz_b b ON b.aid = a.id
 WHERE a.n <= 30 AND EXISTS (SELECT 1 FROM fz_a q WHERE q.id = a.id)
 GROUP BY a.s;
```

Caía de 46 linhas para 2. Não dava para içar (é correlato de verdade), então
o problema tinha de ser resolvido no próprio laço.

**A imagem (`rec`/`lastrec`) não é a posição.** `Tkey_for` itera com
`Tkey_nextrec`, que guarda o lugar em seis campos do `Tflat` mais o cursor
dentro do `libschiptree`. Generalizar o salva/restaura de imagem para todas as
tabelas do plano (não só o `FROM`) não mudou nada — a prova de que a posição
vive em outro lugar.

**Reancorar pela chave parecia a saída barata, e trava.** Com duplicatas,
`Tschiptree_start` volta ao início do grupo: a consulta de teste ficou presa
até o timeout, repetindo as mesmas linhas para sempre. Medido, não deduzido.

**O que funcionou:** um instantâneo real do cursor da árvore
(`Tschiptree_cursor_save`/`restore`, novo em `libschiptree`) — pilha do
cursor mais `lastkey` com o sufixo de recid, que é o que faltava para voltar
dentro de um grupo de duplicatas.

Verificado: a consulta acima volta a bater com a referência. Diferencial em
três sementes (909, 202, 777), 627 comparações no total: **zero divergências
de dado**. O que resta são recusas barulhentas e a collation binária
declarada cortando o `LIMIT` em ponto diferente — mesma linha, ordem
diferente, classe já aceita.

**O que isto NÃO fechou, e por que é outro defeito.** Comparando
`q.id=a.id` (trivialmente sempre-verdadeiro, insensível a qualquer bug) contra
`q.n=a.n` (sensível a NULL), sobrou um segundo defeito: o **valor** lido
durante a varredura interna é o da linha errada, não a posição. `a` (plano de
fora) e `q` (plano de dentro) resolvem para o mesmo `Tfile`/`Tvar` — não há
cópia entre plano externo e subconsulta. Continua aberto; exige cursor próprio
por tabela.

## Sétima rodada: a cópia privada, e o que ela revelou

Duas correções, e a segunda só apareceu porque a primeira foi verificada a
sério.

### A subconsulta correlata na mesma tabela

Estava aberta desde antes. A subconsulta recebia o **mesmo `Tfile`** do laço de
fora: os `Tvar` são os mesmos objetos e leem de `f->rec`, então a coluna
correlacionada passava a ler a linha **de dentro**. O sintoma trocava de forma
conforme as colunas — e por isso as duas metades pareciam defeitos diferentes:

| forma | efeito |
|---|---|
| `p.id = x.pai` (colunas diferentes) | quase nunca casa → `EXISTS` = 0 |
| `q.n = a.n` (a mesma coluna) | compara memória consigo mesma → sempre casa |

A saída foi dar à subconsulta uma **cópia privada** da tabela. Funciona onde o
clone de chaves falhou em `sql_self_prepare` por um motivo de ordem: lá o plano
já estava montado e guardava `Tkey*` do vetor original; aqui a cópia nasce
**antes** de o plano de dentro ser resolvido.

Custo medido: `EXISTS` correlato sobre 2.000 linhas, **328 ms contra 332 ms**.
O clone não custa nada perto do plano que a subconsulta já montava por linha.

### O que a verificação revelou: NULL casava com NULL em junção

Ao conferir as formas contra o MariaDB, sobrou uma: auto-junção contando 562
contra 542. Isolando, o defeito **não era de auto-junção**:

| | resultado |
|---|---|
| duas tabelas, **com** índice na coluna | 5 ✓ |
| duas tabelas, **sem** índice | **9** ✗ |

A junção comparava `Tvar_compare` byte a byte, sem semântica de nulo — dois
campos nulos saíam iguais, e a junção virava produto entre as linhas nulas. Só
aparecia **sem índice usável**, porque com índice a sonda nem chega a comparar
essas linhas; e quem expôs foi a auto-junção, cujo alias clonado perde o índice.

**Duas técnicas que valeram mais que a contagem:**

- **O filtro que não filtra.** `WHERE a.id > 0` é sempre verdadeiro e não pode
  mudar resultado. Mudava — de 562 para 766. Quando um filtro inerte altera a
  resposta, o defeito está no plano.
- **Agrupar em vez de contar.** O `GROUP BY` emitia um grupo `NULL` fantasma
  com 144 linhas, que não existe em nenhuma referência. A contagem total
  escondia; o agrupamento apontava o dedo.

### Resultado, e uma armadilha do próprio teste

| semente | comparações | dado diferente |
|---|---|---|
| 909 | 211 | **0** |
| 202 | 207 | 2 → **collation, provado** |
| 777 | 209 | **0** |

O caso da semente 202 merece nota, porque **o classificador do teste erra para
o lado barulhento** e isso vai se repetir. A consulta ordena por uma coluna de
texto e tem `LIMIT 11`. Com a collation binária declarada, `Delta19` vem antes
de `alfa16` (maiúscula tem código menor); com a collation linguística das
referências, o contrário. A **11ª linha** muda — e como o classificador separa
`ORDEM` de `DIVERGE` comparando os CONJUNTOS de linhas, um corte diferente vira
`DIVERGE`, não `ORDEM`.

Não aceite por semelhança: **prove**. Refazendo a mesma consulta sem o corte e
ordenando por uma coluna sem ambiguidade:

```
COUNT(*) sem LIMIT        schip 48   refer 48
11 primeiros por a.id     1 2 3 4 5 6 7 8 9 10 12  (idênticos)
```

O filtro está certo; só a ordem do texto difere. `ORDER BY` de texto + `LIMIT`
sempre vai aparecer como `DIVERGE` — vale conferir assim antes de caçar.


## Oitava rodada: o índice que ficou 93x mais rápido, e a linha que ele duplica — CORRIGIDA

Esta rodada não nasceu do diferencial — nasceu de investigar **por que** a
correção do `NULL` em junção só aparecia sem índice. `sql_find_key` casa a
chave por **identidade de ponteiro** (`flat->pkeys[i].v==v`). Um alias
clonado (auto-junção, ou tabela repetida numa subconsulta) tem `Tvar` que são
**outros objetos** — mesma coluna, ponteiro diferente. A comparação nunca
casava, e a junção caía em varredura completa.

Medido, junção tripla com uma tabela repetida (nenhum lado é o `FROM`, então a
troca de `sql_join_swap` que mascara isto em duas tabelas não se aplica):

```
2.000 linhas   205 ms
4.000 linhas   644 ms   (3,1x)
8.000 linhas 2.519 ms   (3,9x)
```
Marca de custo quadrático — O(n·m), a varredura completa por linha externa.

**A correção óbvia — trocar para `fieldpos`** (campo de topo do `Tvar`,
estável entre clone e original) — deu **8.000 linhas em 27 ms**. 93x.

### Por que não foi commitada

Ativar o índice para os clones expõe que **as chaves nunca são clonadas**:
dois níveis de junção aninhados sondando a mesma coluna resolvem para o
**mesmo `Tschiptree`**, um handle, um cursor só. Resultado: linha **duplicada**
(não perdida — repetida), numa chave `PRIMARY KEY` que não deveria admitir
duplicata nenhuma.

O que torna isto perigoso para qualquer suíte pequena: **é sensível à
estrutura da árvore, não à escala.** N=20 e N=30 corretos; N=40 a N=8000
sempre errado; N=60, correto de novo. Não é "acima de X sempre falha" — uma
suíte de teste pequena passa, produção com outro volume não.

Duas tentativas de reparo — o mesmo instantâneo de cursor que fechou a
subconsulta correlata (sétima rodada, acima), e depois estendido para os
buffers de chave (`k->data`/`k->old`, também compartilhados) — **nenhuma
resolveu.** Revertido.

### A armadilha que atrasou o diagnóstico

Um teste manual pareceu "mudar sozinho" ao repetir a mesma consulta, e depois
pareceu mudar só porque a PORTA do servidor de teste mudou. As duas coisas
apontavam para condição de corrida — e eram, na verdade, **17 processos de
teste órfãos** de investigações anteriores, competindo pela mesma porta. O
cliente MySQL conecta em quem estiver escutando; um resultado que muda sem
mudança de código é sinal de processo, não de lógica. `pgrep -cf
"schipmyserverd -w"` antes de qualquer medição que importe uma conclusão —
ver a memória de armadilhas de medição.

### Estado: fechado (0.3.64)

A rota estrutural apontada aqui — handle `Tschiptree` próprio por chave
clonada, em vez de compartilhado pelo catálogo — foi implementada e
verificada. `Tschiptree_reopen` (novo em `libschiptree`) abre um segundo
descritor sobre o mesmo arquivo via `/proc/self/fd/<original>`; cursor,
buffers de chave e descritor passam a ser por handle, o mmap continua
compartilhado pelo kernel.

Os oito tamanhos que reproduziam a duplicata (20 a 8000) dão a contagem exata
contra MariaDB e PostgreSQL reais. Desempenho preservado: **39 ms em
N=8000** contra 2.519 ms na linha de base — 65x mais rápido e correto, contra
os 27 ms do `fieldpos` sozinho, que só era mais rápido porque estava errado.

A implementação começou como um prompt autocontido
(`docs/PROMPT_INDICE_COMPARTILHADO.md`) entregue a outro modelo, que iniciou o
trabalho e não terminou por limite de crédito. A revisão confirmou a
implementação correta — trava, limpeza em erro parcial e vazamento de
descritor todos verificados — e só faltou rodar a verificação completa e
commitar.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

