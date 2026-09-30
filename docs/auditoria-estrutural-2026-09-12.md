> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Auditoria estrutural — 12/09/2026

## Resultado e escopo

Os 32 campos por índice já estão no catálogo (`SCHIP_INDEX_MAX_FIELDS`, `dbtypes.h:365`; registro de 205 bytes). Isso não encerra as necessidades estruturais. A prioridade é permitir evolução com leitura dos formatos anteriores, e não prometer que nunca haverá outro formato.

Auditoria estática do código local da libschip, cabeçalhos e servidor, comparada com documentação oficial. Não houve alteração do motor, instalação, conversão de bases nem teste de queda nesta etapa. As referências à libschip abaixo são relativas a a árvore privada de desenvolvimento; números de linha correspondem ao código examinado. Este levantamento não certifica compatibilidade integral de SQL, protocolos ou extensões.

## Questões que precisam de decisão de arquitetura

| Prioridade | Evidência atual | Evolução necessária e impacto |
| --- | --- | --- |
| 1 | `lib/libschip/src/dbschip.c:785–802`: undo em memória; sincronização opcional não garante atomicidade após queda. | Projetar recuperação transacional durável, incluindo dados, índices, arquivos variáveis e catálogo. WAL ou journal exige protocolo correto de ordenação das escritas antes das páginas modificadas; acrescentar apenas um arquivo de log não basta. Exige testes de interrupção e recuperação. A serialização de transações pelo servidor não substitui recuperação após queda. |
| 1 | `include/dbtypes.h:321–378`: structs espelham diretamente os registros de catálogo. `Tvarlen_inline`, linha 409, deriva o tamanho físico de uma constante global. | Definir contrato de formato: versão, capacidades obrigatórias/opcionais, codificação explícita e descritor do layout físico por tabela/tipo. Preservar o leitor atual como formato legado. Não alterar o prefixo inline de 64 bytes globalmente para bases existentes. |
| 2 | `lib/libschip/src/dbsql.c:14127`: DECIMAL/NUMERIC limitado a 38 dígitos; `s_field.dec` é `Tchar`, `dbtypes.h:359`. | Novo armazenamento decimal de precisão variável, com precisão e escala assinada mais largas, e operações exatas correspondentes. Manter `Type_val` antigo legível; converter somente colunas que adotarem o novo tipo. Aumentar só a constante 38 não resolve. |
| 2 | `dbsql.c:14179,14216`: LONGTEXT/LONGBLOB declarados com 1.073.741.823; `s_field.size` é inteiro de 32 bits com sinal. | Representar capacidade de 4.294.967.295 bytes sem overflow e distinguir caracteres de bytes. Revisar APIs que recebem `Tint len`, codecs e transporte. `Tvarlen.len` já é inteiro de 32 bits sem sinal; não é obrigatório ampliar esse campo só para atingir o limite MySQL. Limite de armazenamento não equivale ao limite de um pacote. |
| 2 | `dbsql.c:10460,16576`: comparação binária e comandos de alteração de charset/collation ignorados; catálogo básico sem identificação de collation. | Persistir charset/collation e versão do comparador. Mudanças de collation podem exigir reconstrução de índices e detectar novas colisões UNIQUE. Metadados podem ser uma extensão do catálogo, sem reescrever todas as linhas. |
| 2 | `dbsql.c:98`: apenas banco corrente/public; `src/pgmeta.c:649` expõe um namespace público. | Identidade de objeto separada do nome, com namespace persistente. Permitir futuramente `schema_a.t` e `schema_b.t`. Pode usar catálogo auxiliar e mapear todas as tabelas antigas para public, preservando seus arquivos. Não equivale a simplesmente aceitar o prefixo no parser. |
| 2 | `dbsql.c:14260`: BIT vira tipo de um bit; ENUM/SET usam representação textual sem catálogo de valores de runtime. | Descritores extensíveis de tipos: comprimento de BIT, domínio e ordem dos valores de ENUM/SET. Validar leitura, comparação e dump/restore. Há casos que exigirão novo codec; não reinterpretar bytes antigos. |
| 3 | `include/dbschip.h:144`: 16.384 tabelas; `s_field.tableid`, `s_index.tableid` e referências usam `Tshort`. | Se a meta é comportar a escala de objetos do PostgreSQL, IDs persistentes de 16 bits são insuficientes. Planejar IDs mais largos no formato novo e mapeamento legado. Apenas ampliar o vetor de tabelas não resolve. |
| 3 | `s_index` contém campos/prefixos/nome/flags, sem descritor geral de expressão, predicado ou collation por parte. | Reservar extensão versionada para índices por expressão, parciais e colunas incluídas, sem afirmar que esses recursos já funcionam. Índices são reconstruíveis; preservar definição completa e semântica UNIQUE é indispensável. |

