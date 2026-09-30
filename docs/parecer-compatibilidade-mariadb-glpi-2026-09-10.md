> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Parecer sobre compatibilidade MariaDB, GLPI e limites dinâmicos

Data: 10/09/2026. **Parecer: viável evoluir a compatibilidade, mas a homologação geral anunciada pelo agente não se sustenta. Há divergências reproduzidas que comprometem a integridade e a identidade dos objetos.**

## Escopo e evidências

Revisão do servidor neste checkout, de `../include` e `../lib/libschip`, da documentação anterior e testes diferenciais no subspace. O pacote instalado é `schipmyserver 0.3.88`; anuncia `8.0.35-schipdb`. Referência executada: MariaDB `11.8.6-MariaDB-0+deb13u1`, no mesmo host. Foram usadas bases temporárias próprias, removidas ao final, com ausência confirmada em ambos os servidores. Não foram alterados código do motor, serviço, configuração ou dados do GLPI.

O relato do GLPI está em a árvore privada de desenvolvimento. Os arquivos `docs/WALKTHROUGH.md` encontrados nas árvores do projeto tratam de benchmarks. O relato do GLPI declara instalação de 443 tabelas, login e navegação, mas extrapola esses testes ao afirmar integridade de 100% e aderência funcional total.

As árvores do servidor e da libschip já tinham diversas alterações não commitadas. Os resultados de execução abaixo se referem ao pacote instalado; as localizações de código se referem às fontes locais revisadas. Não foi demonstrada identidade binária completa entre todas as cópias. Não houve auditoria exaustiva de todas as instruções SQL, plugins do GLPI, migrações ou recuperação de desastre. A revisão não demonstra que dados atuais do GLPI já foram corrompidos.

Scripts e logs preservados em auditoria-sql-2026-09-10 (referência interna). Os clientes usaram `--force` para continuar após erros esperados; sucesso do processo não significa sucesso de todos os comandos. Os resultados SQL foram inspecionados.

## Falhas reproduzidas

| Prioridade | Caso | SchipMyServer instalado | MariaDB de referência |
|---|---|---|---|
| Crítica | Nome de tabela inexistente com mesmo prefixo de 31 bytes | Lê a tabela existente | Erro 1146 |
| Crítica | Nome de coluna inexistente com mesmo prefixo | Lê a coluna existente | Erro 1054 |
| Crítica | `UNIQUE KEY five(a,b,c,d,e)` | Aceita DDL, guarda quatro campos, perde unicidade; aceita duplicata idêntica | Mantém cinco campos e rejeita duplicata com 1062 |
| Alta | `NO_AUTO_VALUE_ON_ZERO` com `INSERT ... VALUES(NULL)` | Insere 0 | Gera 1 |
| Alta | Mesmo modo, coluna auto-incremento omitida | No teste, armazena NULL na PK | Gera próximo ID |
| Alta | `INSERT ... VALUES(0),(NULL)` nesse modo | Falha por duplicidade e deixa a linha 0 | Insere 0 e 1 |
| Alta | Coluna com `utf8mb4_unicode_ci`, valor `ABC`, busca por `abc` | Nenhuma linha | Encontra a linha |
| Alta | `GROUP_CONCAT(value ORDER BY id)` com `(2,'aaaa'),(1,'zzzz')` | `aaaa,zzzz` | `zzzz,aaaa` |
| Alta | `group_concat_max_len=4`, concatenação de `aaaa` e `bbbb` | Devolve variável 4, mas resultado `aaaa,bbbb`, sem aviso | Resultado `aaaa` com aviso |
| Alta | `information_schema.tables ... table_name IN ('gc_nonexistent')` com tabela `gc` | Retorna `gc` | Nenhuma linha |
| Média | `SET SESSION sql_select_limit=1` seguido de SELECT de duas linhas | Aceita SET e retorna duas linhas | Retorna uma |

O resultado de `GROUP_CONCAT` também veio rotulado `MAX(value)` no SchipMyServer. É outra divergência para clientes que usam os nomes das colunas.

### Nomes: o limite não foi resolvido

