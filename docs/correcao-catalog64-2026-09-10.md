> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Correção de identificadores e integridade — 10/09/2026

## Escopo e referências

Implementação inicial sobre a auditoria em `parecer-compatibilidade-mariadb-glpi-2026-09-10.md`. O armazenamento aceita **64 bytes úteis**, mais o terminador NUL, em nomes de tabelas, campos e índices. Isso muda a ABI e o formato físico dos catálogos; exige recompilar a biblioteca, o SQL e o servidor juntos e converter bases antigas offline.

Referências oficiais:

- [MariaDB: Identifier Names](https://mariadb.com/docs/server/reference/sql-structure/sql-language-structure/identifier-names): tabelas e colunas têm limite de **64 caracteres**, não 64 bytes. A implementação solicitada cobre ASCII até esse limite; nomes multibyte continuam limitados a 64 bytes. Portanto não representa equivalência completa ao MariaDB.
- [PostgreSQL: Lexical Structure](https://www.postgresql.org/docs/current/sql-syntax-lexical.html): padrão de **63 bytes úteis** (`NAMEDATALEN=64` inclui NUL). O dialeto PostgreSQL trunca nesse limite sem cortar caracteres UTF-8; identificadores sem aspas são normalizados para minúsculas e os citados preservam caixa. A emissão do NOTICE de truncamento ainda não foi implementada.
- [MariaDB: AUTO_INCREMENT](https://mariadb.com/docs/server/reference/data-types/auto_increment): `NO_AUTO_VALUE_ON_ZERO` preserva zero explícito; NULL e coluna omitida continuam gerando valores.
- [PostgreSQL: Constraints](https://www.postgresql.org/docs/current/ddl-constraints.html) e [Transactions](https://www.postgresql.org/docs/current/tutorial-transactions.html): referências para preservar unicidade e evitar aplicação parcial de instruções rejeitadas. Não implicam compatibilidade transacional integral.

## Mudanças

- Expansão dos nomes nos catálogos, estruturas públicas, parser, execução SQL, metadados e AUTO_INCREMENT; guarda de ABI no início do servidor.
- Remoção das buscas por prefixo que confundiam nomes com os mesmos primeiros 31 bytes. Resolução SQL respeita caixa no dialeto PostgreSQL.
- MySQL rejeita identificadores acima de 64 bytes com erro 1059/42000, sem truncamento silencioso.
- Renomear uma coluna para 64 bytes preserva os valores, sem depender do campo legado `rel` para transportar o nome inteiro.
- Índice de mais de quatro campos é rejeitado; foi removida a tentativa de encurtá-lo ou retirar UNIQUE silenciosamente. O suporte a índices maiores ainda requer outra evolução do catálogo.
- Correção de NULL/coluna omitida sob `NO_AUTO_VALUE_ON_ZERO`; INSERT com várias linhas deixa de manter linhas parciais quando falha, inclusive dentro de transação explícita.
- Cache de AUTO_INCREMENT cresce com reserva de memória controlada, trata catálogo incompleto/falha de alocação e libera recursos ao fechar a base.

## Conversão

`scripts/schip-catalog64.py ORIGEM DESTINO` exige banco antigo parado e destino inexistente, fora da origem. Suporta o layout Linux little-endian de 64 bits verificado nos testes. Nunca altera a origem. Copia os arquivos, verifica hashes e estado de fechamento, expande os registros de `sets/table`, `sets/field`, `sets/index` e `sets/table.autoinc`, preserva links externos e slots excluídos e grava `sets/catalog64.json`.

Os tamanhos físicos antigos 110/121/60 passam a 143/154/93 bytes. Os pares de links Pt/Lt ficam em arquivos `.lkn`, não no registro principal. AUTO_INCREMENT passa de 128 a 130 bytes por definição.

Nomes já truncados **não podem ser recuperados automaticamente**. A opção `--table-names mapa.json` aceita um mapa explícito de nomes antigos para nomes completos verificados e renomeia os arquivos associados; rejeita colisões, propriedade ambígua e catálogos de dependências SQL que exigem migração manual. Para campos, a expansão preserva o nome existente; uma renomeação SQL explícita pode ser feita após a conversão.

Antes de promover: parar todos os acessos, manter backup, converter para outra árvore, validar conteúdo e aplicação, então trocar a configuração para a árvore nova com o conjunto novo de binários/bibliotecas. Não abrir o catálogo convertido com executáveis antigos. O retorno exige usar o backup e a versão antiga juntos; gravações posteriores à migração precisam de estratégia própria de retorno.

## Verificação

- Compilação isolada de biblioteca e servidor, sem misturar a ABI instalada.
- Suíte SQL: **784 verificações, zero falhas**, local e no subspace.
- Suíte PostgreSQL: **264 verificações, zero falhas**, local.
- Testes dedicados: **43 verificações**, incluindo nomes 31/32/63/64 bytes, rejeição de 65, UTF-8, metadados, índices, JOIN, renomeação com preservação de dados, caixa/truncamento PostgreSQL, AUTO_INCREMENT e atomicidade de INSERT. Criação de 300 tabelas com AUTO_INCREMENT, verificando geração de valores nas tabelas 0, 255, 256 e 299.
- Conversão com executável antigo criando a base e novo lendo/reabrindo: dados, NULL, texto externo longo, defaults, índices, AUTO_INCREMENT, slot excluído e renomeação de tabela para 64 bytes passaram localmente e no subspace. Hashes confirmam origem intacta.
- Pacote isolado `schipmyserver-name64-regression_0.3.88+name64.1_amd64.deb` instalado no subspace, bibliotecas em `/usr/lib/schip/name64-regression`; não substitui serviço nem pacote de produção. Os testes usaram bases temporárias e portas 23316/25416 e 23317.

## Limites e pendências

O sistema **ainda não é ilimitado**: `Tdb_max_tables=16384`, identificadores internos estreitos, máximo SQL de 192 colunas, quatro campos no catálogo de índices, limites de JOIN/AST e outros tetos continuam. Crescimento dinâmico elimina alocação fixa inicial, mas não esses limites. Retirá-los exige dimensionar IDs, formatos persistidos, algoritmos e orçamento de memória; não basta aumentar constantes.

Permanecem os achados da auditoria sobre GROUP_CONCAT, filtros de catálogo, collations anunciadas e semântica de sessão. O rollback em memória não assegura recuperação atômica após queda. Não foi realizado um novo ciclo completo de instalação/uso do GLPI nem conversão da base de produção. Esta entrega valida a evolução dos nomes e as correções de integridade descritas; não certifica compatibilidade geral com MariaDB/PostgreSQL.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

