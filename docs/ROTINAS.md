<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Rotinas armazenadas — decisões de projeto

Registro das decisões tomadas **antes** de escrever o interpretador, porque
são as que ficam caras de mudar depois. O formato segue
[`DIALETO_POSTGRES.md`](DIALETO_POSTGRES.md): cada decisão diz o que foi
medido, não o que se supôs.

Estado: **Fases 1, 2 e 3 entregues.** O que já existe e o que não existe está na
seção "Onde estamos".

---

## 1. Uma representação interna, dois front-ends

`CREATE PROCEDURE` do MySQL traz corpo em **SQL/PSM**; o PostgreSQL costuma
aparecer em dumps como **PL/pgSQL** ou como função `LANGUAGE sql`. São
linguagens diferentes para os mesmos conceitos — não é o protocolo que
diverge, é a linguagem do corpo.

**Decidido:** uma árvore de comandos interna única, com o parser de SQL/PSM
como primeiro front-end. PL/pgSQL entra depois como um segundo *parser* sobre
a mesma árvore, nunca como um segundo interpretador.

O motivo de decidir isto agora e não depois: se o primeiro front-end escrever
direto no interpretador, o segundo vira um motor paralelo, e a partir daí toda
correção precisa ser feita duas vezes. É a mesma lição de `srvsel.c` — a forma
é comum, o vocabulário não.

MySQL primeiro porque a compatibilidade MariaDB/MySQL é a promessa central do
projeto.

**O corpo procedural é sempre SQL/PSM.** As duas portas criam, chamam e listam
rotinas sobre o mesmo catálogo. Duas grafias do PostgreSQL entram:

- `LANGUAGE sql` simples — o corpo é uma consulta e o retorno é o primeiro
  valor, cobrindo a forma que `pg_dump` emite para funções SQL pequenas;
- `LANGUAGE plpgsql` (desde 0.3.78) — o corpo é guardado **como está**, porque
  o corpo das funções de gatilho do PostgreSQL já **é** `BEGIN <comandos> END`,
  que é o SQL/PSM que este interpretador fala. Não há linguagem nova aqui: se
  o corpo usar controle de fluxo do PL/pgSQL que a tabela da seção 5 não lista,
  ele é recusado como qualquer outro corpo SQL/PSM inválido.

A aspa em cifrão aceita qualquer etiqueta (`$$`, `$func$`), `CREATE OR REPLACE`
é aceito, e `LANGUAGE` pode vir antes ou depois do `AS`.

Antes de 0.3.78, PL/pgSQL era aceito **calado** e guardado como se fosse
válido: o `CREATE` dizia OK, um `pg_dump` restaurava "com sucesso", e a falha
só aparecia na chamada com um erro que não mencionava nem a rotina nem a
linguagem. Depois passou a ser recusado no `CREATE`. Hoje funciona.

## 2. O catálogo é o de trigger, não um novo

`dbtrigger.c` já resolve o problema caro: definições persistidas em
`sets/table.triggers`, contador de geração em `mmap` para invalidar entre
processos, `definer` e gancho de autorização. Rotinas usam o mesmo molde em
`sets/table.routines`.

O que **não** se aproveita é o que parece um interpretador. `trg_body` é um
casador de formas: aceita `INSERT ... VALUES`, ou `SET NEW.x = expr`, ou
`BEGIN IF <cond> THEN <um comando>`. Sem sequência de comandos, sem `ELSE`,
sem laço, sem variável local, sem `RETURN`. É descartado, não estendido.

## 3. Reentrância: medida, não suposta

O interpretador precisa executar SQL de dentro de um comando em execução. Duas
coisas no caminho de `Tsql_exec` **não** são reentrantes:

- **O estado de ordenação é global e vive durante a varredura inteira.**
  `sql_sort_desc`, `sql_sort_num`, `sql_sort_kind` e `sql_sort_expr_txt`
  (dbsql.c) são estáticos de arquivo. `sql_sort_expr_txt[k]` é preenchido
  *durante* o escaneamento das linhas e consultado ao ordenar — ou seja, o
  estado está vivo do início ao fim do `SELECT`, não só na chamada de
  ordenação.
