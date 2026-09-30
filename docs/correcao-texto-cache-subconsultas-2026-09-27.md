> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# JSON/TEXT: metadados e valores obsoletos em subconsultas

27/09/2026 — pacote `0.5.8~glpiaudit36`.

## Correções

A divergência `json_scalar` vinha da descrição do resultado: a consulta
direta de JSON anuncia BLOB (252), mas a subconsulta escalar anuncia LONG_BLOB
(251) no MariaDB. O servidor emitia 252 em ambos os casos.

A descrição sintética agora conserva a categoria e a largura declarada de
JSON e TEXT. MIN/MAX também preservam esses atributos da coluna de origem.
Uma marca interna na descrição da coluna permite ao protocolo MySQL escolher
o subtipo BLOB para resultados sintéticos, sem mudar o código da coluna
física nem o comportamento de funções como GROUP_CONCAT. A seleção acontece
pela declaração, inclusive quando a tabela está vazia ou o valor é NULL.
Não há migração do banco nem mudança de layout de estruturas públicas.

Os testes repetidos encontraram um erro de dados adicional: o cálculo prévio
de subconsultas transformava seus nós em literais, mas a guarda do cache
rejeitava apenas nós ainda classificados como subconsulta. Assim,
`SELECT (SELECT MIN(v) FROM t)` executado com `t` vazia podia guardar NULL e
continuar devolvendo NULL depois de um INSERT. COUNT e EXISTS também podiam
conservar resultados antigos.

A guarda agora reconhece os nós que ainda carregam a origem SELECT/EXISTS,
mesmo depois de se tornarem literais. Esses valores pertencem à execução
atual e não são armazenados no cache de planos. Os demais planos mantêm
suas regras anteriores de cache. Isso corrige um reaproveitamento indevido
de resultados, não uma falha de bloqueio de chave.

## Validação

- Pacotes audit35 e audit36 instalados em ambiente descartável: matriz de
  **222 casos**, passando de **112 divergências para zero**.
- Compara dados, nomes e códigos de tipo. Cobre JSON, LONGTEXT, MEDIUMTEXT,
  TEXT e VARCHAR, tabelas vazias, NULL, texto com espaços, UTF-8, atualizações,
  subconsultas aninhadas e correlacionadas, MIN/MAX, COUNT e EXISTS. Inclui
  controles para literal textual e GROUP_CONCAT.
- Protocolo binário: **29 verificações, zero falhas**. O mesmo prepared
  statement retorna JSON com espaços preservados, NULL e ausência de linha,
  mantendo LONG_BLOB na descrição.
- SQL: **851/0**. PostgreSQL: **333/0**, com uma divergência já declarada.
  groupstress: **361/0**, incluindo metadados pelo callback e reutilização
  das mesmas consultas depois de INSERT/DELETE.
- ASan/UBSan/LeakSanitizer: **361/0**, sem diagnósticos, instrumentando dbsql,
  dbschema, dbflat, dbvar, dbschip e dbcollation.
- Auditoria geral de 358 casos: **288 MATCH + 61 SAME_ERROR_CODE**.
  `json_scalar` passou a MATCH; restam **9 pendências**: dois METADATA
  (`char_spaces`, `enum`), seis SETUP_GAP e um WARNINGS.

## Limites

A matriz verifica nomes e códigos de tipo; não afirma equivalência de todos
os campos do descritor no protocolo. CHAR/ENUM continuam pendentes. Não há
alegação de suporte completo a toda expressão JSON ou a todos os tipos TEXT.

Consultas com subconsultas precalculadas deixam de reaproveitar esse plano
congelado. Pode haver custo adicional de planejamento, necessário para não
devolver dados obsoletos. Não se afirma ganho de desempenho nesta etapa.

## Instalação e evidências

Audit36 instalada e ativa no laboratório `10.100.2.53`; produção intacta.
Backup frio conferido por `diff -qr`:
`/var/backups/schipmyserver/glpi-before-text36-20260927`, com pacote audit35
preservado no diretório pai. Sem migração DDL.

Após instalar, as cinco comparações de responsáveis continuam iguais,
incluindo os 9.269 chamados. Os hashes integrais dos nomes coincidem com
MariaDB e CHECK TABLE retorna OK nas quatro tabelas acompanhadas. Corpus
real permanece 9/11, com duas divergências de EXPLAIN já declaradas; as cinco
consultas focadas retornam dados iguais.

Teste reproduzível: `make textmetadatacheck`, com servidores de teste
descartáveis e as variáveis de porta/socket de `planreviewcheck`.

Evidências (referência interna).

SHA256 do pacote audit36:
`f3b246ab083d8d1bc3e75519f01aed3350c3b71843361c33512ff5fb59c21eae`.
