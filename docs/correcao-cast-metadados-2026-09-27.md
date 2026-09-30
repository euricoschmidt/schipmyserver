> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# CAST: tipo anunciado e avisos de conversão

27/09/2026 — pacote `0.5.8~glpiaudit35`.

## Correções

`SELECT CAST('2.5' AS SIGNED)` já retornava o valor 2, mas anunciava o tipo
MySQL 8 (inteiro de 64 bits), enquanto MariaDB anuncia 3 (32 bits). Para
literais textuais, a escolha depende da largura declarada em caracteres:
menos de dez caracteres permite LONG; dez ou mais conserva LONGLONG.
Não se escolhe pelo valor convertido: `'0000000001'` continua sendo 64 bits.
NULL literal também recebe o tipo de 32 bits nesse CAST.

O cálculo usa a contagem de caracteres UTF-8 do literal e não executa a
conversão durante a geração dos metadados. Assim não duplica avisos e não
introduz avaliação de funções com efeitos colaterais. A regra fica restrita
ao dialeto MySQL e a CAST AS SIGNED de literais textuais/NULL; não altera
o cálculo numérico, os tipos armazenados nem o dialeto PostgreSQL.

A validação ampliada encontrou e corrigiu três diferenças nos diagnósticos:

- Estouro acima do intervalo de 64 bits emitia uma nota adicional de
  complemento negativo. Agora o caso de overflow mantém somente o aviso
  de conversão correspondente; o complemento válido de um unsigned de
  64 bits ainda pode gerar sua nota.
- Espaços finais depois de dígitos passam a emitir Note 1292, como MariaDB.
- A prévia do valor nos avisos usa até 128 bytes, com reticências e corte
  em fronteira UTF-8. Caracteres de quatro bytes são representados por `?`,
  como nos diagnósticos utf8mb3 da referência. Antes, textos longos podiam
  cortar um caractere e causar `UnicodeDecodeError` no cliente ao consultar
  SHOW WARNINGS.

## Testes

- Matriz de conversão instalada: **66 casos**, passando de **42 diferenças
  na audit34 para zero na audit35**. Compara dados, nomes, códigos de tipo,
  quantidade de avisos e suas linhas completas. Inclui execução repetida,
  limites de largura, UTF-8, overflow, sinais e dois avisos na mesma consulta.
- A matriz limpa previamente os diagnósticos por uma leitura de tabela.
  MariaDB pode conservar avisos antigos depois de algumas consultas sem
  tabela; esse comportamento histórico não é confundido com os avisos
  produzidos pelo caso que está sendo medido.
- Protocolo binário: **23 verificações, zero falhas**. Seis novas execuções
  do mesmo prepared statement alternam parâmetros curtos, longos, negativos
  e extremos, verificando os valores sem truncamento.
- SQL: **851/0**. PostgreSQL: **333/0**, com uma divergência anteriormente
  declarada. groupstress: **307/0**, incluindo tipos no callback e avisos.
- ASan/UBSan/LeakSanitizer: **307/0**, sem diagnósticos, instrumentando dbsql,
  dbschema, dbflat, dbvar, dbschip e dbcollation.
- Auditoria geral: **358 casos**, agora **287 MATCH + 61 SAME_ERROR_CODE**.
  `cast_fraction` passou a MATCH. Restam **10 pendências**: três METADATA,
  seis SETUP_GAP e uma WARNINGS.

As verificações de metadados desta matriz cobrem nomes e códigos de tipo;
não afirmam equivalência de todos os atributos do descritor no protocolo.
Não se alega que toda expressão CAST, toda origem não literal ou todo
comportamento histórico de SHOW WARNINGS tenha sido equiparado ao MariaDB.
Não houve alteração de ABI ou do formato de armazenamento, nem alegação
de ganho de desempenho nesta etapa.

## Laboratório e evidências

Audit35 instalada e ativa no laboratório `10.100.2.53`, produção intacta.
Backup frio conferido por `diff -qr`:
`/var/backups/schipmyserver/glpi-before-cast35-20260927`, com pacote audit34
preservado no diretório pai. Sem migração DDL.

Após instalar, as cinco comparações de responsáveis continuam iguais,
incluindo os 9.269 chamados. Os hashes integrais dos nomes coincidem com
MariaDB e CHECK TABLE retorna OK nas quatro tabelas acompanhadas. Corpus
real permanece 9/11, com duas divergências de EXPLAIN já declaradas; as cinco
consultas focadas retornam dados iguais.

Teste reproduzível: `make castmetadatacheck`, com as mesmas variáveis de
porta/socket de `planreviewcheck` e servidores de teste descartáveis.

Evidências (referência interna).

SHA256 do pacote audit35:
`5cd83b7f64dc1adca30b192fb6aabab15ad358519a5f42c32931d08f9fec9064`.