- **`Sql_dialect` é global**, armado pelo chamador antes de cada instrução.

Consequências que mudam o desenho:

1. **Cursor não pode ser streaming.** `DECLARE CURSOR FOR SELECT ... ORDER BY`
   seguido de `FETCH` num laço manteria uma varredura ordenada viva enquanto o
   corpo executa outros comandos — e o primeiro deles que ordenasse corromperia
   a ordem do cursor, silenciosamente. **Decidido:** o `OPEN` materializa o
   resultado; o `FETCH` lê da cópia.
2. **Toda chamada aninhada salva e restaura `Sql_dialect`**, pelo mesmo motivo
   que `Srv_sql_run` o arma a cada instrução.

Hoje isso não morde porque as únicas chamadas aninhadas vêm de trigger, e
trigger só dispara em `INSERT`/`UPDATE`/`DELETE`, que não ordenam.

## 4. Transação: a decisão que a concorrência impõe

Uma procedure que faz várias escritas quer ser atômica, mas o `BEGIN` só cria
atomicidade para a conexão dona da transação. Conexões do mesmo worker ainda
compartilham o `Tdb`, e o desfazer vive nele; hoje existe dono explícito para
impedir que outra sessão faça `COMMIT`/`ROLLBACK` do trabalho alheio, mas ainda
não existe isolamento por conexão. Outra sessão pode manter o mesmo banco
aberto, mas uma segunda transação concorrente no mesmo banco/worker ainda é
recusada com erro declarado (ver a seção de transação no MANUAL).

**Decidido:** a rotina **não** abre transação por conta própria. Se o chamador
já estiver em transação, o corpo participa dela; se não, cada comando do corpo
é autocommit e a rotina **não é atômica**. Isso fica declarado, não implícito.

A alternativa — recusar o `CALL` quando não é possível abrir transação — foi
descartada por tornar a rotina indisponível exatamente sob concorrência, que é
quando ela é mais útil. Atomicidade de rotina volta à mesa junto com
isolamento por conexão, não antes.

## 5. Limites, e por que estes números

Seguem o molde de trigger (`TRG_MAX` 256, `TRG_SQL_MAX` 4096), que já provou
caber no orçamento de memória por worker. Recursão tem teto explícito: sem ele
uma rotina que chama a si mesma derruba o worker por pilha, e um worker
derrubado leva junto as outras conexões que ele multiplexa.

---

## Onde estamos

| | situação |
|---|---|
| Catálogo persistente de rotinas | **pronto** — `sets/table.routines`, sobrevive a reinício |
| `CREATE`/`DROP PROCEDURE`, parâmetros `IN` | **pronto** |
| `CALL` de corpo de um comando (Fase 1) | **pronto**, nas duas portas |
| `SHOW PROCEDURE/FUNCTION STATUS` | **pronto** — lista as rotinas; vazio quando não há |
| `\df` no psql | **pronto** — lista o mesmo catálogo de rotinas |
| `BEGIN…END`, `DECLARE`, `SET` | **pronto** |
| `IF`/`ELSEIF`/`ELSE`, `WHILE`, `LEAVE`, `ITERATE` | **pronto** |
| `SELECT … INTO` | **pronto** |
| `LOOP`, `REPEAT … UNTIL` | **pronto** |
| Cursores (`DECLARE CURSOR`, `OPEN`, `FETCH`, `CLOSE`) | **pronto** — materializados no `OPEN` |
| `DECLARE CONTINUE\|EXIT HANDLER FOR NOT FOUND` | **pronto** |
| Variáveis de sessão `@x` (`SET`, `SELECT`) | **pronto** |
| Parâmetros `OUT`/`INOUT` (via `@x`) | **pronto** |
| `CREATE FUNCTION` + `RETURN`, chamável em expressão | **pronto** |
| Outras condições de handler (`SQLEXCEPTION`, `SQLSTATE`) | recusadas com erro declarado |
| Função **embutida** da engine dentro do corpo | recusada com o nome |
| Vários result sets numa rotina | **pronto** nos dois protocolos |
| `information_schema.ROUTINES`, `\df` no psql | **pronto** — listam do mesmo catálogo |
| Função PostgreSQL `LANGUAGE sql` simples | **pronto** — corpo como consulta, retorno no primeiro valor |
| Rótulo de laço (`sai: WHILE …`) | recusado — o lexer não tem token para `:` |


