> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Parecer de desempenho — libschip, libschiptree e schipmyserver

> **Entregue na 0.5.7** (23/09/2026). As versões `0.5.6~auditN` citadas
> abaixo foram builds de trabalho e nunca foram liberadas; tudo o que elas
> carregavam está no pacote `schipmyserver_0.5.7_amd64.deb`. Ver
> [atualizacao-0.5.7.md](atualizacao-0.5.7.md).

Data: 22/09/2026. Base: 0.5.5 instalada no `root@subspace`.
Todas as medições deste documento foram feitas **no `subspace`** (Intel i7-9700,
8 CPUs, kernel 6.12.107+deb13-amd64), com o servidor real e as bases reais.
Cada versão testada foi empacotada aqui e instalada lá por `.deb`, nunca por
cópia de binário solto.

## Resumo

A suspeita estava certa, mas a causa não era onde se procurava. Não é a árvore,
não é mutex, não é a lógica de FK. São **quatro desperdícios no caminho quente**,
todos removíveis sem mudar arquitetura. Os quatro foram corrigidos, medidos e
validados contra as aplicações reais:

| Cenário (CPU do worker por consulta) | 0.5.5 | corrigido | ganho |
|---|---:|---:|---:|
| SELECT por PK, até 8 formas de consulta | 18,0 µs | 18,0 µs | — |
| SELECT por PK, **9 ou mais formas** | 202,5 µs | 24,5 µs | **8,3×** |
| 2.000 linhas × 4 colunas | 2.000 µs | 1.033 µs | **1,9×** |
| 10.000 linhas × 4 colunas | 9.500 µs | 4.417 µs | **2,2×** |
| 10.000 linhas, só inteiros | 6.333 µs | 1.417 µs | **4,5×** |

Em vazão, o caso de "9 ou mais formas" — que é **todo aplicativo real** — passou
de 3.886 para 18.488 QPS: **4,8×**.

O ganho não aparece em `sysbench oltp_point_select` porque esse teste repete
uma única forma de consulta e vive do lado bom do problema. Foi exatamente por
isso que ele não apareceu nas auditorias anteriores.

---

## 1. O achado principal: o precipício das 9 formas de consulta

### A medição

Mesma consulta, mesmo trabalho, mesma linha devolvida; só varia **quantas
formas textuais distintas** a conexão usa:

| formas distintas | QPS (0.5.5) | µs CPU/consulta |
|---:|---:|---:|
| 1 | 21.656 | 18,5 |
| 4 | 21.469 | 18,5 |
| 8 | 21.513 | 18,0 |
| **9** | **3.760** | **202,5** |
| 16 | 3.840 | 196,0 |
| 64 | 3.886 | 194,0 |

Um degrau de **11× no custo de CPU** entre 8 e 9 formas. Não é degradação
gradual: é um penhasco.

### A causa

`SQL_PLAN_CACHE` vale **8**. Acima disso, toda consulta é um *miss*, e o miss
paga duas coisas absurdas:

**(a) `Tsql_plan` tem 3.127.088 bytes — 3,1 MB.** O comentário em `dbsql.h`
ainda diz "chegou a 201 KB"; a struct cresceu 15× desde que aquilo foi escrito.
Ela é alocada por instrução e, no armazenamento em cache, era **copiada
inteira**:

```c
copy = malloc(sizeof(*copy));
memcpy(copy, p, sizeof(*copy));   /* 3,1 MB */
```

Medido no subspace: **84,6 µs por `memcpy`**. E essa cópia era **puro
vestígio** — o plano já vem de `malloc()` em `sql_exec_cb_len_impl()`, e o
chamador descartava o original logo em seguida. A cópia só fazia sentido quando
o plano nascia na pilha, como o comentário da struct ainda descreve.

**(b) `SQL_PLAN_ZERA` valia 392.488 bytes**, zerados a cada instrução — 6,8 µs
no subspace. A marca "a partir daqui nada é zerado" existe desde que o `memset`
da struct inteira custava 21% da CPU, mas dois vetores grandes ficaram **do lado
errado** dela:

| vetor | bytes | precisa ser zerado? |
|---|---:|---|
| `jt[].using_fields` (16 × 192 × 65) | 208.128 | não — `nusing` limita a leitura |
| `dupcols[192]` | 150.528 | não — `sql_col_reset()` já zera cada slot |
| todo o resto | 33.832 | sim |

96% daquele `memset` era para `USING` de JOIN e `ON DUPLICATE KEY UPDATE`,
recursos que quase nenhuma consulta usa.

### A correção

1. O cache **adota** o plano em vez de copiá-lo (`sql_plan_cache_store` ganhou
   um `*adotado` para transferir a posse; sem isso o `sql_plan_free()` do fim
   liberaria o plano que passou a viver no cache).
2. `jt[]` e `dupcols[]` foram para depois da marca; `sql_parse_join()` passou a
   zerar o slot que usa. `SQL_PLAN_ZERA`: **392.488 → 33.832 bytes**.

Resultado, no mesmo teste:

| formas | antes | depois |
|---:|---:|---:|
| 8 | 18,0 µs | 18,5 µs |
| 9 | 202,5 µs | **25,5 µs** |
| 64 | 194,0 µs | **25,5 µs** |

O precipício de 11× virou um degrau de 1,4×.

---

## 2. O segundo achado: todo inteiro era formatado como ponto flutuante

Perfilando um resultado de 10.000 linhas (colunas `INT`, `INT`, `CHAR(120)`,
`CHAR(60)` — **nenhuma de ponto flutuante**):

```
19,27%  __mpn_divrem              <- divisão multiprecisão da glibc
16,71%  sql_emit_row
 9,42%  __printf_fp_buffer_1
 6,59%  __printf_buffer
 4,88%  hack_digit
```

Cerca de **40% do CPU do worker em formatação de ponto flutuante**, numa
consulta sem um único valor de ponto flutuante.

A causa está no fim de `Tvar_val()` em `dbvar.c`, que é o formatador de
**todos** os tipos inteiros (`TINYINT`/`SMALLINT`/`INT`/`BIGINT`/`rec`/`DECIMAL`
— veja a tabela `Types[]`):

```c
} else {
    Tfloatl div = exp10l(v->f.dec);
    ret = snprintf(buf, v->inputsize + 1, "%*.*Lf", ret,
                   v->f.dec, Tvar_toval(v, matpos, flg) / div);
}
```

Para um `INT` com `dec == 0` isso chama `exp10l(0)`, converte para `long double`
de 80 bits, divide por 1,0 e manda para o formatador de ponto flutuante da
glibc. Por valor. Por linha.

### A correção, em duas etapas

**Etapa 1** — `dec == 0` imprime como inteiro (`%*lld`). O ponto flutuante
sumiu do perfil. CPU de 10.000 linhas só com inteiros: 6.333 → 2.333 µs.

**Etapa 2** — o que restou era a própria maquinaria do `snprintf`
(`__printf_buffer` + `__vsnprintf_internal` + `__strchrnul` ≈ 22% do perfil).
Substituída por `tvar_itoa()`, escritor direto que cobre os dois caminhos
(`%*lld` e `%*llu`). CPU: 2.333 → **1.500 µs**.

`tvar_itoa()` foi verificada contra `snprintf` em **4.004.248 casos** — texto,
truncamento e valor de retorno — incluindo os extremos de 64 bits com e sem
sinal e todo `cap`/`width` de 0 a 24. **Zero divergências.** O caminho decimal
com casas (`dec > 0`) continua intacto, pelo formatador antigo.

---

## 3. O que investiguei e **não** era o problema

Vale registrar, porque cada um desses já foi suspeito antes:

- **`libschiptree`.** `Tschiptree_find_raw` fica em 0,69% do perfil. A leitura
  da árvore mmap não passa por mutex e não é o gargalo. O código está enxuto.
- **Contenção de mutex.** `pthread_mutex_lock`/`unlock` somam ~0,52%, e só nos
  caminhos de mutação.
- **`Tdb_fkeys_refresh` / a lista encadeada de FK.** Hoje é só uma comparação
  de geração. O custo medido é irrelevante. A FK **não** é a origem da queda.
