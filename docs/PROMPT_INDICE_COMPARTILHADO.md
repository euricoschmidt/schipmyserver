<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Tarefa: cursor/handle de índice compartilhado entre aliases da mesma tabela num JOIN

## Contexto do projeto

`schipmyserver` é um servidor SQL em C que fala os protocolos MySQL e PostgreSQL sobre uma engine própria, a SchipDB (biblioteca `libschip`, camada de índice B-tree própria em `libschiptree`). Repositórios relevantes (irmãos, todos em C, sem submódulos):

- `lib/libschip/src/dbsql.c` — o motor SQL (parser, planner, executor). Arquivo grande (~17k linhas).
- `lib/libschiptree/src/schiptree.c` e `include/schiptree.h` — a árvore B de índice.
- `include/dbflat.h`, `include/dbsql.h` — headers públicos (repositório `include/` separado).
- `schipmyserver/` — o servidor de rede (protocolos MySQL/PostgreSQL) que chama a engine.

Build: `make` na raiz de cada repo gera `.a`/`.so`; o binário final é `schipmyserver/build/schipmyserverd`. **Atenção**: `libschipsql` é uma biblioteca **estática** — uma mudança em `dbsql.c` só entra no binário do servidor se ele for **relinkado** (`rm -f schipmyserver/build/schipmyserverd && make -C schipmyserver`), não basta recompilar a lib.

Suítes de regressão (todas devem continuar em 100% depois de qualquer mudança):
```
make check        # 23 casos, smoke test geral
make sqlcheck      # 51 casos, SQL básico
make dialetocheck  # 502 casos, contra MariaDB real (dialeto MySQL)
make pgdialetocheck # 532 casos, contra PostgreSQL real (dialeto PG)
```

## O problema

`sql_find_key(Tflat *flat, Tvar *v)` (em `dbsql.c`, por volta da linha 6403) escolhe qual índice usar para sondar uma tabela numa junção. Ele casa por **identidade de ponteiro**:

```c
static Tkey *sql_find_key(Tflat *flat, Tvar *v) {
    Tint i;
    Tkey *qualquer=NULL;

    if(!flat||!flat->pkeys||!v) return NULL;
    for(i=0;i<flat->nkeys;i++)
        if(flat->pkeys[i].v==v){                 // <-- comparação por ==
            if(sql_key_indexa_tudo(flat,&flat->pkeys[i]))
                return &flat->pkeys[i];
            if(!qualquer) qualquer=&flat->pkeys[i];
        }
    return qualquer;
}
```

Quando uma tabela aparece **mais de uma vez** numa consulta (auto-junção `FROM t a JOIN t b ON ...`, ou uma tabela repetida numa subconsulta), o executor cria uma **cópia privada** do `Tfile`/`Tflat`/`Tvar[]` por alias — função `sql_file_clone` (mesmo arquivo, chamada por `sql_self_prepare` para JOIN e por um mecanismo de "sombra" para subconsulta). A cópia é rasa nos metadados: **as chaves (`Tkey`) nunca são clonadas** — `flat->pkeys` continua sendo o vetor do **catálogo**, compartilhado entre todos os aliases da mesma tabela física.

Isso significa: para um alias clonado, `v` (a coluna do `ON`) é um objeto `Tvar` **diferente** do que está em `flat->pkeys[i].v` (que sempre aponta para o `Tvar` original do catálogo). A comparação por `==` **nunca casa**, então `sql_find_key` devolve `NULL` para qualquer alias clonado, e a junção cai no caminho sem índice — varredura completa por linha externa, O(n·m).

### O conserto óbvio (que tem um efeito colateral sério)

`Tvar` tem um campo `fieldpos` (`Tshort`, definido em `include/dbvar.h`) que identifica a **coluna**, não o objeto — e ele é copiado por valor na cópia rasa (`*sv = *ov` dentro de `sql_file_clone`), então é **igual** entre o clone e o original, mesmo quando os ponteiros diferem. Trocar a comparação:

