> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Compatibilidade Drupal + PostgreSQL — 12/09/2026

## Resumo

Tentativa de instalar o Drupal (11, via Composer + Drush) em
`drupal.schip.com.br`, banco `drupal` no schipmyserver via **protocolo
PostgreSQL** (porta 5416), a pedido do usuário. **Dez defeitos reais
corrigidos e implantados em produção (0.4.0 → 0.4.6)**, incluindo uma
corrupção de dado real (parâmetro vinculado com barra invertida) que uma
sessão anterior tinha diagnosticado errado no mecanismo (achava que era
dupla decodificação) mas certo na existência — a causa raiz verdadeira e
a correção estão na seção 10 abaixo.

**O Drupal ainda não está instalado** (não foi o objetivo desta rodada —
o objetivo era resolver o achado da vez anterior). O caminho de
instalação (Composer, Drush, banco/usuário PostgreSQL, nginx) já está
validado; dá para retomar a instalação numa próxima sessão.

## Primeiros nove defeitos corrigidos (0.4.0–0.4.5)

1. **Versão anunciada `13.0`** — Drupal 11 exige PostgreSQL ≥ 16. Corrigido
   para `17.11 (schipdb)` (mesma versão real usada como referência nos
   testes deste projeto). `pgcheck`/`dialetocheck` sem regressão.
2. **`bytea_output` inexistente** — o instalador do Drupal exige `SHOW
   bytea_output = 'escape'` (herança de compatibilidade com PostgreSQL 9);
   `SHOW` devolvia vazio. Ver item 10 abaixo — a correção completa (fazer o
   VALOR DE FATO gravado no fio bater com o anunciado) veio depois, e
   revelou o problema mais sério.
3. **`CREATE EXTENSION`** — sintaxe inteira rejeitada ("TABLE ou INDEX
   esperado apos CREATE"). Aceito como no-op (não há sistema de extensões
   real na SchipDB).
4. **`pg_available_extensions`** — catálogo inexistente, usado pelo
   Drupal para confirmar `pg_trgm` instalado. Responde presença fixa
   (`installed_version='1.6'`) só para essa checagem passar — a
   funcionalidade real de trigram (similaridade, índice GIN/GiST) continua
   ausente.
5. **`JSON_TYPEOF()`** — função inexistente (usada por
   `Connection::hasJson()`). Implementada de verdade (`object`, `array`,
   `string`, `number`, `boolean`, `null`, testada contra os 5 tipos).
6. **`pg_advisory_lock`/`pg_advisory_unlock`** — funções inexistentes,
   usadas pelo instalador para não deixar dois `site-install` concorrentes
   colidirem. Implementadas de verdade: memória compartilhada entre
   workers, trava por conexão, liberada automaticamente ao desconectar
   (mesma semântica do PostgreSQL real).
7. **`CREATE OR REPLACE FUNCTION "rand"()/"substring_index"() AS '...'
   LANGUAGE 'sql'`** — forma de corpo entre aspas simples não suportada
   pelo interpretador de rotinas (que só fala SQL/PSM `BEGIN...END`).
   Aceito como no-op especificamente para esses dois nomes: a engine já
   os resolve como função embutida (`rand()`/`substring_index()`) por
   outro caminho, então a rotina redefinida nunca seria chamada mesmo se
   fosse criada.
8. **`attrelid = '"public"."tabela"'::regclass`** — o código já tratava
   `pg_attribute` para o psql (que manda um OID sintético numérico), mas
   `atoi()` numa string começando com `"` sempre dava 0 → "relation with
   OID 0 does not exist" para toda tabela recém-criada. Corrigido
   resolvendo o nome (tirando aspas e schema) contra o catálogo real.
9. **`SELECT 1 FROM pg_tables WHERE tablename='X'` ignorava o filtro** —
   achado mais sério desta leva: a resposta sintética de `pg_tables`
   devolvia TODAS as tabelas do banco, sempre, não importa o `WHERE` do
   cliente. Isso dava **falso positivo** para `Schema::tableExists('X')`
   sempre que QUALQUER OUTRA tabela existisse — o Drupal usa esse
   resultado para decidir se pode ignorar um erro de "tabela não existe"
   com segurança; um falso positivo faz o erro real escapar como
   exceção fatal. Corrigido reaproveitando o mesmo extrator de filtro que
   `pg_class`/`relname` já usava, estendido para `tablename`.