- **Prepared statements.** A/B com `--db-ps-mode=auto` vs `disable` fica dentro
  do ruído.
- **`Tbuf_write`.** Aqui houve um erro de leitura meu que corrijo: em
  microbenchmark, o crescimento linear (`salto` de 64/256 bytes) somado ao
  `memset` do incremento custava 1,08 ms para montar 4 MB, contra 0,16 ms
  crescendo geometricamente sem zerar — 6,75×. **Mas no servidor real não deu
  ganho mensurável** (28,9 → 28,8 ms), porque `c->net` é esvaziado por
  `My_net_max` e a capacidade estabiliza depois do aquecimento. A correção foi
  mantida (remove trabalho inútil e ajuda caminhos sem batching, como COPY e
  JSON), mas **não é responsável por nenhum dos ganhos relatados acima**.

---

## 4. O que ainda está aberto, por ordem de retorno

### 4.1 `Tsql_plan` continua com 3,1 MB — e isso trava o cache em 8 entradas

Com a cópia removida, o tamanho deixou de custar tempo, mas ainda custa
**espaço**: 8 entradas × 3,1 MB = 25 MB de plano por worker, × 8 workers.
É o que impede simplesmente aumentar `SQL_PLAN_CACHE`, que é a correção real do
precipício da seção 1.

Onde está o peso:

| campo | bytes | por quê |
|---|---:|---|
| `where[32]` + `having[32]` | 1.622.528 | `Tsql_where` = 25.352 B cada |
| └ `native_in[SQL_MAX_VALS][16]` | 16.384/`where` | lista `IN` nativa, sempre reservada |
| └ `value[8192]` | 8.192/`where` | valor cru / lista `IN` |
| `nos[1024]` | 548.864 | pool de expressões |
| `vals[1024][256]` | 262.144 | literais |

`native_in` é o alvo óbvio: 16 KB por termo de `WHERE`, 64 termos na struct,
para um recurso (`IN` com comparação nativa) que a maioria das consultas não
usa. Trocá-lo por ponteiro alocado sob demanda derruba `Tsql_where` para ~9 KB e
o plano para ~2,1 MB. Feito isso, `SQL_PLAN_CACHE` pode subir para 64 ou 128 e o
degrau restante de 1,4× desaparece.

### 4.2 O cache só reconhece duas formas de consulta

`sql_plan_text_cacheable()` recusa qualquer SQL que contenha **um dígito ou uma
aspa**. Sobra o template numérico, que exige **exatamente um** literal inteiro
(`sql_plan_where_uint` devolve `False` no segundo). Consequências práticas:

- `... WHERE id=5 LIMIT 10` → dois números → não entra no cache.
- `... WHERE nome='x'` → aspa → não entra.
- qualquer `JOIN`, `IN (...)`, data ou `DECIMAL` → não entra.

Ou seja: mesmo com o cache maior, o tráfego real continuaria em grande parte
fora dele. Generalizar o template para **N literais** (normalizar o texto
trocando cada literal por um marcador e ligar os valores no hit, como já se faz
com um) é a mudança de maior alcance que sobrou.

### 4.3 ~~`-fno-semantic-interposition`~~ — **RECOMENDACAO RETIRADA**

Eu havia recomendado `-fno-semantic-interposition` e
`-Wl,-Bsymbolic-functions` como "a melhoria de maior relacao ganho/risco, sem
alterar uma linha de C". **Estava errado, e o erro seria grave.** Fica o
registro de por que.

`libschip.so` inclui `dbsql_stub.c`, que define **stubs FRACOS** (`__attribute__
((weak))`) de 34 rotinas do motor SQL. A biblioteca e' construida sem o motor
(340 KB em vez de 615 KB), e quem consome SQL -- `schipmyserverd`, `ereisma`,
`argus`, `dbschip-admin` -- linka `libschipsql.a` **estatica**, cujas
implementacoes reais se sobrepoem aos stubs em tempo de execucao. Isso e'
interposicao de simbolo **intencional e essencial**, nao um acidente.

As duas flags existem exatamente para desligar essa interposicao. Experimento
controlado (uma `.so` com stub fraco, um executavel com a implementacao real):