Há `s_table.id[32]`, `s_field.name[32]`, nomes de índices de 32 bytes e numerosos buffers de 32 bytes no plano SQL. São **31 bytes úteis**, não 32 caracteres. O parser ainda usa muitas cópias limitadas a 31 bytes. O fallback em `dbschip.c:1390,1415,1437` e `dbsql.c:7489,7835` torna nomes longos equivalentes pelo prefixo.

O teste criou `abcdefghijklmnopqrstuvwxyz12345_A` e consultou `abcdefghijklmnopqrstuvwxyz12345_B`: a consulta devolveu dados de A. O mesmo ocorreu com colunas. `SHOW TABLES` devolveu o nome truncado. Portanto não se trata apenas de uma limitação de criação; é resolução incorreta de identidade. A ausência de colisões nas tabelas do GLPI daquela versão não protege colunas, aliases, futuras atualizações ou outros aplicativos.

MariaDB permite 64 **caracteres** para tabelas, colunas e índices, e 256 para aliases, com exceções documentadas. Caracteres multibyte não contam como múltiplos caracteres nesse limite. Apenas trocar `[32]` por `[65]` não entrega essa compatibilidade. [Documentação de identificadores](https://mariadb.com/docs/server/reference/sql-structure/sql-language-structure/identifier-names).

### Índices: sucesso com perda de uma restrição

O formato `s_index` em `../include/dbtypes.h:345` contém `field[4]` e `prefix[4]`; `dbschema.c:997` também limita a quatro campos. Já `Tkey_max_fields` vale 8 no header do motor. Em `dbsql.c:14585`, quando a criação falha, o parser tenta novamente com menos campos e desliga a unicidade: esse fallback explica a degradação de cinco para quatro observada. Há ainda outro encurtamento em `dbsql.c:14205–14215` para listas que excedem `Tkey_max_fields`. Portanto os limites do parser, da chave em memória e do catálogo persistido não estão alinhados.

Isso exige prioridade imediata: se ainda não há suporte, o DDL deve falhar antes de modificar o catálogo. Transformar UNIQUE em índice comum permite dados inválidos. A documentação InnoDB admite até 32 colunas por índice composto, 1.017 colunas por tabela e 64 índices secundários. Esses são limites do InnoDB, não uma especificação universal para todo engine MariaDB. [Limitações InnoDB](https://mariadb.com/docs/server/server-usage/storage-engines/innodb/innodb-limitations).

### AUTO_INCREMENT: correção incompleta

Preservar zero explícito com `NO_AUTO_VALUE_ON_ZERO` é correto, mas NULL, DEFAULT e omissão devem continuar gerando ID. O código em `dbtrigger.c:995` decide apenas pelo valor numérico zero e pela flag, sem distinguir esses casos nessa decisão. Os testes confirmaram o efeito. O INSERT múltiplo com erro também exige uma regressão específica de atomicidade de instrução. [AUTO_INCREMENT MariaDB](https://mariadb.com/docs/server/reference/data-types/auto_increment).

### Catálogo e collations: metadados não provam o comportamento

`src/mymeta.c:690` imprime `ENGINE=InnoDB ... COLLATE=utf8mb4_unicode_ci ROW_FORMAT=DYNAMIC`. Entretanto `SHOW ENGINES` anuncia SchipDB, e `information_schema.tables` usa SchipDB/utf8mb4_bin. A busca insensível a maiúsculas falhou no teste apesar da declaração `_ci`. Isso afeta busca, ordenação e potencialmente unicidade. [Semântica das collations](https://mariadb.com/docs/server/reference/data-types/string-data-types/character-sets/supported-character-sets-and-collations).

`My_is_tables`, em `src/mymeta.c:1020`, contém tratamentos literais para `glpi` e `glpi_plugin`, e detecta IN/NOT IN por busca de substrings. A busca do nome nem exige a aspa de fechamento: `'gc` casa com `'gc_nonexistent'`. Não é suporte completo a predicados SQL. Uma verificação de esquema que passa por esse caminho não comprova que o esquema foi preservado.

### GROUP_CONCAT e variáveis de sessão

`src/myintro.c:958` guarda `group_concat_max_len`, mas `dbsql.c:9911` mantém teto local de 65.536 bytes no acumulador, interrompendo a montagem. O comparador de `dbsql.c:9884` ordena os textos concatenados; o teste com ordem dos valores oposta à dos IDs confirma que ORDER BY de outra coluna não foi implementado corretamente nesse caminho.

O executor deve receber o limite efetivo, guardar separadamente chaves de ordenação e valores e produzir os avisos/erros compatíveis. MariaDB determina o tamanho do resultado em bytes por `group_concat_max_len`. [GROUP_CONCAT](https://mariadb.com/docs/server/reference/sql-functions/aggregate-functions/group_concat).

`sql_select_limit`, `max_execution_time` e `sql_auto_is_null` foram incluídas como variáveis neutras em `src/myintro.c:768`. Elas não são semanticamente neutras. A primeira foi testada e ignorada; as demais precisam de testes específicos. Também há diferença no SQL_MODE padrão: o instalado inicia com `NO_ENGINE_SUBSTITUTION`, enquanto MariaDB moderno inclui modo estrito. [SQL_MODE](https://mariadb.com/docs/server/server-management/variables-and-modes/sql-mode).

## O que efetivamente cresce, e o que ainda limita

| Estrutura | Estado observado | Avaliação |
|---|---|---|
| Cache de auto-incremento | Vetor com crescimento geométrico a partir de 256 | Avanço real: criação e INSERT em 300 tabelas passaram; IDs das tabelas 0,255,256,299 foram 1 |
| Registro de bancos na lib e por worker | Documentação e código de mudanças anteriores adotam vetores dinâmicos | Direção adequada; não confundir bancos abertos com tabelas |
| Statements, parâmetros, savepoints, locks, FKs, grupos e resultados | Vários caminhos dinamizados no trabalho anterior | Não significa que todos os consumidores e acumuladores sejam dinâmicos |
| Tabelas por banco | `Tdb_max_tables=16384`, reserva mmap com endereço estável | Teto fixo, inclui estruturas internas; não foi removido |
| Identificadores de tabelas | `Tshort` de 16 bits | Outro limite de representação e migração |
| Plano SQL | 192 colunas, 16 JOINs adicionais, 1.024 nós, 32 argumentos, 32 itens ORDER/GROUP | Ainda fixo; a documentação de limites anterior menciona 8 JOINs e ficou desatualizada |
| Texto e buffers | Token de 256 bytes, buffer de linha de 65.536 e outros limites | Auditar por consumidor; a existência da constante não determina sozinha todo limite SQL efetivo |
| Índices persistidos | Quatro campos por índice secundário no formato revisado | Exige novo formato ou representação auxiliar |
| Memória | `SCHIP_MEMORY_LIMIT` padrão 64 MiB para estruturas controladas | Orçamento parcial, não limite global de RSS |

**O antigo 256 era o cache de auto-incremento. O teto geral atual de tabelas é 16.384.** O mmap usa memória física sob demanda, mas reserva uma faixa virtual finita; não equivale a um catálogo ilimitado.

O novo `auto_cache_reserve` usa realloc, mas não o mecanismo geral de orçamento. Em `auto_reload`, falha de alocação interrompe a leitura e a função ainda registra geração e retorna Ok; erros de leitura/registros incompletos também não recebem validação adequada nesses loops. Isso pode publicar um catálogo parcial como válido. É achado de revisão, não falha induzida no servidor. Não localizei a função `auto_cache_free` alegada pelo relato nem `free(Auto_cache.d)` nesse arquivo; a liberação descrita precisa ser demonstrada/corrigida. Memória retida globalmente não significa crescimento sem limite a cada troca de banco, mas o ciclo de vida não corresponde ao texto do relato.

## Viabilidade e desenho recomendado

É viável atender aplicativos MariaDB progressivamente. Substituição geral de MariaDB requer um programa de compatibilidade e recuperação, não apenas aumentar constantes. A política adequada é eliminar tetos arbitrários de coleções, crescer sob demanda até recursos/orçamentos, preservar limites do protocolo/dialeto escolhido e rejeitar excedentes sem truncar dados ou relaxar restrições.

1. **Integridade primeiro.** Impedir perda de UNIQUE; corrigir resolução de nomes, auto-incremento e atomicidade de instruções; tornar falta de memória erro explícito. A retirada do fallback de nomes no GLPI existente precisa acompanhar a migração: removê-lo isoladamente quebra as consultas hoje dependentes dele.
2. **Catálogo versionado para nomes completos.** Guardar identificadores completos em armazenamento variável, com comprimento validado por caracteres; usar IDs internos estáveis para arquivos e referências. Propagar pelos planos, aliases, FKs, índices, triggers, rotinas, permissões, metadados, dump e ambos os protocolos. Não tentar reconstruir nomes longos por prefixo na consulta.
3. **Migração explícita.** O formato gravado usa structs com campos fixos. Alterar headers exige rebuild completo de todos os consumidores e migração versionada, não só recompilação. Nomes já truncados não são recuperáveis apenas do catálogo: usar esquema original/migrações do aplicativo e verificar mapeamento um a um. Havendo ambiguidade, interromper. Restaurar em banco novo, comparar esquema/dados/constraints e manter reversão verificável.
4. **Coleções dinâmicas e referências estáveis.** Para tabelas, preferir diretório de ponteiros ou blocos estáveis. O uso atual de `db->i + tableid` e macros geradas impede simplesmente realocar o vetor. Substituir consumidores por acessores/handles, ampliar IDs com formato versionado e só então retirar o teto. Para AST, listas de colunas, JOINs e índices, usar arenas/vetores com índices estáveis e validar overflow/orçamento.
5. **Semântica MariaDB verificável.** Catálogos virtuais devem passar pelo mesmo parser/executor de predicados, sem nomes de aplicativos no código. Implementar collations reais nas comparações e índices; integrar variáveis de sessão ao executor; conferir funções, tipos, NULL, SQL_MODE, erros e avisos. Escolher uma versão/perfil explícito, por exemplo MariaDB 11.8/InnoDB como referência de testes, sem anunciar garantias ainda ausentes.
6. **Homologação por aplicativo sem adaptações ocultas.** Instalação limpa e upgrade, CRUD com dados variados, pesquisas complexas, relatórios, tarefas de fundo, plugins, dump/restauração e concorrência. Testar nomes com 31/32/64/65 caracteres e UTF-8, prefixos iguais, 257/443/1.000 tabelas, índices de 4/5/32 campos, grandes agregações e falta de memória. Comparar valores, metadados, SQLSTATE e avisos; HTTP 200 sozinho é insuficiente.

## Transações e recuperação: diferença estrutural

O manual local, `docs/MANUAL.md:767–789`, descreve undo em memória, serialização por banco e ausência de atomicidade a queda do processo. O código disponibiliza sincronização opcional no commit, desligada por padrão (`src/schipmyserverd.c:2794`). Sincronizar páginas não substitui recuperação transacional por log. Esta revisão não provocou quedas e não mediu a durabilidade da configuração em produção.

Antes de tratar o servidor como substituto geral do InnoDB, é necessário projetar e testar recuperação após crash (por exemplo WAL com redo/undo e protocolo de commit), consistência de índices e catálogo, e esclarecer o modelo de isolamento. MVCC e locks mais finos são um trabalho separado para concorrência; não são consequência de tornar vetores dinâmicos.

## Verificação realizada e conclusão

- Dois roteiros pequenos executados nos dois servidores reproduziram as divergências da tabela acima.
- Roteiro de 300 tabelas executado nos dois servidores: ultrapassou 256; o teste adicional de UNIQUE aceitou duas duplicatas no Schip e uma no MariaDB, que recusou a segunda.
- `make sqlcheck` local: **784 verificações, zero falhas**. A suíte passou apesar das divergências; precisa incorporar regressões semânticas, não apenas casos positivos do instalador.
- Bases de auditoria removidas e ausência verificada nos dois servidores; nenhuma instalação/reinicialização realizada.

O trabalho anterior conseguiu destravar telas e instalação e trouxe melhorias úteis. Entretanto há atalhos que devolvem sucesso com comportamento incorreto. **Não considero sustentada a afirmação de GLPI plenamente homologado nem de compatibilidade MariaDB geral.** Recomendo corrigir primeiro as falhas de integridade, migrar nomes/catálogo e construir a matriz diferencial antes de ampliar o conjunto de aplicativos ou considerar o ambiente homologado para dados importantes.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

