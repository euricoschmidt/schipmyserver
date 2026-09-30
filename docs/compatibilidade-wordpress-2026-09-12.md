> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Compatibilidade WordPress — 12/09/2026

Instalação real do WordPress (core, sem plugins) em `wordpress.schip.com.br`
(subspace), banco `wordpress` no schipmyserver via protocolo MySQL, nginx +
PHP 8.4-fpm + php-fpm socket, TLS com o certificado wildcard já existente.
Mesmo espírito da verificação anterior de GLPI: instalar de verdade, navegar,
e corrigir o que quebrar — não apenas ler documentação.

## Três defeitos reais corrigidos, agora em produção (0.3.98)

| Prioridade | Caso | Antes | Depois |
|---|---|---|---|
| Crítica | `COUNT`/`SUM`/`AVG`/`MIN`/`MAX`/`GROUP_CONCAT` como nome de coluna (`wp_term_taxonomy.count`) | `CREATE TABLE` inteiro falhava com "coluna esperada" — a tabela de taxonomia (categorias/tags) nunca era criada | Aceito: só viram token de agregação quando seguidos de `(` |
| Alta | `SELECT SQL_CALC_FOUND_ROWS ... LIMIT n` + `SELECT FOUND_ROWS()` | Erro de sintaxe (`FROM esperado`) em toda lista paginada (posts, comentários, admin) | Suportado; `FOUND_ROWS()` devolve o total sem o `LIMIT` |
| Média | `INSERT IGNORE INTO ...` (usado pelo WordPress como mutex de baixo nível antes de rotinas em lote) | Erro de sintaxe | Chave duplicada vira 0 linhas afetadas, sem erro; qualquer outro motivo de falha continua abortando |

### 1. COUNT/SUM/AVG/MIN/MAX/GROUP_CONCAT como identificador

Nenhuma dessas palavras é reservada no MySQL — são nomes de função, livres
como coluna/tabela/alias. O lexer (`sql_kw[]` em `dbsql.c`) as tratava como
token fixo de agregação sempre, sem exceção. Corrigido com espiada de um
caractere: só viram `TK_COUNT`/`TK_SUM`/... quando o próximo caractere não
espaço é `(`; caso contrário caem para `TK_IDENT`, igual a qualquer outro
nome. `SELECT SUM(count) FROM t` — a função de verdade e a coluna literal
chamada `count` — testado e funcionando nos dois papéis na mesma consulta.

### 2. SQL_CALC_FOUND_ROWS / FOUND_ROWS()

Não existia em nenhum dos dois (nem o parser reconhecia o modificador, nem
`FOUND_ROWS()` era uma função conhecida). Implementado:

- Parser aceita `SQL_CALC_FOUND_ROWS` logo após `SELECT`, antes ou depois de
  `DISTINCT` (as duas ordens que o MySQL aceita).
- Sem `LIMIT`, o total já é o próprio resultado — sem custo extra.
- Com `LIMIT`, o executor tem vários pontos de parada antecipada (índice,
  top-N, agrupamento) que cortam a varredura assim que `LIMIT` bate; não há
  contador parcial para reaproveitar. A forma correta implementada foi rodar
  o MESMO plano uma segunda vez ignorando `LIMIT`/`OFFSET`, e usar a contagem
  dessa segunda passada — o mesmo executor de sempre, sem duplicar lógica de
  varredura.
- `FOUND_ROWS()` é estado por conexão (`Srvconn.found_rows`), mesmo padrão
  já usado por `LAST_INSERT_ID()`.
- Testado com `SELECT` simples, com `JOIN`, e sem `SQL_CALC_FOUND_ROWS`
  (nesse caso `FOUND_ROWS()` devolve a contagem do próprio result set, como
  o MySQL documenta).

### 3. INSERT IGNORE

Também não é palavra reservada; reconhecida por texto logo após `INSERT`.
Escopo deliberadamente estreito: só perdoa **chave duplicada** (o
`Tdb_err_dupkey` que o índice já classifica) virando 0 linhas afetadas, tupla
por tupla (inclusive em `INSERT ... VALUES (...),(...),(...)` — cada tupla é
avaliada e ignorada independentemente das outras). Qualquer outro motivo de
falha (NOT NULL, tipo, FK) continua abortando o comando inteiro. O MySQL
real também rebaixa alguns erros de dado (NOT NULL, truncamento) para aviso
sob IGNORE — isso não foi implementado; é a lacuna documentada abaixo.

## Verificação

- `make sqlcheck` (788/788), `make dialetocheck` (502/506, mesmas 4
  divergências de sempre), `make joinncheck` (27/27 contra MariaDB real),
  `make dmlcheck` (99/99), `make lexcheck` (ajustado para a nova semântica
  contextual — ver abaixo) — todos sem regressão nova.