Enquanto uma linha não estiver "pronto", o comando correspondente **recusa com
erro declarado**, nunca responde pela metade.


---

## O que a Fase 1 entregou, e o que ela não é

```sql
CREATE PROCEDURE caros(IN piso DOUBLE)
  SELECT nome FROM itens WHERE valor > piso ORDER BY valor;

CALL caros(20);        -- nas DUAS portas, mesmo catálogo
```

O `CALL` é tratado **dentro da engine**, não na camada de protocolo: o result
set do corpo sai pelo mesmo callback de linha de uma consulta comum, então as
duas portas ganharam juntas e o cliente vê um `SELECT` normal.

**A substituição de parâmetro é por token, nunca por texto.** Um `replace()`
cru trocaria o nome do parâmetro dentro de um literal (`'piso fixo'`), dentro
de um comentário, e no meio de um identificador maior (`piso_texto`). O lexer
já sabe onde cada coisa começa e termina — `tokpos`/`toklen` — e usar isso é o
que torna a expansão segura. Os três casos estão no teste.

**Argumento de texto volta como dado, não como SQL.** `tokpos`/`toklen`
recortam o *conteúdo* do literal, sem as aspas: emendar isso no corpo
transformava `CALL eco('abc')` em `SELECT abc`, ou seja, o argumento virava
nome de coluna. O literal é reconstruído com escape, e o teste passa
`'x'' OR 1=1 -- '` para provar que volta como dado.

Não é: função chamável em expressão, `OUT`/`INOUT`, corpo com mais de um
comando, controle de fluxo. Tudo isso recusa com erro declarado.


---

## O que a Fase 2 acrescentou

```sql
CREATE PROCEDURE mediana(IN piso DOUBLE)
BEGIN
  DECLARE quantos BIGINT DEFAULT 0;
  DECLARE rotulo VARCHAR(20) DEFAULT 'nenhum';
  SELECT COUNT(*) INTO quantos FROM itens WHERE valor > piso;
  IF quantos = 0 THEN SET rotulo = 'nenhum';
  ELSEIF quantos = 1 THEN SET rotulo = 'um';
  ELSE SET rotulo = 'varios';
  END IF;
  SELECT rotulo AS faixa, quantos AS n FROM itens WHERE id = 1;
END
```

**Avaliador de expressão próprio, e não o da engine.** O parser da engine
exige `FROM`, então não há como pedir a ela o valor de `x + 1` sem inventar
uma tabela. É um descendente recursivo pequeno sobre o mesmo lexer: literais,
variáveis, aritmética, comparação, `AND`/`OR`/`NOT`, parênteses e
`IS [NOT] NULL`, com `NULL` contaminando comparação como no SQL.

**Quatro armadilhas que custaram tempo e viraram comentário no código:**

1. **`THEN` e `SET` são palavras-chave do lexer**, não identificadores. Um
   casador que testava `cur == TK_IDENT` deixava metade dos ramos morta, e o
   sintoma aparecia longe: o `IF` varria até o fim procurando um `THEN` que
   estava ali. Agora a comparação é pelo **texto-fonte** do token.
2. **`tokpos`/`toklen` excluem as aspas** de um literal. `DEFAULT 'x'` virava
   a expressão `x` — um literal virando nome de variável, com erro num ponto
   sem relação aparente com aspas. Mesma armadilha da expansão de argumentos;
   agora o recorte verdadeiro mora em um lugar só.
3. **`vals == NULL` é o cabeçalho, não uma linha.** A engine chama o callback
   uma vez com os nomes antes de qualquer linha; ler `vals[i]` ali **derrubava
   o worker** — e um worker derrubado leva junto todas as conexões que ele
   multiplexa.
4. **A recusa de dois result sets tem de ser no `CREATE`.** Na chamada é tarde:
   as linhas do primeiro `SELECT` já saíram pelo callback e o servidor não tem
   mais como transformar aquilo num erro — o cliente via sucesso e a conexão
   saía deslocada. Hoje o corpo é **validado no `CREATE`**, o que também pega
   erro de sintaxe antes de a rotina existir.

