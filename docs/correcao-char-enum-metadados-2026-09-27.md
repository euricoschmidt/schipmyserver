> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# CHAR/ENUM: tipo do resultado no protocolo MySQL

27/09/2026 — pacote `0.5.8~glpiaudit37`.

## Correção

Colunas físicas CHAR, ENUM e SET eram anunciadas como VAR_STRING (253).
O MariaDB anuncia STRING (254) para essas colunas. Os valores dos dois
casos apontados pela auditoria eram iguais; a divergência estava na descrição
que o driver recebe.

Subconsultas escalares e MIN/MAX exigem distinguir os tipos de origem:
CHAR mantém STRING, enquanto ENUM/SET retornam VAR_STRING. Como esses três
tipos usam o mesmo armazenamento interno, a descrição de resultados consulta
a declaração SQL registrada no catálogo. Uma marca exclusiva do resultado
preserva CHAR tanto na resolução quanto no cálculo antecipado da subconsulta.
Ela não é gravada no campo físico. O protocolo MySQL usa uma flag interna
para emitir STRING, sem mudar o mapeamento PostgreSQL ou strings literais.

A leitura dessa declaração ocorre na construção da descrição do resultado,
nunca por linha retornada. Não há alteração do formato do banco, das chaves
ou do layout de estruturas públicas. Esta correção não demonstra ganho de
desempenho; não foi feita medição isolada do custo adicional de planejamento.

## Validação

Comparação de pacotes instalados em contêiner descartável no subspace:

- Matriz de 497 casos: **288 divergências no audit36 → zero no audit37**.
  Inclui CHAR, ENUM, SET, VARCHAR, collations unicode/bin, espaços finais,
  acentos, tabela vazia, NULL, alterações de valores, subconsultas simples,
  aninhadas e correlacionadas, MIN/MAX, DISTINCT e controles de expressões.
- Matriz JSON/TEXT: 222 casos sem divergências.
- Auditoria geral de 358 casos: 290 MATCH, 61 SAME_ERROR_CODE,
  seis SETUP_GAP e uma divergência de avisos; nenhum caso METADATA restante.
- Consultas preparadas: 40 verificações sem falhas, incluindo metadados e
  dados pelo protocolo binário para CHAR/ENUM, JSON e NULL.
- SQL: 851 verificações sem falhas. PostgreSQL: 333 sem falhas,
  com uma divergência previamente declarada.
- Agrupamentos/regressões: 405 verificações sem falhas, incluindo CHAR com
  tabulação entre o nome e o tamanho. ASan/UBSan/LSan: as mesmas 405
  verificações, sem diagnósticos de memória, comportamento indefinido ou
  vazamentos, com seis módulos da biblioteca instrumentados.

As matrizes comparam nomes, códigos de tipo e valores. Não certificam todos
os atributos do protocolo, como largura, charset e flags de ENUM/SET.
A representação de ENUM/SET ainda não valida a lista de valores permitidos;
esta alteração não implementa essa semântica.

Restam na auditoria os identificadores Unicode longos (dois casos),
DECIMAL(65), coluna gerada, views (dois casos) e avisos de REPEAT.

## Estado de instalação

`0.5.8~glpiaudit37` instalado e ativo em `10.100.2.53`. Produção
`10.100.2.171` não alterada. O contêiner descartável foi removido após a
coleta das evidências.

Backup frio conferido byte a byte:
`/var/backups/schipmyserver/glpi-before-char37-20260927`.
O pacote audit36 também foi preservado no diretório de backups.

No GLPI, as cinco comparações de atores coincidem com MariaDB, incluindo
as 9.269 linhas agregadas de chamados. Os hashes dos nomes de chamados
e dos nomes/sobrenomes de usuários permanecem iguais. CHECK TABLE retornou
OK para as quatro tabelas verificadas. O corpus mantém 9/11 equivalentes,
com as duas divergências de EXPLAIN previamente conhecidas. As cinco
consultas do benchmark funcional devolveram dados iguais; isso não prova
superioridade de velocidade.

SHA-256 do pacote:
`6c9e516fa2f70fc7540edab78aeace85932092bb6e6852306d15cfe078346116`.

Evidências: diretório da rodada (referência interna).