- Reprodução isolada de cada defeito (fora do WordPress) antes e depois da
  correção, incluindo o caso de auto-junção (`SELECT ... SQL_CALC_FOUND_ROWS
  ... JOIN ...`) e o `INSERT IGNORE` multi-tupla.
- Instalação completa do WordPress via `wp-cli` (`wp core install`), depois
  de corrigido: `wp_term_taxonomy` criada, homepage, post avulso, arquivo de
  categoria, paginação (`/page/2/`), busca, feed RSS, sitemap.xml, login e
  painel administrativo — todos HTTP 200, **zero linhas em `debug.log`**
  nesses caminhos.
- Pacote `.deb` (0.3.97 → 0.3.98) implantado em produção no subspace
  (mesmo host que já roda Zabbix/Observium/GLPI); dados de referência
  conferidos iguais antes/depois (`zabbix.hosts`=412, `observium.devices`=37).

### Achado à parte, não corrigido pela sessão de PostgreSQL

`make check` (suíte via `mytest`, MariaDB Connector/C) está com o login
recusado (`Access denied for user 'teste'`) já no `main`, sem nenhuma
mudança desta sessão — isolado com `git stash` das quatro alterações feitas
aqui (`myintro.c`, `myproto.h`, `schipmyserverd.c`, `test/lextest.c`) e o
mesmo erro reproduz identico. Pré-existente, não investigado a fundo (fora
do escopo desta verificação).

### Achado à parte, serviço não relacionado

`zabbix-server.service` (a instância que fala o dialeto PostgreSQL, banco
`zabbix_pg`, usuário `zbxpg`) estava em auto-restart desde as 23:49
(11/09), _antes_ do primeiro deploy desta sessão (23:52 em diante): "SELECT
command denied to user 'zbxpg'@''" seguido de "cannot use database
'zabbix_pg': database is not a Zabbix database". Não investigado — não é
efeito colateral desta mudança, e o host de referência (o Zabbix original
via MySQL) segue saudável.

## O que fica de fora (lacunas conhecidas, não corrigidas)

- **`DELETE a, b FROM t1 a, t2 b WHERE ...` (multi-tabela).** O parser de
  `DELETE` só aceita a forma de uma tabela (`DELETE FROM t [WHERE ...]`);
  o mesmo vale para `UPDATE` (sem `JOIN`). O WordPress usa a forma
  multi-tabela em exatamente um lugar do núcleo, mas ele roda toda hora
  (cron de limpeza de transients expirados — `delete_expired_transients`,
  acionado no carregamento do painel administrativo e no wp-cron
  periódico). Efeito prático: transients expirados nunca são removidos —
  `wp_options` cresce sem limite ao longo do tempo, sem quebrar o site.
  Não é um defeito pequeno de sintaxe; implementar direito exige um
  executor de `DELETE` com JOIN (por ora inexistente para nenhum comando de
  escrita), não só o parser.
- **Site Health (painel administrativo) devolve avisos PHP.** Uma
  consulta a `information_schema.TABLES ... TABLE_NAME IN (...) GROUP BY
  TABLE_NAME` (para estimar tamanho de `wp_comments`/`wp_options`/
  `wp_posts`/`wp_terms`/`wp_users`) devolve menos linhas que tabelas
  pedidas — o PHP recebe `array key`s faltando. Cosmético (card de
  diagnóstico do painel), não testado a fundo; possivelmente a mesma
  família de limitação do filtro de `IN (...)` sobre `information_schema`
  já registrada na auditoria do GLPI (substring em vez de igualdade de
  predicado).
- INSERT IGNORE não rebaixa NOT NULL/truncamento a aviso (só perdoa chave
  duplicada — ver acima).
- `ROW_COUNT()` não é reconhecido (achado incidental ao testar IGNORE,
  fora do escopo do WordPress; o WordPress core não o usa).
- Collation binária (`utf8mb4_bin`, decisão deliberada — ver
  [[collation_binaria]] na memória do projeto): comparação/ordenação de
  texto que misture caixa ou acento diverge do MariaDB/MySQL real. Não
  testado a fundo contra o WordPress especificamente (o core raramente
  depende disso; um tema/plugin que ordene por título com acentos pode
  divergir).

## Nomes/senhas de teste (subspace)

Banco `wordpress`, usuário `wordpress`@`localhost`/`127.0.0.1`, senha
`WpSubspaceSenha2026`, `wp-config.php` em `/var/www/wordpress`. vhost nginx
em `/etc/nginx/sites-available/wordpress.schip.com.br.conf` (mesmo modelo do
GLPI, TLS com o certificado wildcard `*.schip.com.br`). Usuário admin do
WordPress: `admin` / `AdminSchip2026!`.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