```c
if(flat->pkeys[i].v && flat->pkeys[i].v->fieldpos == v->fieldpos){
```

resolve a identificação da coluna corretamente — o índice volta a ser encontrado para aliases clonados. **Medido**: junção tripla (`FROM lig JOIN g t ON t.id=l.aid JOIN g h ON h.id=l.bid`, `g` repetida, nenhum lado é o `FROM`) foi de **2.519 ms para 27 ms** em 8.000 linhas (93x). Sem a correção, o custo escala quadraticamente (205 ms → 644 ms → 2.519 ms dobrando o dado, fator ~3,1x e ~3,9x — marca de O(n·m)).

**Mas ativar o índice para aliases clonados expõe outro problema**: as **chaves em si nunca são clonadas** — só `Tfile`/`Tflat`/`Tvar`/buffers são, por alias. Numa junção de **3 ou mais** tabelas com uma tabela repetida em posições **aninhadas** do plano (não apenas colidindo com o `FROM`; ex.: `lig JOIN g t ON ... JOIN g h ON ...`, onde nem `t` nem `h` são o `FROM`), os dois níveis resolvem a **mesma** `Tkey` (mesmo objeto do catálogo, já que `pkeys` não é clonado) — e portanto o **mesmo** handle `Tschiptree` (a struct que representa o handle aberto do arquivo de índice, com o cursor de leitura embutido nela: pilha de posição `ppos`/`pniv`, nível `cnt`, última chave visitada `lastkey`, direção `next`, etc. — ver `include/schiptree.h`).

**Resultado observado**: linha **duplicada** — não perdida, **repetida** — numa coluna que é `PRIMARY KEY` (sem duplicata possível por definição):

```sql
CREATE TABLE g   (id INT NOT NULL PRIMARY KEY, n INT NOT NULL);
CREATE INDEX g_n ON g (n);
CREATE TABLE lig (id INT NOT NULL PRIMARY KEY, aid INT NOT NULL, bid INT NOT NULL);
CREATE INDEX lig_aid ON lig (aid);
CREATE INDEX lig_bid ON lig (bid);
-- g com N linhas, id de 1 a N;
-- lig com N linhas, aid=(i%N)+1, bid=((i*7)%N)+1 -- toda linha de lig aponta para um par de linhas de g que existe

SELECT COUNT(*) FROM lig l JOIN g t ON t.id=l.aid JOIN g h ON h.id=l.bid;
-- esperado: N (cada linha de lig acha exatamente um t e um h, ambos por PK único)
-- observado, COM o conserto de fieldpos: N+2, sempre a MESMA linha repetida duas vezes
```

**O tamanho importa de um jeito não-trivial**: com N=20 e N=30 o resultado é correto; de N=40 até N=8000 (todos os valores testados nessa faixa) o resultado erra por +2; N=60 volta a ser correto. Não é "acima de X sempre falha" — parece depender de como aquele N específico particiona em nós/páginas da árvore B, não da escala em si. **Isso é o que torna perigoso**: uma suíte de teste pequena e fixa pode nunca pegar o defeito, e produção com outro volume de dados pega.

### Duas tentativas de reparo que NÃO resolveram (não repita sem entender por que falharam)

**Tentativa 1 — salvar/restaurar o cursor da árvore em volta da recursão do nível de JOIN.**

Adicionei a `include/schiptree.h` (e `lib/libschiptree/src/schiptree.c`) um tipo `Tschiptree_cursor` e três funções — `Tschiptree_cursor_save`, `Tschiptree_cursor_restore`, `Tschiptree_cursor_free` — que copiam a posição de leitura de um handle (pilha `ppos`/`pniv`, `cnt`, `lastkey` com o sufixo de recid, `next`, `lastcmp`; `page_data` é recalculado na volta, não copiado, porque é ponteiro para dentro do mmap). Essas funções **já existem no código atual, comitadas, e funcionam** para outro caso (ver abaixo) — não são o problema em si.