**Laço sem fim é interrompido.** Teto de voltas explícito: sem ele um
`WHILE 1 = 1 DO` prende o worker, e o worker multiplexa outras conexões — uma
rotina mal escrita derrubaria o serviço de quem não tem nada com ela. O limite
de tempo por comando da conta não alcança, porque cada comando de dentro do
laço é curto.

**Fora ainda:** `CREATE FUNCTION` (chamável dentro de expressão),
`OUT`/`INOUT`, cursores, handlers de erro, e rótulo de laço — o lexer não tem
token para o dois-pontos, e acrescentá-lo mexe no analisador de toda consulta.


---

## Cursores e handler

```sql
CREATE PROCEDURE somar()
BEGIN
  DECLARE fim BIGINT DEFAULT 0;
  DECLARE v DOUBLE DEFAULT 0;
  DECLARE acc DOUBLE DEFAULT 0;
  DECLARE c CURSOR FOR SELECT valor FROM itens ORDER BY id;
  DECLARE CONTINUE HANDLER FOR NOT FOUND SET fim = 1;
  OPEN c;
  LOOP
    FETCH c INTO v;
    IF fim = 1 THEN LEAVE; END IF;
    SET acc = acc + v;
  END LOOP;
  CLOSE c;
  INSERT INTO soma VALUES (1, acc);
END
```

**O cursor é materializado no `OPEN`**, como a seção 3 decidiu antes de haver
código. Tem teto de linhas declarado: materializar é pagar memória, e um
cursor sobre tabela grande dentro de um worker que multiplexa milhares de
conexões precisa parar em algum lugar dito, não consumir o que houver.

**`FETCH` esgotado sem handler é erro, não silêncio.** Um laço que segue com o
valor da volta anterior produz resultado errado sem nenhum sinal. Só
`NOT FOUND` é suportado — `SQLEXCEPTION` e `SQLSTATE` exigiriam classificar o
erro da engine por condição, e registrar um handler que nunca dispara seria
pior que recusar.

**Nem todo identificador que casa com uma variável é a variável.** A
substituição ganhou três guardas estruturais, que não dependem de conhecer o
schema: depois de `AS` é apelido de coluna, depois de `.` é campo de
`tabela.campo`, e seguido de `(` é nome de função. Sem a primeira,
`SELECT acc AS v` com uma variável `v` virava `SELECT 6 AS 3` — erro de
sintaxe vindo da engine, num ponto que não menciona rotina nenhuma. Quando o
nome é de fato ambíguo entre variável e **coluna**, a variável vence, que é a
regra do MySQL.


---

## `OUT`/`INOUT` e variáveis de sessão

```sql
CREATE PROCEDURE conta(OUT n BIGINT)
BEGIN SELECT COUNT(*) INTO n FROM itens; END

SET @n = 0;
CALL conta(@n);
SELECT @n;        -- 3
```

**`@x` vive na conexão, não no motor.** É estado de sessão, como o banco
corrente e o autocommit. O motor alcança daqui por um gancho armado a cada
instrução (`Tsql_uvar_hook`), exatamente como já faz com cancelamento e ACL —
é o que permite `CALL p(@saida)` escrever de volta no lugar certo sem o motor
conhecer conexão.

**Argumento de `OUT`/`INOUT` tem de ser `@nome`.** Sem um lugar nomeado para
escrever, o valor produzido pela rotina não teria onde pousar e o cliente
leria o antigo como se fosse o resultado — por isso um literal é recusado em
vez de aceito.

Duas armadilhas menores:

- O lexer devolve `@` e o nome como **tokens separados** (`TK_AT` + `TK_IDENT`);
  juntá-los é o que faz `CALL p(@n)` ser reconhecido.
- `SET @a = @b` precisa **resolver** a outra variável. Guardar o texto cru
  fazia `SELECT @a` devolver literalmente `"@b"`.


---

## Funções de usuário, e o gancho que elas exigiram

```sql
CREATE FUNCTION faixa(v BIGINT) RETURNS VARCHAR(20)
BEGIN IF v > 2 THEN RETURN 'alto'; ELSE RETURN 'baixo'; END IF; END

SELECT nome, faixa(id) FROM itens ORDER BY nome;   -- avaliada POR LINHA
```

