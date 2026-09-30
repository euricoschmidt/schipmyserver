<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Arquivos, Indices e Delete

## Flat-file com `mmap`

O arquivo de dados e mapeado em memoria por `Tschiptree_map_init`. A leitura e
escrita de registros usa copia direta para a area mapeada:

- `Tflat_rdrec` le um registro pelo numero logico.
- `Tflat_wrrec` grava um registro pelo numero logico.
- `Tflat_readrec` valida se o registro existe e nao esta deletado.
- `Tflat_writerec` grava novo registro ou atualiza um existente.

O endereco do registro `k` e:

```c
f->offset + (((off_t)k - 1) * f->recsize)
```

## Crescimento automatico

Quando uma gravacao precisa de mais espaco, `Tschiptree_map_setmem` calcula o
novo tamanho, estende o arquivo e remapeia com `mremap`. O crescimento acontece
por blocos, reduzindo o custo de realocar em toda insercao.

O bloco NAO e' fixo: e' `Tschiptree_mmap_min_size * (recsize + sizeof(Trec))`
-- 512 vezes o tamanho do no' mais 8 bytes --, entao cresce com o registro do
indice, na casa de dezenas de KB, nao de MB. (Este paragrafo ja' disse
`Tschiptree_mmap_min_size * Tschiptree_chunk_size` = 4096 x 8192 = **32 MB**:
`Tschiptree_chunk_size` nao existe, e `Tschiptree_mmap_min_size` e' 512, nao
4096.) A extensao usa `fallocate`, que **reserva** os blocos -- os
arquivos NAO sao esparsos (a troca foi deliberada: fecha uma janela de
ENOSPC/SIGBUS que arquivo esparso tem). O `ftruncate` sobrou apenas como
alternativa para o sistema de arquivos raro sem `fallocate`, e para a reducao
deliberada descrita adiante.

### Os dois tamanhos de um banco

A consequencia pratica precisa ficar dita, porque medir o numero errado leva a
conclusao oposta:

| | o que e' | quando importa |
|---|---|---|
| **Em operacao** | multiplo de 32 MB por arquivo, blocos reservados | capacidade da maquina enquanto o processo roda |
| **Em repouso** | o tamanho dos dados, apos o `Tdb_close` do ultimo handle | backup, copia, base parada |

Medido num banco de duas tabelas com 20.000 registros: **192 MB em operacao,
4,3 MB em repouso**. Um `du` feito com o processo vivo sugere que a SchipDB
gasta muito mais disco que um SGBD convencional; o mesmo `du` apos o fechamento
mostra que gasta menos.

**Cuidado com quem nao fecha.** Quem devolve o espaco e' o `Tdb_close`. Um
processo derrubado por sinal -- ou um servidor que trate `SIGTERM` sem fechar o
banco -- deixa os arquivos no tamanho de operacao indefinidamente. O espaco nao
se perde: basta qualquer processo abrir e fechar o banco depois.

`Tschiptree_map_trim()` faz a mesma devolucao **sem fechar**, quando o handle e'
o unico aberto (se houver outro, o lock exclusivo e' negado e nada e' tocado --
seguro de rodar em banco vivo).

## Tamanho minimo de registro

`Tdb_openfile` completa com padding registros cujo tamanho util e menor que
`sizeof(Trec) * 2` (16 bytes). O motivo e proteger o layout usado por
delete/lista livre:

```text
registro[0] = bit alto 1 (deletado) | next
registro[1] = prev da lista de deletados
```

O `next` e obtido com `registro[0] & 0x7fffffffffffffff`; isso preserva o
marcador de exclusao sem reservar uma terceira célula.

## Indices

Campos com flag `Ix` recebem um `Tkey`, aberto como arquivo `.idx`. A SchipDB
utiliza como motor de indexação a **`libschiptree`** (Radix-4 Trie de alto desempenho
sobre memória compartilhada `mmap`).

A árvore opera com nós ultracompactos e suporte a dois modelos de largura:
1. **`schip32` (Padrão):** Nós de 16 bytes, ponteiros e recids de 32 bits.
   Capacidade de até 2 bilhões de nós/registros por índice. Economiza ~50% de
   memória e espaço em disco em relação ao modelo de 64 bits.
2. **`schip64`:** Nós de 32 bytes, ponteiros e recids de 64 bits.
   Suporte a índices gigantescos sem restrição prática de cardinalidade.

Cada `Tkey` guarda:

- campo indexado (`Tvar *v`);
- ponteiro para flat (`Tflat *f`);
- tamanho da chave;
- offset da chave dentro do registro;
- ponteiros para chave atual e antiga;
- instância da árvore (`Tschiptree *e`).

Com `Dp` o `recid` entra na chave como sufixo. Índices novos são criados por
default com o formato compacto de 32 bits (**`schip32`**):
cada nó ocupa 16 bytes e o sufixo de duplicata ocupa 4 bytes (`uint32_t`).

### Escolha de Capacidade (32-bit vs 64-bit)

