<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Auditoria sistemática de compatibilidade com MariaDB

Data: 10/09/2026. **Conclusão: a correção de nomes melhorou o servidor, mas ainda há divergências que permitem perda silenciosa de conteúdo e descumprimento de restrições. Não está homologado como substituto geral do MariaDB.**

## Método e reprodução

Referência normativa: [documentação oficial MariaDB Server](https://mariadb.com/docs/server). Referência executável: MariaDB **11.8.6-MariaDB-0+deb13u1**, engine padrão confirmado **InnoDB**, no subspace. As páginas atuais também descrevem versões posteriores; recursos explicitamente posteriores a 11.8 não são requisitos desta matriz.

Servidor avaliado: pacote **schipmyserver-name64-regression 0.3.88+name64.1**, instalado por `.deb`, com biblioteca própria em `/usr/lib/schip/name64-regression`. Anuncia `8.0.35-schipdb`. O serviço de produção `schipmyserver 0.3.88` e os dados GLPI não foram migrados nem alterados nesta auditoria.

SHA-256 do executável testado: `1c8bde40d8ea590dfe846bdab49b5323172c612989e3c8c874f350dcc9634489`.

SHA-256 da libschip testada: `6ea9f6d5728edacdf6560d13c948f426912a3345e1cf4cdbbb1e0f174c8ff46f`.

Foi executado o mesmo SQL nos dois servidores, com **uma base e sessão independentes por caso**, nomes exclusivos `sql_audit_spec_*`, conexão `utf8mb4`, base declarada `utf8mb4_bin` e modo inicial comum `STRICT_TRANS_TABLES,ERROR_FOR_DIVISION_BY_ZERO,NO_ENGINE_SUBSTITUTION`. Casos específicos alteram o modo explicitamente. As bases foram removidas após cada caso e o servidor temporário foi encerrado. Nenhuma consulta modifica variáveis globais ou contas.

O padrão anunciado pelo Schip é `NO_ENGINE_SUBSTITUTION`; MariaDB inicia com STRICT e outros modos. Fixar o mesmo modo evita atribuir à implementação uma simples diferença de configuração. As falhas de STRICT abaixo persistiram mesmo com esse controle. [SQL_MODE](https://mariadb.com/docs/server/server-management/variables-and-modes/sql_mode).

Implementação da auditoria: mariadb_spec_audit.py (referência interna), reutilizando casos de compat_audit.py (referência interna). Com o pacote isolado já iniciado na porta 23316 e os dois scripts no mesmo diretório, executar no subspace:

```sh
python3 mariadb_spec_audit.py --port 23316 --output resultados.json
```

O cliente MariaDB usa autenticação local root via socket. Nunca apontar o teste para uma instância de produção do Schip: ele é destinado à instância isolada e cria/remove seus próprios bancos. A execução bem-sucedida do script significa auditoria concluída, não ausência de divergências; consultar `counts`.

## Resultado consolidado

**261 casos**, em 20 famílias. A contagem preliminar comunicada como 281 foi um erro de soma; o arquivo de resultados e esta contagem final são os corretos.

| Classificação principal | Casos | Interpretação |
|---|---:|---|
| MATCH | 171 | Coincidiram valores normalizados, quantidade afetada, nomes/tipos de resultado e contador de avisos nos passos observados |
| SAME_ERROR_CODE | 15 | Rejeição com o mesmo código numérico; também inclui testes de integridade com consulta posterior coincidente |
| DATA | 19 | Diferença nos valores, representação tipada dos valores ou quantidade afetada |
| ACCEPTS_REFERENCE_REJECTED | 8 | Schip aceitou operação rejeitada pelo MariaDB |
| SETUP_GAP | 14 | Pré-requisito aceito pelo MariaDB foi rejeitado pelo Schip; não equivale a teste aprovado |
| REJECTS_VALID | 5 | Passo observado rejeitado pelo Schip e aceito pela referência; rótulo descreve a comparação, ver ressalva de alias abaixo |
| ERROR_CODE | 15 | Ambos rejeitaram, com códigos diferentes |
| WARNINGS | 9 | Diferença no contador de avisos, sem diferença de dados nos passos comparados |
| METADATA | 4 | Valores coincidentes, nomes ou tipos de protocolo diferentes |
| CLIENT_ERROR | 1 | Decodificação UTF-8 falhou; causa confirmada por caso adicional lendo bytes |

Assim, **75 casos tiveram divergências**, além dos 15 casos de rejeição equivalente. Não são 75 bugs independentes: vários casos exercitam a mesma causa. Não calcular “percentual de compatibilidade do MariaDB” a partir desta amostra.

Resultados completos: resultados.json (referência interna), incluindo SQL de preparação, respostas de cada passo, erros, avisos e ambiente. Inventário legível dos 261 casos: [casos.md](casos.md). A classificação principal prioriza diferenças de aceitação/dados; `observed_statuses` e as respostas preservam outras diferenças.

## Divergências prioritárias

### P0 — conteúdo e restrições

| Caso reproduzido | MariaDB | Schip corrigido |
|---|---|---|
| `VARCHAR(4)` recebe `ação` | Conserva os quatro caracteres, seis bytes | Conserva somente `61c3a7c3`, cortando UTF-8; leitura normal falha |
| `TINYINT` recebe 128 em STRICT | Erro 1264; nenhuma linha | Aceita fora da faixa |
| `INT UNSIGNED` recebe -1 em STRICT | Erro 1264; nenhuma linha | Grava 4294967295 |
| `DECIMAL(3,1)` recebe 123.4 em STRICT | Erro 1264; nenhuma linha | Grava 123.4 apesar da precisão declarada |
| `VARCHAR(3)` recebe `abcd` em STRICT | Erro 1406 | Grava `abc`, sem aviso |
| `INT` recebe `abc` em STRICT | Erro 1366 | Grava 0, sem aviso |
| `pid INT REFERENCES parent(id)` recebe ID inexistente | Erro 1452 | Aceita órfão |
| UNIQUE com `utf8mb4_unicode_ci`, valores `ABC` e `abc` | Rejeita a segunda linha | Aceita as duas |
| Trigger BEFORE INSERT faz `SET NEW.n=NEW.n+1` | Inserir 1 armazena 2 | Armazena 1 |

O comprimento de VARCHAR é em caracteres; limites e comportamento de overflow dependem do modo. Os achados exigem validar antes de escrever e preservar limites de caracteres sem cortar sequências UTF-8. [VARCHAR](https://mariadb.com/docs/server/reference/data-types/string-data-types/varchar), [INT](https://mariadb.com/docs/server/reference/data-types/numeric-data-types/int), [SQL_MODE](https://mariadb.com/docs/server/server-management/variables-and-modes/sql_mode).

É importante distinguir as formas de FK: a forma inline acima perde a restrição; `FOREIGN KEY` sem `CONSTRAINT nome` foi rejeitada; a forma **nomeada** rejeitou órfãos e executou CASCADE e SET NULL corretamente nos casos testados. RESTRICT impediu a exclusão, mas enviou código diferente. Não procede dizer que toda FK está ausente. [Foreign Keys](https://mariadb.com/docs/server/ha-and-performance/optimization-and-tuning/optimization-and-indexes/foreign-keys).

A collation declarada deve governar tanto comparações quanto unicidade. No teste `utf8mb4_unicode_ci`, também divergiram comparações por caixa/acento; os casos equivalentes com `utf8mb4_bin` coincidiram. Aceitar a declaração sem aplicá-la permite duplicatas que a aplicação considera proibidas. [Character sets and collations](https://mariadb.com/docs/server/reference/data-types/string-data-types/character-sets/supported-character-sets-and-collations).

### P1 — funcionamento de aplicativos, instaladores e migrações

| Área | Evidência e implicação |
|---|---|
| Identificadores | ASCII até 64 e rejeição de 65 passaram. Colunas com 33/64 caracteres `é` falham por exceder 64 bytes; aliases de 65/256 também falham. Espaço final em nome é aceito indevidamente. MariaDB documenta 64 caracteres para tabelas/colunas e 256 para aliases. [Identifier Names](https://mariadb.com/docs/server/reference/sql-structure/sql-language-structure/identifier-names) |
| Catálogos | `table_name IN ('spec_t_missing')` devolve `spec_t`; predicado `AND 1=0` não elimina a linha; combinação LIKE/<> também diverge. Precisão/escala em COLUMNS aparecem vazias; agregações de CHECK_CONSTRAINTS divergem. [INFORMATION_SCHEMA.COLUMNS](https://mariadb.com/docs/server/reference/system-tables/information-schema/information-schema-tables/information-schema-columns-table), [SELECT](https://mariadb.com/docs/server/reference/sql-statements/data-manipulation/selecting-data/select) |
| GROUP_CONCAT | ORDER BY id deveria produzir `zzzz,aaaa`, mas produz `aaaa,zzzz`; LIMIT 1 e `group_concat_max_len=4` não restringem o resultado. [GROUP_CONCAT](https://mariadb.com/docs/server/reference/sql-functions/aggregate-functions/group_concat) |
| Sessão | `sql_select_limit=1` ainda devolve todas as linhas; `NO_BACKSLASH_ESCAPES` é rejeitado. Modos/variáveis inválidos e ONLY_FULL_GROUP_BY são rejeitados, mas com código divergente. [System Variables](https://mariadb.com/docs/server/server-management/variables-and-modes/server-system-variables#sql_select_limit), [SQL_MODE](https://mariadb.com/docs/server/server-management/variables-and-modes/sql_mode) |
| Tipos numéricos | DECIMAL(65,0) é rejeitado: implementação admite 38 dígitos. MariaDB admite precisão até 65 e escala até 38. BIGINT assinado e não assinado nos valores extremos testados conservaram os valores. [DECIMAL](https://mariadb.com/docs/server/reference/data-types/numeric-data-types/decimal) |
| Tipos temporais | DATETIME(6) perde `.123456`; TIME `-25:01:02` volta como inteiro 4294967271. [DATETIME](https://mariadb.com/docs/server/reference/data-types/date-and-time-data-types/datetime), [TIME](https://mariadb.com/docs/server/reference/data-types/date-and-time-data-types/time) |
| DDL e defaults | Coluna gerada é explicitamente rejeitada; CREATE/DROP VIEW falham. ALTER DEFAULT seguido de coluna omitida funciona; `VALUES(DEFAULT)` é rejeitado. [Generated Columns](https://mariadb.com/docs/server/reference/sql-statements/data-definition/create/generated-columns), [CREATE VIEW](https://mariadb.com/docs/server/server-usage/views/create-view) |
| Ciclo de triggers | Após DROP da tabela e recriação com outro campo, o INSERT encontra referência NEW inválida do trigger antigo. DROP TABLE deveria remover seus triggers. [Trigger Overview](https://mariadb.com/docs/server/server-usage/triggers-events/triggers/trigger-overview) |
| PREPARE | LIMIT parametrizado passou nesta versão; PREPARE de INFORMATION_SCHEMA falhou. Não repetir como atual a antiga falha de LIMIT ?. [PREPARE](https://mariadb.com/docs/server/reference/sql-statements/prepared-statements/prepare-statement) |
| Transações | Rollback/savepoint e INSERT duplicado sem linhas parciais passaram. ALTER dentro de transação falhou; não reproduziu o fluxo de commit implícito do MariaDB. [Implicit Commit](https://mariadb.com/docs/server/reference/sql-statements/transactions/sql-statements-that-cause-an-implicit-commit) |

O caso exploratório `alias_257` merece ressalva: a documentação informa limite 256, mas MariaDB 11.8.6 aceitou o SELECT e devolveu alias truncado; o Schip rejeitou. Isso é divergência empírica, não prova de que a especificação exija aliases maiores que 256.

### P2 — tipos de resposta, erros e avisos

Houve divergências de metadados para literal inteiro grande, CHAR, ENUM e JSON. Uma função armazenada declarada RETURNS INT retornou texto `"3"` em vez do valor inteiro 3; foi contabilizada em DATA porque a representação tipada do valor difere. Invalid JSON foi rejeitado, mas com código diferente. [CREATE FUNCTION](https://mariadb.com/docs/server/reference/sql-statements/data-definition/create/create-function), [JSON](https://mariadb.com/docs/server/reference/data-types/string-data-types/json).

Divisão por zero, casts inválidos e coerções permissivas deixam de produzir avisos equivalentes. Códigos de CHECK, ambiguidade, subconsulta escalar com várias linhas e outros erros divergem. Isso afeta tratamento de erro por drivers e ORMs mesmo quando a operação é recusada. O cliente usado não expõe SQLSTATE MySQL nos objetos de exceção: **SQLSTATE não foi certificado**. Campos `sqlstate: null` no JSON significam não coletado.

## Cobertura e pontos que funcionaram

| Grupo verificado | Resultado no recorte |
|---|---|
| Léxico, resolução e expressões | Precedência, NULL, CASE, COALESCE, comparações e várias rejeições coincidiram; avisos e alguns metadados diferiram |
| SELECT, JOIN, subconsultas, agrupamento | 50 MATCH na família queries; consultar casos negativos e códigos separadamente |
| CTE, janelas e operações de conjunto | Diversos casos de partição, frames, UNION/INTERSECT/EXCEPT e recursão coincidiram; não constitui cobertura exaustiva |
| INSERT/UPDATE/DELETE e transações | DML básico, rollback, savepoints, atomicidade do INSERT duplicado e AUTO_INCREMENT zero/omissão coincidiram |
| Constraints | UNIQUE com NULL, CHECK básico e FKs nomeadas tiveram comportamentos corretos no recorte; outras formas e códigos divergem |
| DDL, tipos, catálogos, sessão, PREPARE | Testados com as divergências descritas e inventário completo |

Referências dessa cobertura: [NULL Values](https://mariadb.com/docs/server/reference/data-types/null-values), [JOIN](https://mariadb.com/docs/server/reference/sql-statements/data-manipulation/selecting-data/joins/join-syntax), [WITH](https://mariadb.com/docs/server/reference/sql-statements/data-manipulation/selecting-data/common-table-expressions/with), [Window Functions](https://mariadb.com/docs/server/reference/sql-functions/special-functions/window-functions/window-functions-overview), [UNION](https://mariadb.com/docs/server/reference/sql-statements/data-manipulation/selecting-data/set-operations/union).

## Revisão do código e viabilidade

Os testes têm correspondência com caminhos do código atual:

- `../lib/libschip/src/dbsql.c`, `sql_literal_store`: chama conversão de valores, mas a validação posterior se concentra em datas/JSON; não aplica integralmente STRICT a tamanho/faixa numérica.
- `../lib/libschip/src/dbvar.c`, `Tvar_fromchar`: texto variável começa por strlen em bytes; conversões numéricas e armazenamento precisam de validação explícita de faixa e consumo integral do literal.
- `src/mymeta.c`, `My_is_tables`: interpreta SQL por buscas de substrings, incluindo exceções específicas para GLPI. O padrão de busca de IN não fecha a aspa do nome, explicando coincidência por prefixo. Deve usar predicados SQL reais.
- `src/mymeta.c`, SHOW CREATE: ainda anuncia `ENGINE=InnoDB ... utf8mb4_unicode_ci`, o que não demonstra a semântica real do motor.
- `dbsql.c`, concatenação agregada: usa limite local 65536; variável da sessão está armazenada no servidor, sem impor o limite solicitado nesse caminho.
- Os catálogos ainda limitam índices secundários a quatro campos; agora o excesso é rejeitado. `Tdb_max_tables=16384` e IDs de tabela `Tshort` permanecem. Tornar buffers dinâmicos não remove limites de representação.

Compatibilidade de tipos precisa ser separada por dialeto: por exemplo, o código canonicaliza JSON, enquanto MariaDB documenta preservação textual no alias JSON. Isso é um achado estático adicional, ainda sem teste dedicado de formatação/chaves duplicadas nesta rodada. Não se deve importar a semântica PostgreSQL JSONB para MariaDB JSON inadvertidamente. [JSON](https://mariadb.com/docs/server/reference/data-types/string-data-types/json).

A referência InnoDB também possui limites; o objetivo viável é retirar tetos arbitrários internos, usar crescimento sob orçamento de memória e respeitar os limites documentados do dialeto. Suportar mais campos por índice, mais tabelas e identificadores Unicode completos exige evolução persistida coordenada, não só trocar constantes. [InnoDB Limitations](https://mariadb.com/docs/server/server-usage/storage-engines/innodb/innodb-limitations).

## Ordem recomendada de correção

1. **Validação antes de gravar:** faixas, precisão/escala, texto em caracteres e STRICT; testes para cada caminho INSERT/UPDATE/LOAD e coerção permissiva com avisos.
2. **Restrições e triggers:** aceitar/validar as formas de FK ou rejeitar explicitamente sem ignorar; aplicar NEW antes da escrita; remover dependências no DROP; collation real também nas chaves UNIQUE.
3. **Catálogos e sessão:** substituir heurísticas e exceções de aplicativo por avaliação de SQL; ligar limites de sessão ao executor; corrigir GROUP_CONCAT.
4. **Tipos e DDL:** nomes por caracteres/aliases, temporais completos, DECIMAL, defaults, views, generated columns e prepared statements de catálogo.
5. **Protocolo e homologação:** tipos, flags, SQLSTATE e avisos; instalação limpa, upgrade, CRUD e restauração de cada aplicativo usando seus esquemas originais.

## O que esta revisão não certifica

Não foi percorrido cada recurso do site. A matriz cobre o núcleo SQL necessário a aplicativos comuns, com casos finitos. Permanecem sem nova verificação sistemática: autenticação/TLS/permissões por usuário, prepared statements binários, drivers JDBC/PDO em suas versões específicas, dumps completos, LOAD DATA, concorrência/isolation/locks/deadlocks, recuperação após queda, replicação/binlog, HA, eventos, particionamento, GIS, todos os engines/plugins e todas as combinações de tipos/funções/collations.

A documentação local descreve undo em memória e não garante atomicidade após crash; testes de rollback normal não resolvem isso. Não foi provocado crash neste trabalho. Também não foi realizada nova instalação ou atualização completa do GLPI. Esta auditoria entrega um diagnóstico reproduzível e uma fila de correções; **as novas falhas encontradas ainda não foram corrigidas**.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