Já existe versionamento: `include/schiptree.h:61,130` guarda versão, comprimento de cabeçalho e flags; backup v5 tem leitura de versões anteriores. Portanto a recomendação é ampliar e unificar o contrato, não começar ignorando esses mecanismos. Catálogo de FKs e arquivos auxiliares de defaults/checks também já existem (`dbtypes.h:710`, `dbschema.c:400–405`); não precisam ser reinventados nem tratados como ausentes.

## Limites que não justificam conversão geral das bases

* **32 campos ainda não são uniformes no SQL.** `dbsql.c:15874,15894` limita ALTER ADD PRIMARY/UNIQUE a 8; `16038,16049` limita ALTER ADD INDEX/KEY a 8. O segundo caminho também precisa validar rigorosamente o fechamento da lista antes de criar o índice. O catálogo já comporta a correção. É necessário teste de 9, 32 e 33 campos em cada entrada de DDL, verificando definição persistida e unicidade, não apenas sucesso do comando.
* `include/dbsql.h:98–119`: 192 colunas, 16 tabelas adicionais de JOIN e 32 argumentos de função são limites do parser/plano. Demandam revisão de buffers, alocação e ABI, mas não demonstram necessidade de converter os registros já gravados.
* `lib/libschip/src/dbschip.c:2380` usa teto de 1.024 bytes para a parte variável de chave UNIQUE. Não é correto anunciá-lo como teto total de todo índice composto. Revisar validação, prefixos em caracteres versus bytes e orçamento total da chave; mudança de codificação pode exigir reconstrução do índice.
* `dbsql.c:15236` recusa GENERATED AS. Descritor extensível pode guardar a expressão e distinguir coluna virtual de armazenada; a implementação SQL pode vir depois. Não é motivo para reescrever todas as bases agora.

## Referências de compatibilidade

Não há um único limite compartilhado pelos três produtos. O formato interno pode acomodar a capacidade maior; cada dialeto precisa aplicar sua semântica.

* Índices compostos: PostgreSQL padrão e MariaDB/InnoDB permitem 32 partes; MySQL/InnoDB permite 16. [PostgreSQL — limites](https://www.postgresql.org/docs/18/limits.html), [MariaDB — InnoDB](https://mariadb.com/docs/server/server-usage/storage-engines/innodb/innodb-limitations), [MySQL — InnoDB](https://dev.mysql.com/doc/refman/8.4/en/innodb-limits.html).
* MySQL DECIMAL permite 65 dígitos; PostgreSQL NUMERIC com precisão declarada permite 1.000, escala de −1.000 a 1.000, além da modalidade sem precisão declarada. São diferenças de representação e semântica. [MySQL — tipos numéricos](https://dev.mysql.com/doc/refman/8.4/en/numeric-type-syntax.html), [PostgreSQL — tipos numéricos](https://www.postgresql.org/docs/18/datatype-numeric.html).
* MySQL LONGBLOB admite declaração até 4.294.967.295 bytes, com limites adicionais para transmissão; PostgreSQL tem limite de campo de 1 GB. [MySQL — tipos string](https://dev.mysql.com/doc/refman/8.4/en/string-type-syntax.html), [PostgreSQL — limites](https://www.postgresql.org/docs/18/limits.html).
* Prefixos de índices MySQL em tipos textuais são expressos em caracteres; o limite físico é medido em bytes. [MySQL — índices de coluna](https://dev.mysql.com/doc/refman/8.4/en/column-indexes.html).

## Sequência proposta para estabilização

1. Corrigir as entradas SQL que ainda usam 8 campos, aproveitando o catálogo de 32 existente.
2. Especificar formato extensível e leitura retrocompatível: IDs, descritores de tipos, namespaces, collations e definições de índices. Separar versão do catálogo, das linhas e dos índices; recusar capacidades obrigatórias desconhecidas.
3. Implementar e validar recuperação durável antes de considerar o armazenamento estabilizado. Cobrir transações com BLOBs, DDL e atualizações de múltiplos índices sob interrupção.
4. Acrescentar tipos e metadados novos sem reinterpretar os dados legados. Conversões devem ser explícitas, verificáveis e limitadas aos objetos afetados sempre que possível.
5. Para qualquer troca de formato em produção: backup restaurável, conversão em cópia, conferência de esquema/dados/restrições e rollback para o conjunto anterior de binários e arquivos. A validação final continua sendo pelo pacote `.deb` com suas bibliotecas.

Critério de estabilidade: uma versão futura conseguir abrir bases atuais com seu codec original e migrar objetos de forma controlada. Não é possível garantir ausência de mudanças futuras apenas aumentando limites numéricos.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