| flags | a `.so` chamou |
|---|---|
| `-fPIC` (como hoje) | motor real ✅ |
| `-flto` (como hoje) | motor real ✅ |
| `-fno-semantic-interposition` **sem** LTO | motor real ✅ |
| `-fno-semantic-interposition` **+ `-flto`** | **o stub** ❌ |
| `-Wl,-Bsymbolic-functions` | **o stub** ❌ |

O projeto ja' usa LTO por padrao (`LTO ?= 1`), entao seria a quarta linha.

O estrago seria silencioso e grande -- sao 34 stubs com mais de 400 chamadas
partindo de dentro da propria `.so`:

| stub | chamadas internas | o que pararia |
|---|---:|---|
| `Tsql_lex_next` | 191 | lexer inteiro |
| `Tsql_free` | 50 | liberacao de resultado |
| `Tsql_exec_cb_len` | 26 | SQL disparado de dentro da lib |
| `Tsql_check_validate` | 4 | **CHECK constraints deixariam de validar** |
| `Tsql_trigger_*`, `Tsql_routine_*` | ~45 | gatilhos e rotinas armazenadas |

Nada disso daria erro de compilacao nem de link: as funcoes passariam a
devolver `NULL`/`0` em silencio. **Nao aplicar.**

Se um dia valer a pena perseguir as 262 auto-chamadas por PLT, o caminho
seguro nao e' uma flag global: e' converter os pontos de stub fraco em
ponteiros de funcao registrados -- padrao que este codigo ja' usa em
`Tsql_uvar_hook`, `Tsql_lastid_hook` e `Tsql_access_set`.

**Continua valendo** a sugestao de **PGO**, que nao tem essa interacao: para um
motor SQL o ganho tipico e' de 10% a 20%.

### 4.4 `sql_emit_row` é 29,7% do perfil que sobrou

Depois das correções, a emissão de linha é o maior item isolado. Vale um exame
dedicado. Dois pontos já visíveis:

- `r->cbval = malloc(ncols * SQL_MAX_CBVAL)` — com `SQL_MAX_CBVAL` em 32.768,
  são 32 KB **por coluna** alocados por consulta, quase todos nunca tocados.
- O motor formata **todo** valor para texto, e `Srv_sqlrow` faz `strlen()` em
  seguida. No protocolo binário o valor é reconvertido do texto. `tvar_itoa()`
  já devolve o comprimento; propagá-lo até o protocolo elimina o `strlen` por
  valor (3,23% do perfil).

### 4.5 Itens menores, todos confirmados no código

- **`sql_fieldbyname_all()`** é varredura linear com `strcasecmp` sobre todas as
  colunas da tabela, chamada por coluna na resolução. Em tabela larga (Zabbix,
  Observium) isso é O(colunas × colunas_do_SELECT) por consulta. Um índice de
  nomes por `Tfile`, invalidado pela geração do schema, resolve.
- **Quatro vetores de 32 KB na pilha** (`Tchar val[SQL_MAX_CBVAL]` em
  `dbsql.c`, linhas 11313, 11349, 11370, 12443). Já derrubaram worker uma vez
  quando `SQL_MAX_CBVAL` subiu de 2049 para 32768.
- **`realloc(x, (n+1) * sizeof)`** — padrão O(n²) — em `dbschip.c:4159`, `:4162`,
  `:4214` e `dbwin.c:1028`. Todos em caminho frio (reconstrução de FK, matriz de
  relatório), mas é o padrão que vale corrigir antes de alguém levá-lo para um
  caminho quente.

---

## 5. Sobre reduzir código e tirar rotinas duplicadas

Rodei detecção de clones (blocos normalizados de 8, 10 e 12 linhas) sobre
`schipmyserver/src/*.c` e `lib/libschip/src/*.c`. **Praticamente não há
copy-paste**: o maior clone em todo o servidor são 3 ocorrências de uma única
linha em `tdswire.c`, e em `libschip` são 3 de uma condição de charset em
`dbsql.c`. Isso é um bom sinal e eu não recomendaria caçar mais nesse nível.

A redundância que existe é **estrutural**, não textual, e está na camada de
metadados. O mesmo catálogo é percorrido por três módulos:

| assunto | MySQL | PostgreSQL | MSSQL |
|---|---|---|---|
| colunas | `My_is_columns` (141 l.) | `Pg_lista_colunas` (71) | `Tds_sys_columns` (101) |
| tabelas | `My_is_tables` (68) | `Pg_lista_tabelas` | `Tds_sys_tables`, `Tds_is_tables` |
| índices | `My_show_index` | `Pg_indexes` | `Tds_sys_indexes` |
| bancos | `My_show_databases` | `Pg_lista_bancos` | `Tds_sys_databases` |

O caminho é o mesmo que `srvwire.c` já provou funcionar com `Srv_coltype`: um
enumerador neutro do catálogo, e cada protocolo só projeta os nomes e tipos de
coluna que o seu cliente espera. São algumas centenas de linhas a menos e, mais
importante, um lugar só para corrigir quando aparecer o próximo defeito de
metadado — que é como os três já divergiram antes.

**Não** vale unificar os mapeamentos de tipo (`My_sqltype`, `Pg_tipo_nome`):
eles produzem nomes de tipo de dialetos diferentes e a divergência ali é
proposital.

---

## 6. Validação

Suítes, todas na linha de base conhecida (comparadas contra a base reconstruída
sem as correções, compilada e rodada para confirmar):

| suíte | resultado |
|---|---|
| `sqlcheck` | 823 verificações, 0 falhas |
| `dmlcheck` | 118 verificações, 0 falhas |
| `joinncheck` | 27 verificações, 0 falhas |
| `dialetocheck` | ok |
| `metacheck` | ok |
| `dumpcheck` | ok |
| `observiumquerycheck` | 174 ok, 2 falhas **conhecidas** |
| `transcheck` | 43 verificações, 0 falhas |
| `tbufcheck` (nova) | 24 verificações, 0 falhas |
| `pgcheck` | 333 verificações, 1 falha **pré-existente** |
| `scramcheck` | todas passam (teste defasado corrigido, seção 9) |

A falha do `pgcheck` ("ROLLBACK remove tabela criada no slot livre") foi
confirmada como pré-existente: reconstruí a versão sem as correções, compilei e
rodei — **mesma falha, mesmo 333/1**.

Aplicações reais no `subspace`, depois do deploy final:

- Zabbix sobre o protocolo PostgreSQL: **gravando em tempo real**
  (`history_uint` passou de 302 para 325 linhas em 20 s, com
  `max(clock) = now()`), 423 hosts, zero erro depois da reconexão.
- Bases MySQL respondendo com contagens e valores corretos: `zabbix` (207
  tabelas, 412 hosts, 18.742 itens, `LEFT JOIN`+`GROUP BY` ok), `redcap` (265),
  `glpi` (442), `wordpress` (12), `phplist` (40).
- Zero `SIGSEGV`/abort no journal do serviço.

Os erros `PGRES_FATAL_ERROR: SSL connection has been closed unexpectedly` que o
Zabbix registra em cada `dpkg -i` são a assinatura normal do restart — o mesmo
padrão (14–16 erros, depois 2, depois silêncio) aparece nos deploys de 01:25 e
11:15 de hoje, anteriores a qualquer alteração minha.

## 7. Pacotes

Publicados em `public/schipmyserver/`, instalados em sequência no `subspace`:

| versão | contém |
|---|---|
| `0.5.6~audit1` | cache adota o plano; `SQL_PLAN_ZERA` 392 KB → 33 KB |
| `0.5.6~audit2` | + `Tbuf` geométrico e sem zerar o incremento |
| `0.5.6~audit3` | + inteiro com `dec == 0` fora do `long double` |
| `0.5.6~audit4` | + `tvar_itoa()` no lugar do `snprintf` |
| `0.5.6~audit5` | + conserto do `Tbuf`: faixa, `memmove`, `Tbuf_put` |
| `0.5.6~audit6` | + `Tbuf_printf` com atalho literal; `Tbuf_sort` com `recsize` |

Rollback em `/root/schipmyserver_0.5.5_amd64.deb`, no próprio servidor.
Instalada hoje: `0.5.6~audit6`. **Ainda não é uma versão de release** — o número
definitivo e o CHANGELOG ficam para a sua decisão.

