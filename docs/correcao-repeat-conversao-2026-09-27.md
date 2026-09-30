> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# REPEAT: conversão, avisos e descrição do resultado

27/09/2026 — pacote `0.5.8~glpiaudit38`.

## Problemas corrigidos

A auditoria classificava `repeat_rounding` como divergência de avisos, mas
o caso também apresentava códigos de tipo incorretos. A investigação ampliada
encontrou uma diferença nos próprios valores: `REPEAT('x',2.5e0)` devolvia
`xxx`, enquanto MariaDB devolve `xx`. DOUBLE arredonda empates para o inteiro
par; DECIMAL arredonda 2,5 para 3. Essa distinção agora é preservada.

A conversão da contagem foi centralizada e usada tanto no dimensionamento
do resultado constante quanto na execução. Por isso, `REPEAT('x','2.5')`
gera os dois avisos de conversão esperados; sobre tabela vazia há somente
o aviso de dimensionamento. Espaços finais geram Note, não Warning. A
conversão também ocorre quando o texto a repetir é vazio ou NULL.

Contagens constantes decimais, textuais e expressões aritméticas simples
agora dimensionam o resultado. Somente expressões comprovadamente constantes
e conversões explicitamente permitidas são avaliadas nessa etapa; colunas,
rotinas e funções voláteis não são executadas para descobrir o tamanho.

A descrição de REPEAT considera caracteres Unicode e escolhe VAR_STRING,
BLOB, MEDIUM_BLOB ou LONG_BLOB conforme a largura máxima. A marca usada nos
resultados maiores sobrevive a subconsultas escalares. A análise interna de
tipo das subconsultas não publica avisos como se fosse uma execução adicional.

Não há mudança nas chaves, no formato físico do banco ou no layout de
estruturas públicas. A marca `Tvar_sql_result_repeat` existe na descrição
sintética. Esta rodada corrige compatibilidade; não comprova ganho de
velocidade nem superioridade geral sobre MariaDB.

## Verificações

- Pacotes instalados em contêiner descartável no subspace: matriz de
  **226 casos, com 208 divergências no audit37 e zero no audit38**.
  Compara valores, nomes, códigos de tipo, quantidade, nível, código e texto
  dos avisos. Inclui reexecução, tabela vazia, NULL, strings vazias, espaços,
  acentos, DECIMAL/DOUBLE, contagens em colunas, subconsultas e limites de
  tamanho. Valores longos são comparados por comprimento e SHA-256.
- Matrizes anteriores: CHAR/ENUM 497/0 e JSON/TEXT 222/0.
- Consultas preparadas: 44 verificações sem falhas, incluindo troca de tipo
  e leitura integral de REPEAT nos limites de tamanho.
- SQL: 851/0. PostgreSQL: 333/0 e uma divergência previamente declarada.
- Agrupamentos/regressões: 428/0.
- ASan/UBSan/LSan: 428/0, sem diagnósticos de memória, comportamento
  indefinido ou vazamentos, com seis módulos da biblioteca instrumentados.
- Auditoria geral de 358 casos: 291 MATCH, 61 SAME_ERROR_CODE e seis
  SETUP_GAP. Não restam casos WARNINGS ou METADATA nessa matriz.

A matriz usa utf8mb4 e não certifica toda combinação de charset, expressão
SQL ou atributos do protocolo. Funções constantes fora da lista permitida
mantêm dimensionamento conservador. Avisos e limites para contagens
extremamente grandes não foram certificados nesta rodada.

## Estado

`0.5.8~glpiaudit38` instalado e ativo no laboratório `10.100.2.53`.
Produção `10.100.2.171` não alterada. As seis pendências da auditoria são identificadores
Unicode longos (dois casos), DECIMAL(65), coluna gerada e views (dois casos).

Backup frio conferido byte a byte:
`/var/backups/schipmyserver/glpi-before-repeat38-20260927`.
O pacote audit37 foi preservado no diretório de backups. O contêiner
descartável foi removido depois da coleta das evidências.

GLPI: cinco comparações de atores equivalentes ao MariaDB, incluindo as
9.269 linhas agregadas de chamados. Os hashes dos nomes de chamados e de
usuários coincidem. CHECK TABLE retornou OK nas quatro tabelas verificadas.
O corpus mantém 9/11 equivalentes, com duas diferenças conhecidas de EXPLAIN.
As cinco consultas do benchmark funcional retornaram dados iguais; esses
resultados não constituem medição comparativa de velocidade.

SHA-256 do pacote:
`18affa3dd8d7e70af824e7444fdbd68743b628d47d4bc95ba59aa49c455c19e6`.

Evidências: diretório da rodada (referência interna).