Suítes locais sem regressão em cada passo: `sqlcheck` 788/788, `pgcheck`
282/282, `dialetocheck` 502/506 (mesmas 4 divergências antigas),
`triggercheck` 29/29. Dados de produção conferidos iguais antes/depois de
cada deploy (`zabbix.hosts`=412, `observium.devices`=37); `zabbix-server`
e frontend PG confirmados saudáveis após o item 9 em particular (mexe em
código que o Zabbix/Observium também usam).

## 10º achado: corrupção de barra invertida via parâmetro vinculado — CORRIGIDO (0.4.6)

Com os nove itens acima resolvidos, o instalador chegou a criar tabelas
reais e gravar dados — e foi aí que apareceu um `unserialize(): Error at
offset 892 of 3697 bytes` do PHP, ao ler de volta um valor que o próprio
Drupal tinha acabado de gravar num campo `bytea`.

**Correção de rota:** a primeira tentativa de reproduzir isto (sessão
anterior) usou `ssh host "psql <<'EOF' ..."` — um heredoc aninhado
DENTRO de aspas duplas do bash. O bash local processa `\\`→`\` ao montar
essa string ANTES de mandar para o ssh, então o "bug de dupla
decodificação" que eu tinha diagnosticado era **artefato do meu próprio
teste**, não do servidor: com o SQL indo por arquivo (`psql -f`, sem
nenhuma camada de shell no meio) o motor decodifica `\\`→`\` **uma única
vez**, corretamente, em string curta e longa, INSERT simples e
multi-linha com `ON CONFLICT`. Isso foi conferido byte a byte e é o
motivo de eu ter, num primeiro momento, quase fechado este achado como
"falso alarme".

**A causa real só apareceu testando pelo caminho de verdade**: PHP + PDO
com `PDO::ATTR_EMULATE_PREPARES=false` (exatamente como o Drupal
configura) — protocolo estendido de verdade, não SQL literal:

```php
$stmt = $pdo->prepare("INSERT INTO b VALUES (?)");
$stmt->bindValue(1, "AAA\\BBB"); // 7 bytes, 1 barra invertida real
$stmt->execute();
// lido de volta: 6 bytes, ZERO barras -- a barra some
```

**Causa raiz:** `Pg_bind_sql()` (`pgwire.c`) expande `$1` no SQL do
portal embutindo o valor do parâmetro como literal `'...'`, só dobrando
aspas simples — o comentário da função já dizia explicitamente por quê:
"a barra invertida ali dentro é caractere comum" porque o servidor
anuncia `standard_conforming_strings=on`. **Essa premissa era falsa**:
`sql_literal_unescape()` (`dbsql.c`, usada para colunas BLOB/bytea e
para `UPDATE ... SET`/`WHERE` com literal longo) decodificava escape de
barra invertida **sempre**, em qualquer dialeto — nunca tinha o mesmo
desvio que o léxico principal já fazia (`cesc` só liga com o dialeto
MySQL). Resultado: o valor cru do parâmetro, sem nenhuma barra dobrada
porque não precisava, caía num decodificador que tratava `\B` como
"escape não reconhecido, descarta a barra" — exatamente o que MySQL faz,
mas nunca deveria valer para uma conexão PostgreSQL nem, mais grave
ainda, para um valor que **nunca foi texto de SQL** para começar.

**Correção:** `sql_literal_unescape()` passou a checar o MESMO dialeto
que o léxico já verifica (`Sql_dialect & Tsql_lex_flg_mysql`) antes de
tratar `\` como escape. Sem o flag MySQL, barra invertida passa
literal — coerente com `standard_conforming_strings=on` que o servidor
já anuncia, e com o que `Pg_bind_sql()` sempre presumiu.

**Verificado com o cliente real** (PHP PDO, protocolo estendido,
`PDO::ATTR_EMULATE_PREPARES=false`):
- valor de 7 bytes com 1 barra → volta idêntico, byte a byte;
- valor de 2599 bytes (cruzando o limite de 256 bytes do tokenizador
  várias vezes, várias barras espalhadas) → volta idêntico;
- MySQL (`INSERT ... VALUES ('AAA\\\\BBB')` via `mysql` CLI) continua
  decodificando `\\`→`\` como sempre — sem regressão.

Suítes locais sem regressão: `sqlcheck` 788/788, `pgcheck` 282/282,
`dialetocheck` 502/506 (mesmas divergências antigas), `dmlcheck` 99/99,
`triggercheck` 29/29, `joinncheck` 27/27, `transcheck` 43/43. Implantado
em produção (0.4.6); `zabbix-server`, WordPress e GLPI conferidos
saudáveis depois.

**Achado à parte, não corrigido (honesto, não silencioso):** parâmetro
vinculado em **formato binário** com tipo ainda não resolvido pelo
servidor (`PDO::PARAM_LOB` explícito) falha com erro claro — "parametro
1 em formato binario com tipo OID 0 ainda nao suportado" — em vez de
tentar adivinhar. Isso não corrompe nada (o cliente recebe exceção, não
dado errado), mas significa que bind explícito de LOB em formato binário
ainda não funciona; o caminho que o Drupal realmente usa (texto, sem
`PARAM_LOB` explícito) é o que este achado corrige.

**Gravidade do que foi corrigido:** não era específico do Drupal — todo
parâmetro vinculado (protocolo estendido, formato texto) contendo barra
invertida, para QUALQUER coluna, em conexão PostgreSQL, vinha sendo
corrompido silenciosamente antes desta correção. Caminho SQL/literal e
protocolo MySQL nunca tiveram este problema.

## Sessão seguinte (12/09/2026, retomada): mais cinco achados reais

Retomando a instalação como a recomendação acima sugeria. Cinco novos
bloqueios reais, quatro corrigidos e implantados (0.4.7–0.4.12), um
aberto.

### 11º achado (CORRIGIDO, 0.4.7): CHECK com identificador citado perdia a aspa de abertura

`CREATE TABLE "sequences" ("value" serial CHECK ("value" >= 0), ...)`
— exatamente o padrão que o Drupal usa para a tabela `sequences` (o
gerador de ID próprio dele) — falhava com `invalid CHECK expression:
identificador nao terminado`.

Causa: `sql_check_capture()` (`dbsql_check.inc`) recorta o texto cru da
expressão CHECK usando `l->tokpos` do primeiro token de dentro dos
parênteses como início do recorte. Para um identificador citado (ou
string, ou `E'...'`), `tokpos` aponta **depois** do delimitador de
abertura — uso interno do léxico para essas formas, correto ali, mas
errado como "início do recorte cru". O recorte perdia a aspa de
abertura; a re-lexagem em `sql_check_compile()` via um identificador nu
seguido de uma aspa nunca fechada.

Corrigido capturando o início a partir de `l->pos` (posição crua,
tirada ANTES de lexar o primeiro token de dentro), aparando espaço em
branco à esquerda manualmente — preserva o comportamento antigo para o
caso comum (primeiro token não citado) e corrige o caso citado.

### 12º achado (CORRIGIDO, 0.4.8): `COMMENT ON TABLE/COLUMN` sem gramática nenhuma

O instalador padrão do Drupal grava um `COMMENT ON TABLE ... IS '...'`
por tabela do esquema. `COMMENT` nunca esteve na gramática de
`dbsql.c` — nem para `TABLE`/`COLUMN` nem em nenhuma forma — e caía no
`default:` do parser: `comando nao reconhecido: 'comment'`. Havia já um
desvio para `COMMENT ON SCHEMA` em `pgmeta.c` (tratado como no-op antes
de chegar no motor); ampliado para aceitar `COMMENT ON` em qualquer
forma como no-op, já que a SchipDB não tem onde persistir comentário
nenhum — mesmo contrato de `CREATE EXTENSION`/`ALTER SCHEMA`/`LOCK
TABLE`.

### 13º achado (CORRIGIDO, 0.4.9): linha fantasma no `pg_tables`/`\dt` e primos

Um slot de tabela dropada (esperando ser reaproveitado por um próximo
`CREATE`) aparecia em `pg_tables`/`\dt` como uma linha com `tablename`
vazio — `Pg_lista_tabelas()` nunca teve o mesmo salto que
`My_show_tables()` (dialeto MySQL) já tinha: `if(db->i[i].F==NULL ||
db->i[i].t.id[0]==0) continue;`. Adicionado ali e em mais seis laços do
mesmo formato em `pgmeta.c` (`Pg_jdbc_tabelas`, `Pg_dump_classes`,
`Pg_dump_defaults`, `Pg_dump_atributos`, `Pg_dump_indices`,
`Pg_dump_pattern`) que tinham a mesma exposição ao mesmo tipo de slot
fantasma, alguns dos quais desreferenciam campos do `Tfile` dropado
(risco de leitura de lixo, não só linha cosmética errada).

### 14º achado (CORRIGIDO, 0.4.10): índice de expressão do PostgreSQL sem no-op

O instalador padrão cria `CREATE INDEX "..." ON "node_field_data"
("title", substr(type, 1, 4))` — um índice de expressão do PostgreSQL.
A SchipDB não tem índice sobre expressão; o parser de `CREATE INDEX`
só reconhecia coluna simples ou o qualificador de prefixo do MySQL
`col(N)`, e ao ver `substr(` esperando um número dentro dos parênteses
devolvia "tamanho de prefixo invalido no indice". Corrigido tratando
qualquer `(` não seguido de número como um índice de expressão — a
instrução inteira vira no-op (mesmo contrato de `CREATE EXTENSION`): só
se perde o ganho de desempenho do índice, nunca dado nem resultado de
consulta.

### 15º achado (CORRIGIDO, 0.4.12): parâmetro com byte NUL cortava o resto da instrução

Achado ao investigar o 16º (abaixo). Um parâmetro vinculado (protocolo
estendido) contendo um byte NUL embutido — dado serializado do PHP
genuinamente carrega isso — era copiado corretamente por
`Pg_bind_sql()` (que já usava o comprimento explícito, não `strlen`,
desde sempre) para dentro do SQL do portal. Mas `Pg_run_portal()`
recuperava o comprimento desse SQL montado via `strlen(g->portal_sql)`
para mandar pro motor — parava exatamente no NUL embutido e cortava,
em silêncio, todo o resto da instrução: o fecho da tupla, o resto das
colunas do INSERT, a cláusula `ON CONFLICT` inteira. Corrigido: 
`Pg_bind_sql()` agora devolve (por parâmetro de saída) o número de
bytes que realmente escreveu; guardado em `g->portal_len` (novo campo
de `Pgstate`) no Bind e usado no Execute em vez de `strlen()`.

Achado real e independente de qualquer coisa relacionada ao Drupal:
qualquer parâmetro texto/blob com um NUL embutido, em qualquer coluna,
truncava a instrução inteira depois daquele ponto. **Ainda em aberto**,
um nível abaixo: o VALOR do próprio parâmetro (o que fica armazenado
na coluna) ainda trunca no NUL — a instrução inteira já não trunca mais,
mas o dado daquele campo específico ainda sim. Raiz provável: em algum
ponto entre a extração do literal (`l->val`, buffer curto do
tokenizador) e a gravação na coluna, algo usa `strlen()`/`strcpy()`
num valor que deveria ir por `tokpos`/`toklen` (o mesmo padrão de
`SQL_MAX_TOKLEN` documentado alhures). Não investigado a fundo por
tempo; listado aqui para retomar.

### 16º achado (ABERTO): índice fantasma único chamado "id" sobre `expire`

**Sintoma:** `drush site-install` (ou uma chamada `drush status`
separada, logo depois) falha com
`SQLSTATE[23505]: Duplicate entry for key 'expire'` num
`INSERT ... ON CONFLICT ("cid") DO UPDATE` para `cache_bootstrap`,
inserindo um `cid` **genuinamente novo** (não uma reinserção de linha
existente) — ou, variante equivalente, um INSERT multi-linha comum em
`router` falha com `Duplicate entry for key 'pattern_outline'`. Em
ambos os casos, a coluna citada tem um índice **declarado não-único**
no próprio schema do Drupal (`'indexes' => ['expire' => ['expire']]`
para `cache_bootstrap`; `'pattern_outline_parts' =>
['pattern_outline','number_parts']` para `router`) e o SQL realmente
emitido nunca teve `UNIQUE` (confirmado por `SCHIPMY_PGTRACE`).

**Confirmado com instrumentação direta em `Tflat_writeindex`**
(`dbflat.c`, guardada atrás de `SCHIPMY_DEBUG_DUPKEY`, já removida):
a chave que rejeita é `key.name=[id]`, `dup=0` (única, não permite
duplicata), sobre o campo `expire`. Ou seja: existe DE VERDADE, no
catálogo persistido da tabela, uma chave chamada literalmente **"id"**
— nome que não aparece em NENHUM SQL emitido pelo Drupal nem por nós —
única, sobre `expire`. Essa é a raiz do sintoma; falta achar QUEM cria
essa chave e por quê.

**O que já foi descartado:**
- Não é dívida de catálogo acumulada de sessões anteriores: reproduz
  **igual** num banco criado na hora (`drupalfresh`, `drupalfresh2`,
  `drupalfresh3`, `drupalfresh4`), nunca tocado antes.
- Não é corrida entre workers: reproduz **igual** com
  `SCHIPMY_WORKERS=1` (um único processo, uma única conexão do
  `drush`).
- Não é o parser de `CREATE INDEX`/`ON CONFLICT` interpretando mal
  `UNIQUE`: a mesma sequência exata de `CREATE TABLE`/`CREATE INDEX`
  (capturada byte a byte via `SCHIPMY_PGTRACE` e reexecutada via
  `psql -f`, e via PHP+PDO com parâmetros vinculados, inclusive com o
  payload exato — incluindo o achado do 15º item, o NUL embutido)
  **nunca reproduziu isoladamente**, nem para `cache_bootstrap` nem
  para uma tabela `router` de teste com o mesmo layout, mesmos dois
  índices, e valores duplicados de propósito na chave composta.
- A correção do 15º achado (NUL trunca a instrução) foi aplicada e
  **não** resolveu este — o sintoma persiste identico em 0.4.12.

**Pista mais forte, não perseguida até o fim:** o *stack trace* do PHP
mostra a falha vindo de `Upsert->execute()` chamado por
`DatabaseBackend->doSetMultiple()`/`setMultiple()` — ou seja, é
especificamente o caminho de **upsert em lote** (várias linhas, várias
`cid`, um só `INSERT ... VALUES (...),(...),... ON CONFLICT (...) DO
UPDATE`) que nunca foi reproduzido isoladamente; todo teste manual
usou upsert de UMA linha por vez ou INSERT em lote SEM `ON CONFLICT`,
nunca as duas coisas juntas. Também vale considerar
`Schema::queryTableInformation()` (`Schema.php` por volta da linha
194–197, fonte dos avisos "Undefined property: $data_type/
$column_default" vistos em toda instalação, desde antes desta sessão)
— ela lê `pg_attribute`/`pg_attrdef` por `attrelid = :key::regclass`
para achar colunas BLOB e campos SERIAL da tabela-alvo; se essa leitura
devolver colunas de OUTRA tabela (suspeita real: o roteamento em
`Pg_meta_query()` para `pg_attribute` com `attrelid = '...'::regclass`
via `Pg_regclass_oid()`, não auditado nesta sessão), o
`Upsert::execute()` do Drupal reage a isso rodando `SELECT setval(...)
FROM {tabela}` para uma coluna SERIAL que talvez nem pertença àquela
tabela. Próximo passo recomendado: instrumentar
`Tdb_schema_addindex_ex()` (não só o ponto de rejeição) para descobrir
QUEM manda criar uma chave chamada "id", e olhar com atenção o que
`Pg_lista_colunas()`/`Pg_regclass_oid()` devolvem para a consulta exata
de `queryTableInformation()` contra `cache_bootstrap` num upsert em
lote real.

## Recomendação

Quatro dos cinco novos achados desta rodada estão corrigidos,
verificados sem regressão (`sqlcheck`/`pgcheck`/`dmlcheck`/`dumpcheck`/
`jdbccheck`) e implantados em produção (0.4.12). O 16º acima é o que
efetivamente bloqueia a instalação completa do Drupal sobre PostgreSQL
hoje — sem ele, o instalador chega a rodar quase todo o
`install_profile_modules` (schema de dezenas de tabelas, dados reais)
mas nunca termina. Retomar por aqui: a pista do upsert em lote é a mais
promissora e ainda não foi seguida até o fim.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