Envolvi a chamada recursiva `sql_join_nivel(c,k+1)` dentro do laço principal de sondagem por índice (função `sql_join_interna`, dentro do `else` que sonda via `Tkey_for(jflat, jkey?jkey:Tflat_flg_flat, ...)`, por volta da linha 10780-10820 de `dbsql.c`) com salvar o cursor de `jkey->e` antes de descer e devolver depois:

```c
if(jkey && jkey->e){
    Tschiptree_cursor cur;
    Tbool tem = Tschiptree_cursor_save(jkey->e, &cur);
    sql_join_nivel(c, k+1);
    if(tem) Tschiptree_cursor_restore(jkey->e, &cur);
} else {
    sql_join_nivel(c, k+1);
}
```

**Não mudou nada** — mesma duplicata, exatamente as mesmas linhas repetidas.

**Tentativa 2 — estender o save/restore para os buffers de chave codificada.**

`Tkey_start` (em `lib/libschip/src/dbflat.c`) grava a chave de busca codificada em `k->data` (via `Tkey_encode`), e `k->data`/`k->old` são buffers da própria struct `Tkey` — **também compartilhados** entre os aliases, já que a `Tkey` não é clonada. Estendi a tentativa 1 para também salvar e restaurar `jkey->data`/`jkey->old` (`memcpy` de/para um buffer local, tamanho `jkey->size + Tflat_recid_size`) em volta da mesma recursão.

**Também não mudou nada.** Mesma duplicata.

**Conclusão até aqui**: há mais estado compartilhado dentro do handle `Tschiptree`/`Tkey` do que os campos cobertos pelas duas tentativas — ou o problema não é estado "perdido" entre a ida e a volta da recursão, e sim algo na própria lógica de avanço (`Tkey_nextrec`, em `dbflat.c`) quando o **mesmo** handle físico recebe buscas **intercaladas** de dois consumidores (dois níveis de JOIN) em profundidades de pilha de chamada diferentes — por exemplo, algo que não é per-cursor mas per-chamada, ou uma suposição implícita em algum lugar do `libschiptree` de que só um "usuário" sonda um handle por vez, mesmo que sequencialmente aninhado.

### O que **já funciona** (não quebre isto ao mexer)

O mesmo mecanismo de cursor (`Tschiptree_cursor_save`/`restore`) **fecha corretamente** um problema irmão: uma **subconsulta** que varre a mesma tabela que uma tabela do plano externo (não um nível de JOIN aninhado — uma subconsulta separada, resolvida via `Tsql_exec_cb`). Esse caso está em produção, commitado, testado com 627 comparações contra PostgreSQL e MariaDB reais sem divergência, e a memória de trabalho equivalente descreve exatamente como e por que funciona ali (procure `case SQLN_SUB:` em `dbsql.c` — é onde a imagem da linha externa e o cursor da chave em uso são salvos antes de rodar a subconsulta e devolvidos depois). **Esse local não deve ser tocado** — o problema agora é especificamente no laço de JOIN aninhado, uma segunda ocorrência da mesma classe de bug em outro ponto do código.

## O que fazer

1. **Reproduza primeiro.** Aplique a mudança de `fieldpos` em `sql_find_key` (ela é segura e correta isoladamente — o bug está em outro lugar) e confirme a duplicata com o esquema/consulta acima, variando N (tente pelo menos 40, 50, 100, 1000, 8000) até reproduzir de forma confiável. **Cuidado com servidores de teste órfãos**: se você rodar `schipmyserverd` manualmente em segundo plano para testar, mate os processos antigos antes de cada rodada (`pgrep -f "schipmyserverd -w"` / `pkill -9 -f "schipmyserverd -w"`) — um servidor esquecido na mesma porta responde no lugar do binário novo e produz resultados que parecem mudar sozinhos, sem relação com o código. Isso já causou uma investigação enganosa nesta mesma sessão.

