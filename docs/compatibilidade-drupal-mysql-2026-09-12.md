> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Compatibilidade Drupal 11 + protocolo MySQL (2026-09-12)

Continuação da mesma sessão que instalou Drupal 11 contra o protocolo
PostgreSQL (ver `compatibilidade-drupal-postgresql-2026-09-12.md`).
Mesma instância Drupal (`/var/www/drupal`), mesmo host `subspace`, banco
`drupal` reaproveitado (mesma base física por trás dos dois protocolos —
`schipmyserver` é um único motor SchipDB com duas portas). Dois achados
reais corrigidos, um terceiro achado real e deixado aberto.

## 1º achado (CORRIGIDO, 0.4.13): `SET sql_mode = 'ANSI,TRADITIONAL'` sempre recusado

O driver `mysql` do Drupal (`Connection.php`) manda esse `SET` como
**init_command padrão em toda conexão nova** — não é algo específico do
instalador, é o primeiro comando que qualquer conexão Drupal executa.
`My_sql_mode_set()` (`myintro.c`) só reconhecia modos INDIVIDUAIS
(`ANSI_QUOTES`, `STRICT_TRANS_TABLES`, etc.); `ANSI` e `TRADITIONAL` são
**modos combinados** do MySQL real (cada um expande pra vários modos de
uma vez) e caíam no `goto invalid`, recusando com 1231 antes de
QUALQUER outra coisa rodar.

Corrigido expandindo os dois modos combinados nos flags já suportados:
- `ANSI` → `PIPES_AS_CONCAT | ANSI_QUOTES | ONLY_FULL_GROUP_BY`
- `TRADITIONAL` → `STRICT_TRANS_TABLES | ERROR_FOR_DIVISION_BY_ZERO`

(sub-modos sem flag correspondente no léxico — `REAL_AS_FLOAT`,
`IGNORE_SPACE`, `NO_ZERO_IN_DATE`, `NO_ZERO_DATE` — são aceitos em
silêncio, mesmo tratamento que `NO_ENGINE_SUBSTITUTION` já tinha.)

Importante: `ANSI_QUOTES` faz parte do `ANSI` combinado, e o Drupal usa
identificador entre aspas duplas (`"tabela"`, `"coluna"`) no SQL que
gera para MySQL também — sem aceitar o `SET`, nem esse detalhe
funcionaria depois.

## 2º achado (CORRIGIDO, 0.4.14): `JSON_TYPE()` inexistente barra o requisito de banco

`Drupal\Core\Database\Connection::hasJson()` roda `SELECT
JSON_TYPE('1')` para confirmar que o banco suporta o tipo JSON — parte
do checklist de requisitos (`install_verify_requirements`), rodado
sempre, driver `mysql` ou `pgsql`. O lado PostgreSQL já tinha ganho
`json_typeof` (mesmo propósito, nome do PostgreSQL real) numa sessão
anterior; o nome do MySQL real, `JSON_TYPE`, nunca tinha sido
adicionado — `funcao desconhecida: 'JSON_TYPE'`, instalação recusada
antes de qualquer DDL.

Corrigido adicionando `FN_JSON_TYPE` (`dbsql.c`), reaproveitando a mesma
lógica de `json_typeof`, com os nomes de tipo em MAIÚSCULO do MySQL
real (`OBJECT`, `ARRAY`, `STRING`, `BOOLEAN`, `NULL`) — a única
simplificação é não distinguir `INTEGER` de `DOUBLE` pra número (a
árvore JSON interna não guarda essa distinção); o único uso real
conhecido (`hasJson()`) só confere se a consulta RODA, nunca o texto
devolvido.

## 3º achado (ABERTO): `ThemeHandler::listInfo()` — `array_keys(null)` logo após `install_verify_database_ready`

**Sintoma:** com os dois achados acima corrigidos, `drush site-install
standard --db-url='mysql://...'` chega a criar `key_value`/`config`
(as duas primeiras tabelas, config bootstrap) e falha logo depois com:

```
TypeError: array_keys(): Argument #1 ($array) must be of type array,
null given in array_keys() (line 70 of
.../Drupal/Core/Extension/ThemeHandler.php)
```

`ThemeHandler::listInfo()` faz
`array_keys($this->configFactory->get('core.extension')->get('theme'))`
— `get('theme')` devolveu `null`, ou seja: a config `core.extension`
não tinha NENHUM dado no momento desta chamada (não é "tem `theme`
vazio", é "não tem config nenhuma"). Isso é justamente o estado
ESPERADO logo no início de uma instalação do zero — a config só é
GRAVADA (`INSERT INTO "config" ... 'core.extension' ...`) DEPOIS dessas
leituras, conforme o rastro de consultas (`SCHIPMY_MYTRACE=1`): quatro
`SELECT "data" FROM "config" WHERE ... 'core.extension'` antes do
`INSERT ... ON DUPLICATE KEY UPDATE` que a semeia. Em MySQL/PostgreSQL
reais essa mesma sequência não derruba a instalação — algo tem que
tratar esse "ainda não existe" antes de chegar no `ThemeHandler`, e não
está tratando aqui.

**Reproduzido de forma consistente** (não é falha isolada): banco
`drupal` limpo do zero via protocolo MySQL, `settings.php`/`sites/
default/files` removidos antes de cada tentativa (afastando cache de
arquivo como causa), falhou identicamente em TODAS as tentativas desta
sessão pelo protocolo MySQL.

**Diferença notável com o lado PostgreSQL:** o mesmíssimo sintoma (erro
idêntico, mesma linha de código) apareceu UMA VEZ na primeiríssima
tentativa da sessão anterior (protocolo PostgreSQL) e nunca mais depois
de limpar `settings.php`/`files` — ou seja, do lado PG parece mesmo ser
um artefato de estado de arquivo local. Do lado MySQL, a mesma limpeza
não resolveu: é reproduzível. Isso sugere uma divergência real entre
como os dois dialetos respondem a alguma consulta específica dessa
janela (checagem de existência de tabela via `information_schema`,
formato da resposta de um `SELECT` sem linhas, ou o próprio `INSERT ...
ON DUPLICATE KEY UPDATE` que semeia a config) — não investigado a
fundo por tempo.

**Não investigado ainda, mas provável ponto de partida:** comparar,
consulta a consulta, o rastro `SCHIPMY_MYTRACE=1` desta tentativa
contra um rastro `SCHIPMY_PGTRACE=1` equivalente (mesma sequência desde
`install_verify_database_ready`) para achar a PRIMEIRA divergência real
de comportamento entre os dois protocolos nesta janela — não
necessariamente uma consulta ausente, pode ser um formato de resposta
diferente (tipo de coluna, presença de linha vs ausência) para a MESMA
pergunta.

## Recomendação

Dois bugs reais de compatibilidade MySQL corrigidos e implantados
(0.4.13, 0.4.14) — o primeiro bloqueava LITERALMENTE toda conexão
Drupal via MySQL (o init_command falhava sempre), o segundo bloqueava
o checklist de requisitos. O terceiro achado acima é o bloqueio atual;
ainda não foi investigado com o mesmo nível de profundidade que os
achados do lado PostgreSQL (dado o tempo já gasto na sessão). Retomar
por aqui numa próxima sessão: comparar traces MySQL vs PostgreSQL desde
`install_verify_database_ready`.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