> Mudança de ABI: `Tsql_plan` teve o layout alterado. Quem compilar contra
> esses headers precisa de `make clean && make` em `libschip` **e** aqui.

---

## 8. Revisão do `Tbuf` (libschipbase)

Revisão das 13 funções, a pedido. **Para velocidade há pouco a ganhar** — o
`Tbuf` está bem escrito. O que apareceu de valor foi outra coisa.

### 8.1 O defeito: `Tbuf_delete` escrevia fora do buffer

Não havia nenhuma conferência de faixa. Com `pos + size > s.l`:

```c
b->s.l -= size;        /* fica negativo */
size = b->s.l - pos;   /* fica negativo */
while(size--) *p++ = *p1++;
```

`Tbuf_delete(b, 8, 5)` num buffer de 10 bytes deixa o contador em **−3**, e
`while(size--)` só pararia depois de envolver em `INT_MIN` — cerca de **2,1
bilhões** de cópias de byte para fora do buffer. Compilado contra o código
antigo, o caso termina em **SIGSEGV** (confirmado, com `ulimit -v`).

Corrigido com validação de faixa. Cobertura nova em `make tbufcheck`
(`test/tbuftest.c`, 15 verificações), que **não existia**: `Tbuf_delete`,
`Tbuf_insert`, `Tbuf_read` e `Tbuf_2char` não têm **um único chamador** no
`schipmyserver` nem na `libschip` — vivem só nos outros projetos, e nenhuma
suíte os tocava.

### 8.2 Dois laços byte a byte onde cabia `memmove`

`Tbuf_delete` e `memshiftr` (que serve `strchange` → `stradd` →
`Tbuf_insert`) deslocavam memória byte a byte. Como as regiões se sobrepõem, o
compilador não pode vetorizar. Medido no subspace:

| deslocamento | laço | `memmove` | |
|---:|---:|---:|---|
| 64 B | 15 ns | 2 ns | 9× |
| 2 KB | 452 ns | 16 ns | **29×** |
| 64 KB | 17,5 µs | 758 ns | **23×** |

> Registro metodológico: a primeira medição destes laços deu empate com o
> `memmove`. Era eliminação de código morto — o resultado não era usado, e o
> `memcpy` de preparação dominava o tempo. Os números acima são de uma segunda
> rodada, com barreira e com a preparação fora do laço cronometrado.

### 8.3 `Tbuf_put`: caminho rápido `inline`

`Tbuf_write` é a função que importa: **282 pontos de chamada** aqui, 273 no
resto dos projetos. Por ser símbolo exportado de uma `.so`, toda chamada sai
pelo PLT e não pode ser inlineada — e um `memcpy` de 1 ou 4 bytes vira chamada
de função. Os protocolos escrevem campo a campo, por coluna, por linha.

`Tbuf_put()` (em `schipbase.h`) trata o caso comum — buffer em memória, com
capacidade — e delega todo o resto a `Tbuf_write`. O corpo espelha exatamente o
ramo de memória dela, inclusive `s.e` e o NUL. Medido:

| | `Tbuf_write` | `Tbuf_put` | |
|---|---:|---:|---|
| 3 campos de uma linha (1+4+20 B) | 12,41 ns | 3,98 ns | 3,1× |
| 1 byte (`My_put_1`, `Tds_put_1`) | 4,33 ns | 1,51 ns | 2,9× |

Adotado nos escritores de campo dos três protocolos (66 pontos em `myproto.c`,
`pgproto.c`, `tdsproto.c`, `pgwire.c`, `tdswire.c`). Ganho fim a fim,
`0.5.6~audit4` → `audit5`: **5% a 9%** de CPU nas consultas de resultado grande.

### 8.4 `Tbuf_printf`: a primeira aposta errou, os dados acertaram

São **615 pontos de chamada** — a segunda mais usada. Apostei que o `vasprintf`
(um `malloc`+`free` por chamada) fosse o custo. **Não é:**

| | `%s %d %.2f` | só `%d` |
|---|---:|---:|
| `vasprintf` (original) | 385 ns | 43,0 ns |
| pilha 256 B, heap se não couber | 374 ns | 36,5 ns |