2. **Investigue a causa raiz de verdade**, em vez de tentar mais uma variante de save/restore no escuro. Sugestões de onde olhar:
   - Leia `Tkey_nextrec` e `Tkey_start` inteiros (`lib/libschip/src/dbflat.c`) e a struct `Tschiptree` inteira (`include/schiptree.h`) — identifique **todo** campo que `Tkey_nextrec`/`Tschiptree_find`/`Tschiptree_start` leem OU escrevem, não só os que as duas tentativas já cobriram.
   - Considere se o problema é mesmo "estado perdido entre chamadas" ou se é uma violação de invariante mais profunda: o `libschiptree` foi desenhado supondo um handle por "usuário lógico"? Existe algum campo de nível mais baixo (ex.: algo dentro do `Tschiptree_map_header` compartilhado, ou um cache/buffer que não faz parte do "cursor" mas é mutado durante a busca) que os dois níveis de JOIN pisam um no outro?
   - Instrumente com `fprintf(stderr, ...)` (não use `logw`, que vai para o syslog e não aparece no terminal) nos pontos de entrada/saída de `Tkey_nextrec` e no laço de `sql_join_interna`, registrando nível (`k`), `jkey` (o ponteiro da `Tkey`), o `recid` encontrado, e o estado relevante do cursor, para os dois níveis (t e h) lado a lado, e ache exatamente o passo em que a duplicata nasce.

3. **A rota estrutural mais provável** (mas confirme antes de investir nela): dar a cada **abertura de chave por alias** um handle `Tschiptree` **próprio**, em vez de compartilhado pelo catálogo — ou seja, quando `sql_file_clone` cria a cópia privada de uma tabela, também abrir um segundo handle sobre o(s) mesmo(s) arquivo(s) `.idx` para as chaves que esse alias vai usar (`Tschiptree_open` aceita abrir o mesmo arquivo mais de uma vez — é a mesma técnica já usada para resolver o problema irmão da subconsulta antes de existir o mecanismo de cursor). Isso custa mais memória e mais descritores de arquivo por consulta com aliases repetidos, mas elimina o compartilhamento na raiz em vez de tentar sincronizá-lo. Avalie o custo antes de comitar a essa rota — pode haver uma alternativa mais barata que você encontre investigando a causa raiz primeiro (passo 2).

4. **Critério de sucesso**, tudo obrigatório:
   - A consulta de reprodução acima dá exatamente `N`, para N em pelo menos {20, 30, 40, 50, 60, 100, 1000, 8000} — sem exceção, sem depender de sorte de tamanho.
   - `make check`, `make sqlcheck`, `make dialetocheck`, `make pgdialetocheck` continuam 100%.
   - O ganho de desempenho da correção de `fieldpos` se mantém (não é aceitável "resolver" voltando a cair em varredura completa toda vez que há alias repetido — isso desfaz o ganho que motivou a mudança).
   - Rode `make fuzzcheck FUZZ_SEED=<n> FUZZ_N=110` (o teste diferencial aleatório contra PostgreSQL/MariaDB reais, arquivo `schipmyserver/test/fuzzdiff.py`) em pelo menos 2-3 sementes diferentes e confirme **zero** divergências de dado atribuíveis a esta mudança.
   - Documente o que funcionou (e, se relevante, o que mais foi tentado e não funcionou) para quem vier depois — este projeto mantém uma pasta de memória de sessão por sessão com exatamente esse tipo de registro; siga o padrão do que já existe lá.

Se depois de investigar a fundo você concluir que o handle próprio por alias é realmente necessário e o custo é aceitável, implemente. Se encontrar um caminho mais barato investigando a causa raiz (passo 2) — por exemplo, um único campo específico que falta salvar/restaurar, ou uma mudança pequena em `Tkey_nextrec` que torna o handle seguro para uso aninhado — prefira esse caminho e explique por que ele é suficiente (não só "os testes passaram").

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

