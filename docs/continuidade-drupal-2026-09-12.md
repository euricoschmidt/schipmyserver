> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Retomada Drupal — 12/09/2026

Sessão retomada a partir do histórico local do Claude
`9b5c8f2a-4e01-4c26-b8e8-f2912cfb6b5f`. O pedido inicial de REDCap foi
substituído pelo WordPress; a etapa pendente é instalar Drupal, primeiro
por PostgreSQL e depois por MySQL, preservando as aplicações existentes.

## Ambiente de reprodução

No `subspace`, cópia independente de `/var/www/drupal` em
`/var/tmp/schip-drupal-20260912/app`. Cada execução cria um diretório
`run-XXXXXX`, banco vazio e namespace de rede com apenas loopback.
O servidor usado é o instalado pelo `.deb`, com suas bibliotecas privadas,
nas portas 23316/25416. Nenhum banco existente é usado pelos testes.
`server.log` e `drush.log` ficam no diretório de cada execução.

O mesmo Drupal completou a instalação sobre MariaDB real nesse ambiente
(`run-RMkwn7` e `run-JWI7wg`). A instrumentação temporária de ConfigFactory
e Config, usada apenas na cópia de teste, foi removida antes da validação final.

## Correções desta retomada

### 0.4.15 — SERIAL e diagnóstico de erro

Na 0.4.14, a instalação PG limpa parou ao inserir os usuários 0 e 1
(`run-kcdILf`). `sql_insert_uma` aplicava a regra MySQL de AUTO_INCREMENT
também ao PostgreSQL: zero explícito virava valor gerado e IDs explícitos
adiantavam a sequência. Agora o caminho PG só chama o gerador quando o
campo foi omitido ou recebeu DEFAULT. SERIAL/IDENTITY criados passam a
ter NOT NULL. Valores explícitos 0, negativos e positivos são preservados.

Também corrigido `sql_erro_gravacao`: um diagnóstico já produzido pela
instrução não pode ser substituído pelo código de erro antigo do storage.
Isso fazia uma violação de NOT NULL aparecer como duplicidade anterior.