**O gancho fica no caminho de falha do resolvedor de função.** `sql_func_id()`
devolve −1 para nome não embutido, e só aí o catálogo de rotinas é
consultado — consulta comum não paga nada por isto, e este é o avaliador por
onde toda consulta passa.

**O nome vai no nó, não um índice.** O plano é cacheado e a rotina pode ser
removida no meio; resolver pelo nome na avaliação nunca deixa um ponteiro
velho para trás.

### A guarda de reentrância deixou de ser teórica

Até aqui, as chamadas aninhadas eram sequenciais: o corpo de um `CALL` roda
enquanto nada mais varre. Uma função de usuário muda isso — ela é avaliada
**dentro** da varredura de um `SELECT` que pode estar ordenando, e o corpo
executa SQL.

Por isso o estado não reentrante do executor (`Tsql_reent_save`) passou a ser
salvo e restaurado em volta de **toda** chamada aninhada: o callback de linha,
o dialeto, e o estado de ordenação — que é o perigoso, porque
`sql_sort_expr_txt[k]` é preenchido *durante* a varredura e consultado ao
ordenar. Sem a guarda, `SELECT f(x) FROM t ORDER BY y` sairia **fora de
ordem, em silêncio**.

Salvar na fronteira custa uma cópia de ~100 bytes por chamada aninhada, contra
refatorar o comparador do `qsort` — que é o ponto mais quente do `ORDER BY`
sem índice, e onde a regra é não piorar nada.

### Onde o erro aparece, e por quê

- **Aridade errada é pega no parse**, contra o catálogo. Conferir só na
  avaliação seria tarde: a falha acontece durante a varredura, com o cabeçalho
  do result set já no fio, e o cliente só descobre ao buscar as linhas.
- **Falha em tempo de execução dentro do corpo** vira erro da consulta, não
  `NULL`. O avaliador não tem canal de erro — roda por linha e devolve `void`
  —, então a mensagem espera num estático e é convertida no fim da instrução.
  Como o cabeçalho já saiu, ela chega no `store_result` e não no `query`, que
  é o que o MySQL faz quando a falha ocorre durante a transmissão. A conexão
  sobrevive, e o teste verifica as duas coisas.
- **Função embutida da engine dentro do corpo** é recusada **com o nome**. O
  avaliador da linguagem é outro; sem esse ramo o nome caía no de variável e
  o erro dizia "variável desconhecida", apontando para o lugar errado.


---

## Fase 3: vários result sets, e os catálogos

```sql
CREATE PROCEDURE dois() BEGIN SELECT id FROM itens; SELECT nome FROM itens; END
```

Antes isto era recusado no `CREATE`, porque o servidor não sabia anunciar
"vem outro". A recusa saiu; o anúncio entrou.

**Os dois protocolos resolvem isto de formas diferentes**, e por isso virou um
ponto próprio na costura (`result_more`), e não um `if` no núcleo:

- **MySQL** marca `SERVER_MORE_RESULTS_EXISTS` no fim do result set e **exige**
  que o cliente tenha negociado `CLIENT_MULTI_RESULTS`. Sem a capacidade, o
  segundo é **recusado no próprio cabeçalho** — mandar assim mesmo faria o
  cliente ler o segundo como resposta da consulta seguinte, e a conexão
  inteira sairia deslocada. Na prática as bibliotecas cliente negociam a
  capacidade por conta própria, então o ramo é defensivo.
- **PostgreSQL** simplesmente manda outro `CommandComplete` antes do
  `ReadyForQuery`. Nada a negociar.

Quem decide **não** é o motor: ele emite os result sets e a camada de
protocolo recusa se o cliente não aguentar. Decidir no motor exigiria que ele
conhecesse a capacidade negociada na conexão, que não é assunto dele.

**`information_schema.ROUTINES` e `\df` saem do mesmo catálogo** que o
`SHOW PROCEDURE STATUS`. As ferramentas gráficas leem do `information_schema`,
não do `SHOW` — duas listagens sobre um catálogo só é o mesmo princípio de
`SHOW x` e `current_setting('x')`.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