4% a 19%. O custo é o **printf da glibc**, o mesmo formatador da seção 2.

Mas em vez de parar aí, fui ver **quais formatos** os 615 pontos de fato usam:

| especificadores no formato | chamadas |
|---:|---:|
| **0 (string literal)** | **323** |
| 1 | 118 |
| 2 | 43 |
| 3 ou mais | 26 |

**63% das chamadas não têm um único especificador** — são strings constantes
passando por `vasprintf` para serem anexadas. Dos especificadores que existem,
`%s` (189) e `%d` (42) dominam.

Com isso a correção ficou óbvia: formato sem `%` é anexado direto, sem
formatar e sem alocar. O resto usa buffer de pilha, com heap só quando não
cabe. Medido no subspace:

| caso | antes | depois | |
|---|---:|---:|---|
| **literal (63% das chamadas)** | 24,84 ns | **7,51 ns** | **3,3×** |
| um `%s` | 37,40 ns | 33,82 ns | 10% |
| um `%d` | 43,82 ns | 38,89 ns | 11% |

`%%` não escapa pelo atalho: qualquer `%` manda para o caminho de formatação.
Coberto em `tbufcheck` (literal, `%%`, string vazia, e as fronteiras de
255/256/500 bytes entre pilha e heap).

**Onde o ganho cai:** no `schipmyserver` são só 11 chamadas — a medição do
servidor não mudou nada, e não devia mesmo. Os 604 restantes estão em
`vaiterbolo` (197), `schippay` (196), `lib` (143), `jvelha` (41) e
`mcp-server` (21). Esses projetos precisam ser recompilados contra a
`libschipbase` nova para receber o ganho.

### 8.5 `salto` tinha dois donos — resolvido

`salto` era ao mesmo tempo a granularidade de crescimento em `Tbuf_write` **e o
tamanho do registro** no macro `Tbuf_sort` (`dblib.h`):

```c
#define Tbuf_sort(m, funcao) qsort(m->s.d, m->nitens, m->salto, ...)
```

Não era risco hipotético: `schipmyserverd.c:2302` faz exatamente o que o macro
não esperava —

```c
c->in->salto = c->out->salto = 4096;      /* afinando o CRESCIMENTO */
c->net->salto = Srv_net_max + 4096;
```

Se alguém ordenasse um desses buffers, `qsort` leria **4096 como tamanho de
registro**. Mesmo padrão do byte `dec` de `s_field`, que já corrompeu JOIN de
INT: um campo com dois donos.

O macro não tinha **nenhum chamador** (busquei em todos os projetos, inclusive
`public/`), então a troca de assinatura saiu de graça:

```c
#define Tbuf_sort(m, recsize, funcao) qsort((m)->s.d, (m)->nitens, (recsize), ...)
```

Agora quem ordena declara o tamanho do registro — que é justamente a
informação que o `Tbuf` não tem. O campo `salto` foi documentado como tendo um
significado só.

Menores, **não alterados**: `Tbuf_new(4096)` aloca 64 bytes (`maxsize` ignora o
`salto` pedido); e `Tbuf_2char(char *buf, Tbuf *b)` não recebe o tamanho do
destino — é a forma de API que já produziu o truncamento silencioso do
catálogo.

---

## 9. Investigação do `scramcheck` — **era o teste, não o código**

Ao rodar `make scramcheck` pela primeira vez nesta auditoria, uma verificação
falhava: `conta sem senha nao entra com string vazia`. Investigado a fundo.
**Não é vulnerabilidade. O teste estava defasado.**

### O que o código faz

`Myauth_password_clear()` tem um ramo explícito para conta com `stage2` zerado:
aceita **somente** senha vazia, e recusa qualquer string não-vazia. Os dois
chamadores são os caminhos de senha em claro: `pgproto.c:456` (PostgreSQL) e
`tdsproto.c:488` (MSSQL/TDS).

### Matriz medida, instância isolada, três protocolos