- **Padrão:** Se nada for informado, o modelo assumido é `schip32`.
- **No nível da tabela (Herança):**
  - MySQL: `CREATE TABLE ... DEFAULT_INDEX = schip64` (ou `schip32`)
  - PostgreSQL: `CREATE TABLE ... WITH (default_index = 'schip64')`
  - A tabela grava a preferência em `t.type` (`I8` / `0x8000`),
    que é herdada automaticamente pela chave primária, chaves UNIQUE e índices secundários.
- **Em índices individuais:**
  - `CREATE TABLE ... (..., INDEX idx (col) USING schip64)`
  - `CREATE INDEX idx ON tab (col) USING schip64`
- **No dataset C (`dbschip-admin -o dataset`):**
  - Tabelas e campos configurados como 64 bits emitem a flag `I8` (`Flat|Nullmap|I8` ou `Ix|I8`).

### Autodetecção Física e Compatibilidade

Ao abrir um arquivo `.idx` existente, o cabeçalho físico (`recsize`: 16 para 32-bit,
32 para 64-bit) é detectado automaticamente. Índices de 32 e 64 bits coexistem
na mesma tabela ou no mesmo banco de dados sem conversão prévia.

### Chave composta

Campos `Ix` que compartilham o mesmo grupo `Icg(n)` formam UMA chave, a
concatenação dos campos na ordem de `Icp`. Uma só entrada de índice, um só
sufixo de `recid` quando há `Dp`. Um campo pertence a uma chave; `Ixs` devolve
a ele também o índice de coluna única, e esse aceita duplicatas por definição.

O `dup` do grupo sai do flag do PRIMEIRO campo: `Dp` sobrando ali torna a chave
inteira duplicável.

## Callback de Recuperação de Chave

A `libschiptree` não duplica a chave completa dentro da estrutura dos nós de índice;
ela usa uma função de callback para ler a chave do registro correspondente no
arquivo de dados (`flat`) sob demanda. O callback calcula o endereço do campo no
registro e copia a chave.

Isso mantém o índice extremamente compacto na memória e em disco, ligado
diretamente ao arquivo de dados.

## Navegacao

### Flat

```c
Tkey_for(f, Tflat_flg_flat, NULL, Tflat_flg_next) {
    /* percorre registros por numero fisico/logico */
}
```

### Chave primaria

```c
Tkey_for(f, Tflat_flg_pkey, NULL, Tflat_flg_next) {
    /* percorre pela chave primaria */
}
```

### Reverso

```c
Tkey_for(f, Tflat_flg_pkey, NULL, Tflat_flg_prev) {
    /* ordem reversa */
}
```

### A partir de uma chave

```c
Tkey_for(f, key, valor, Tflat_flg_next) {
    /* inicia em valor ou na proxima chave compativel */
}
```

## Delete e lista de livres

Ao deletar:

1. `Tdb_delete` le o registro.
2. Remove indices com `Tflat_deleteindex`.
3. Remove/desliga links.
4. `Tflat_delete` codifica `marca+next` e `prev` na free-list compacta do flat.
5. O registro entra na lista duplamente encadeada de livres.

Na proxima insercao:

1. `Tflat_writerec(..., Tflat_flg_newrec)` remove a cabeça da free-list compacta.
2. Se houver livre, reutiliza aquele registro.
3. Se nao houver, incrementa `h->count`.

### O restore usa isto de proposito

Restaurando um backup binario, os saltos na numeracao da origem (linhas que
foram apagadas) viram registros-tampao criados com `Tflat_writerec` e
entregues a' free-list com `Tflat_delete` -- assim o `recid` de cada linha e'
preservado e o slot vago continua reaproveitavel.

Duas sutilezas que a implementacao aprendeu na pratica: o tampao NAO passa por
`Tdb_write` (nao pode entrar em indice nenhum, dois tampoes colidiriam numa
chave unica), e a entrega a' free-list so' acontece no FIM da tabela -- apagando
na hora, a insercao seguinte reaproveitaria o buraco e a linha cairia no
`recid` errado. Ver [BACKUP.md](9dc9c8a1-BACKUP.md).

## Reducao do final do arquivo

Depois de deletar, a rotina de trim do flat tenta reduzir `h->count`
enquanto o ultimo registro logico estiver na lista de deletados e a lista estiver
integra. Isso evita manter crescimento logico desnecessario quando os ultimos
registros foram removidos.

No fechamento do mapa, se o processo e o ultimo usuario, `Tschiptree_map_close` faz
`ftruncate` para:

```text
offset + count * recsize
```

## Reindexacao

`Tflat_reindex` limpa todos os indices da tabela e percorre os registros ativos,
inserindo novamente cada chave. E util para manutencao, recuperacao e validacao.

## Atualizacao seletiva de indice

Em `Tdb_rewrite`, as chaves antigas e atuais sao comparadas. `Tflat_deleteindex`
e `Tflat_writeindex` recebem flag para atualizar somente indices cujo valor
mudou, reduzindo custo de reescritas comuns.

---

### Propriedade Intelectual e Contato

**libschip** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