Referência: [SERIAL no PostgreSQL](https://www.postgresql.org/docs/current/datatype-numeric.html#DATATYPE-SERIAL).
Teste real em 0.4.15 passou pelo usuário 0 e avançou até a rota
`entity.filter_format.edit_form` (`run-Hpz6yl`).

### 0.4.16 — CLIENT_FOUND_ROWS e cache de configuração

Causa reproduzida do `ThemeHandler::listInfo()` com `array_keys(null)`:
o Drupal liga CLIENT_FOUND_ROWS e usa `rowCount()` para decidir se deve
atualizar o cache. INSERT VALUES nunca preenchia `Tsql_result.matched`;
o servidor enviava OK com zero linhas mesmo tendo gravado a configuração.
`CachedStorage` mantinha a ausência antiga de `core.extension` em cache.

Agora INSERT informa 1; upsert que altera informa 2; upsert sem alteração
informa 1 com FOUND_ROWS e 0 sem ele. INSERT IGNORE não conta duplicatas
ignoradas. Testes pelo cliente MariaDB com a capability ligada/desligada
reproduziram seis falhas antes da correção e passaram depois.
Drupal MySQL passou do bootstrap e chegou à configuração final
(`run-wuJfDz`), onde revelou o problema de transação abaixo.

### 0.4.17 — metadados PG e bytea (pacote gerado, não instalado)

`pg_attribute` com `attrelid = '"public"."tabela"'::regclass` era
respondido com as sete colunas posicionais do psql, mesmo quando o cliente
pedia `column_name`, `data_type`, `column_default` e filtrava bytea/serial.
O caminho agora fornece essa projeção, o filtro e o DEFAULT nextval da
sequência real da tabela. A resolução aceita o nome qualificado inteiro.
Isso corrige a consulta usada por `Schema::queryTableInformation` do Drupal.
Não é um interpretador geral de todas as consultas possíveis a pg_catalog.

O formato binário OID 17 passava por um buffer escalar de 64 bytes e por
strlen. Agora bytea conserva o ponteiro e comprimento recebidos no Bind.
Separadamente, UPDATE de BLOB usava `value[256]` e strlen; agora decodifica
o recorte completo do literal, com comprimento explícito.
Testes com 4096 bytes, incluindo todos os valores de byte, aspas, barras e
NUL, verificam INSERT, UPDATE, upsert e valor vazio distinto de NULL.

### 0.4.18 — commit implícito de DDL no protocolo MySQL

A engine suporta DDL dentro de transações. No MySQL, o Drupal espera que
CREATE/ALTER/DROP/TRUNCATE confirmem a transação anterior. O servidor não
o fazia: o gerenciador do Drupal encerrava seu escopo lógico, mas PDO
continuava vendo transação ativa e recusava o próximo beginTransaction.

O protocolo MySQL confirma a transação antes dessas instruções e atualiza
IN_TRANS. PostgreSQL mantém seu caminho transacional. CREATE/DROP
TEMPORARY são excluídos desse tratamento; isto não adiciona suporte novo
a tabelas temporárias. O teste confere status, persistência do DML anterior,
sobrevivência da tabela após ROLLBACK e abertura da próxima transação.

## Verificação

- `pgcheck`: 311 verificações, zero falhas (0.4.20).
- `dmlcheck`: 117 verificações, zero falhas.
- `sqlcheck`: 788 verificações, zero falhas.
- `transwirecheck`: 61 verificações, zero falhas.
- `jdbccheck`: 28 verificações, zero falhas; `dumpcheck` concluiu com exit 0.
- Após instalar 0.4.15 e 0.4.16: Zabbix 412 hosts, Observium 37 dispositivos,
  WordPress 24 posts e GLPI 5 usuários, iguais ao baseline. Serviços
  schipmyserverd/zabbix-server/nginx ativos, WordPress e GLPI HTTP 200.

O relato anterior de índice fantasma `id` ainda não foi reproduzido nesta
retomada. Não há evidência suficiente para declarar corrigida sua causa.
A instalação MySQL em 0.4.18 terminou, mas com erros de menu: índice de
10 colunas recusado pelo catálogo físico limitado a 4. Não foi considerada
uma instalação aprovada.

### 0.4.19 — representação textual de BYTEA

O PDO do Drupal instalado usa ATTR_EMULATE_PREPARES=TRUE. PARAM_LOB chega
como literal hexadecimal PostgreSQL. INSERT e UPDATE agora decodificam
BYTEA hexadecimal e escape/octal, recusando representação inválida.
O Bind binário é convertido para essa mesma representação sem truncamento.
Teste real `run-hrGxnN` avançou até a ausência da rota de filter_format.

### 0.4.20 — catálogo com 32 colunas de índice e migração autorizada

`s_index` passou de 93 para 205 bytes. `Tkey` também mudou de tamanho:
biblioteca, SQL, administrador e servidor foram recompilados do zero.
O catálogo, parser, metadados PG e backup preservam até 32 colunas. PKs
maiores que o grupo nativo de 4 usam o catálogo de índices nomeados.
Backup binário passa a v5; o leitor mantém suporte a v3/v4.
`indexmodelcheck`: 103 verificações, incluindo backup/restauração com
índice único de 10 colunas e distinção pela última coluna.

`scripts/schip-index32.py` converte somente uma cópia offline, valida hashes
dos demais arquivos e preserva links de slots excluídos. Teste de conversão
inclui flags de largura, prefixos, fonte imutável e recusas de formato/sujeira.
O preinst recusa catálogo antigo de índice mesmo com o escape legado ligado.

Migração no subspace em 12/09/2026 às 14:36–14:37 UTC: auditoria da origem
e da cópia convertida encontrou **20 bancos, 1.289 tabelas**, contagens
idênticas antes da troca. O pacote novo foi instalado com serviço mascarado;
a cópia foi validada em namespace de rede antes de ocupar a raiz ativa.
Pastas históricas não conectáveis ficaram no backup e na raiz original.
A pasta `zabbix_pg.antes-de-zerar-20260904-2301` é enumerada por SHOW DATABASES,
mas a conexão é recusada; a auditoria precisou excluí-la explicitamente.
As tentativas anteriores pararam na auditoria e religaram a 0.4.19.

- Backup integral e configuração: `/var/backups/schip-index32-20260912-143645`.
- Raiz original: `/var/lib/schipmyserver.pre-index32-20260912-143645`.
- Auditorias comparadas: `before.json` e `after.json` no diretório do backup.
- SHA256 do .deb 0.4.20: `c4971884295ee740325303aec3439ce30f123ca23aef16d2b664d73b8b585f6b`.
- Após troca: Zabbix 412 hosts, Observium 37 devices, WordPress 24 posts,
  GLPI 5 usuários; serviços ativos e HTTP 200 em WordPress/GLPI.

Rollback exige parar o serviço e restaurar **juntos** pacote 0.4.19 e raiz
original. Nunca abrir catálogo v3 com o pacote antigo. Após novas gravações
em produção, voltar ao snapshot perderia essas gravações; exige reconciliação.
Na 0.4.20 o Drupal público ainda não havia sido trocado; a instalação PG
continuava falhando na persistência da tabela router, corrigida abaixo.

### 0.4.21 — CREATE TABLE dentro de transação realmente persiste

Reprodução independente do Drupal: BEGIN, CREATE TABLE, INSERT, COMMIT,
SELECT. A linha era visível antes do COMMIT, mas a tabela desaparecia na
recarga do catálogo. `Tdb_write` tratava todo recid explícito como UPDATE;
ao ampliar `sets/table`, tentava ler uma imagem anterior inexistente e
recusava a escrita. `Tdb_write_dataset` ignorava o erro. A tabela ficava
somente no descritor em memória.

O undo agora distingue inserções com recid explícito (inclusive slots
excluídos) de atualizações. As gravações do dataset propagam falhas.
Testes cobrem COMMIT, recuperação por SAVEPOINT, ROLLBACK, reutilização
de slot e preservação da tabela vizinha. Não se afirma que isto explique
todo o relato anterior de índice fantasma: essa causa histórica permanece
sem reprodução específica.

- `pgcheck`: 319 verificações, zero falhas.
- `transcheck`: 43; `transwirecheck`: 61; `indexmodelcheck`: 103, zero falhas.
- Backup v4 gerado pelo administrador do pacote 0.4.19 foi restaurado
  pela biblioteca nova, preservando dados e índice único composto.
- SHA256 .deb 0.4.21: `7779740e5883d6303c6ede1bc0dda2d89ccc9f0339c8438242c4d6f1f30f9382`.
- Instalado no subspace; verificações das aplicações existentes passaram.

**Drupal PG limpo aprovado:** `run-5Vjrik`, Drupal 11.4.6, instalação completa,
bootstrap Successful, cache:rebuild completo, rota de filter_format válida,
65 menus e índice de pais com as 10 colunas. Instrumentação de diagnóstico
removida antes desta execução. **MySQL aprovado na 0.4.20:** `run-rzHkr9`,
mesmos testes de inicialização, cache, rota, menus e índice de 10 colunas.

## Resultado final — Drupal publicado em PostgreSQL

`https://drupal.schip.com.br` serve Drupal **11.4.6**, driver **pgsql**, banco
novo **drupal_pg** no SchipMyServer **0.4.21** (127.0.0.1:5416). O banco
anterior `drupal` foi preservado. A instalação foi preparada em outro
diretório e validada antes da troca do diretório servido pelo Nginx.

Verificação no endereço público, com certificado HTTPS validado:

- Página inicial e `/user/login`: HTTP 200.
- Login administrativo e página autenticada com acesso à edição do usuário: OK.
- Drush: bootstrap Successful, driver pgsql; cache reconstruído após a mudança
  de diretório. A prévia já havia verificado rota de filter_format e 65 menus.
- MySQL repetido na **mesma 0.4.21**: `run-Bis4cU`, instalação, bootstrap,
  reconstrução de cache, rota, menus e índice de 10 colunas aprovados.
- Verificação final de WordPress, GLPI, Zabbix e Observium manteve o baseline;
  schipmyserverd, zabbix-server e nginx ativos, WordPress/GLPI HTTP 200.

Instalação anterior completa: `/root/drupal-pg-20260912-144936/app-before`.
Credenciais novas (admin e banco), **arquivo privado no subspace**:
`/root/drupal-pg-20260912-144936/credentials`. Senhas não foram incluídas
neste documento. Logs da preparação, cache, prévia e publicação ficam no
mesmo diretório e em `/var/tmp/schip-drupal-public-switch.log`.

A aprovação cobre instalação, cache, rotas, menus e autenticação; não é
certificação de todos os módulos ou cargas de produção do Drupal. Próximas
ferramentas devem manter a mesma reprodução isolada e aceitação pelo pacote.

## Atualização do host observium — 12/09/2026

Autorizada pelo usuário após confirmar que apenas o subspace estava na
versão nova. Observium passou de **0.3.99 para 0.4.21**, pelo mesmo pacote
validado no subspace. O binário do pacote antigo foi comparado ao instalado
antes da manutenção para assegurar uma recuperação com a versão correta.

Serviço parado e mascarado durante a operação. Backup integral e conversão
em diretório separado; pacote novo instalado mantendo a produção parada.
Auditorias SQL da origem e da cópia convertida em namespaces de rede:
**1 banco, 132 tabelas, contagens idênticas**. Só depois foi trocada a raiz
ativa e iniciado o serviço. Catálogo de índices confirmado em 205 bytes.

Verificação final: **38 dispositivos, 1.876 portas**, schipmyserverd/nginx
ativos e aplicação HTTP 200 em `observium.vsp.local` (Host do Nginx local).

- Backup integral, configuração, pacote 0.3.99 e auditorias:
  `/var/backups/schip-index32-20260912-150455` no host observium.
- Raiz original preservada:
  `/var/lib/schipmyserver.pre-index32-20260912-150455`.
- Scripts executados arquivados em `procedure/` dentro do backup.
- Log da operação: `/var/tmp/schip-observium-index32.log`.

Para recuperação, pacote e catálogo antigos precisam ser restaurados juntos,
com o serviço parado. O snapshot não contém gravações feitas após a troca.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