| conta | senha | MySQL | PostgreSQL | MSSQL/TDS |
|---|---|---|---|---|
| sem senha | **vazia** | entra | entra | entra |
| sem senha | `qualquer` | recusa | recusa | recusa |
| com senha | correta | entra | entra | entra |
| com senha | vazia | recusa | — (SCRAM) | — |
| com senha | errada | recusa | recusa | recusa |
| inexistente | vazia | recusa | recusa | recusa |

> Nota de método: com `psql`, a conta sem senha aparecia como **recusada** —
> a libpq simplesmente não envia a mensagem de senha quando ela é vazia. Foi
> preciso falar o protocolo direto (cliente cru em Python) para exercitar o
> caso. Um teste feito só com `psql` teria concluído o oposto.

### Comparação com o motor real

MariaDB 11.8.6 no mesmo host: `CREATE USER x` sem `IDENTIFIED BY` **entra com
senha vazia e recusa qualquer string** — idêntico. É o comportamento padrão.

### Por que o teste falhava

Nasceu correto. Até a 0.4.x, `Myauth_password_clear` recusava a conta sem senha
**também** com senha vazia (`break` incondicional), o que deixava PG e TDS sem
como atendê-la. A **0.5.0** (commit `8bf2535`, o do TDS) relaxou o ramo,
reescreveu o comentário da função — e **não atualizou o teste**. Como
`scramcheck` não estava na rotina de suítes, a falha passou despercebida desde
então.

### O que foi feito

`test/scramtest.c` atualizado para afirmar a semântica correta, com o histórico
registrado no comentário, mais uma verificação nova no sentido inverso
(`conta com senha nao entra com string vazia`). `make scramcheck` passa
integralmente. **Sugestão:** incluir `scramcheck` e `tbufcheck` na rotina —
as duas falhas desta auditoria estavam justamente nas suítes que ninguém roda.

---

## 10. Rebuild dos demais projetos contra a `libschipbase` nova

`schipbase.h` e `dblib.h` mudaram (`Tbuf_put` nova, `Tbuf_sort` com assinatura
diferente, `salto` redocumentado), então todos os consumidores foram
recompilados **do zero** (`make clean && make`):

| | resultado |
|---|---|
| Bibliotecas (`libschipjson`, `libschiphttp`, `libschiptree`, `libdbhtml`) | 4/4, 0 erros |
| Aplicações (`vaiterbolo`, `schippay`, `jvelha`, `mcp-server`, `trader`, `bet`, `schiptrade`, `address`, `bitfinex`, `fipe`, `teste`) | 11/11, 0 erros |

Nenhum aviso novo: os que existem (`-Wunused-parameter`, `-Wformat-security`
etc.) são pré-existentes e nenhum cita `Tbuf_*`, `salto` ou `schipbase.h`. Os
`-Wformat-security` são `sprintf(destino, nao_literal)` nesses projetos —
problema real deles, fora do escopo desta auditoria.

> O primeiro `make` sem `clean` dava `rc=0` em todos, mas três projetos
> (`jvelha`, `bitfinex`, `teste`) **não tinham recompilado um único `.o`** —
> não rastreiam o header como dependência. Um `rc=0` ali não provava nada. Os
> números acima são do rebuild limpo.

**Teste diferencial do `Tbuf_printf`:** extraí as **134 strings de formato
literais reais** usadas nos projetos e comparei a implementação antiga
(`vasprintf`) com a nova, em três modos (uma escrita, anexar, `flg=1` que
zera): **402 comparações, 0 divergências**.

Binários conferidos em execução (`vaiterbolod`, `jvelha`, `schip_mcpserver`):
ligam sem símbolo faltando e sobem normalmente.

**Distinção que importa para a implantação:** as correções que vivem *dentro*
da `libschipbase.so` — `Tbuf_printf`, `Tbuf_delete`, `memshiftr` — chegam a
qualquer binário que a carregue dinamicamente, **sem recompilar**. Os três
verificados resolvem para `/usr/lib/schip/libschipbase.so`. Já `Tbuf_put` é
`inline` no header: só beneficia o que for recompilado. E as cópias
**implantadas** de `schippay`/`kium-schip` no `subspace` têm as suas próprias
bibliotecas — não foram tocadas nesta auditoria.
