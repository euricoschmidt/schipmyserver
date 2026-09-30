> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# Prefixos textuais, ordenação e reconstrução de tabelas

Continuação da auditoria de 26/09/2026, pacote `0.5.8~glpiaudit22`.
Instalado e ativo no laboratório `10.100.2.53`. O índice `name_lookup64`
foi adicionado; o índice anterior foi preservado. Produção não foi alterada
e o pacote do host Subspace continua em `0.5.7`.

## Defeitos reproduzidos e corrigidos

1. **ORDER BY confundia prefixo com texto completo.** Uma coluna VARCHAR
   NOT NULL, indexada pelos primeiros 16 bytes, podia devolver o registro
   errado em `ORDER BY v LIMIT 1`. O plano agora exige que a chave cubra
   toda a largura do campo antes de dispensar a ordenação. Também deixa de
   usar um UNIQUE composto incompleto para ordenar a tabela inteira quando
   componentes anuláveis fazem o índice omitir linhas.
2. **Prefixo declarado maior era reduzido silenciosamente.** Novos índices
   não únicos com prefixo explícito, como `name(64)`, passam a materializar
   esses bytes, inclusive em VARCHAR externo compacto. O bit `0x02` do
   descritor de índice registra essa representação. Índices antigos mantêm
   sua largura; índices sem prefixo explícito continuam pequenos. O teto
   permanece em 1.024 bytes por componente variável. Não houve alteração
   de tamanho de struct nem mudança de formato dos registros da tabela.
3. **Escolha do índice ignorava prefixos mais seletivos na mesma coluna.**
   Entre índices completos cujo primeiro campo é o mesmo VARCHAR, o
   resolvedor prefere o prefixo físico maior. O filtro ainda confirma o
   texto inteiro; colisões de prefixo continuam permitidas em índice não único.
4. **ALTER TABLE podia derrubar a conexão depois de ler texto externo.**
   O clone do esquema carregava `varmap` e `varmap_size` da tabela original.
   A liberação repetida desse mmap podia atingir uma região já reutilizada
   por um índice. A migração e a recarga agora desligam da cópia todos os
   recursos do campo original: fd, buffer e mmap. O teste reproduziu o
   problema tanto em audit20 quanto em audit21; audit22 corrige-o.
5. **Leitura numérica desalinhada na migração.** `Tvar_long` acessava campos
   compactados por ponteiros tipados sem garantir alinhamento. As leituras
   de inteiros de 2/4/8/16 bytes e de double nesse caminho usam `memcpy`.

O teste anterior às correções apresentou três falhas: resultado de ORDER BY,
largura física do prefixo e escolha do índice. A inclusão de ALTER TABLE
expôs ainda o crash e a leitura desalinhada; ambos foram corrigidos antes
da atualização do laboratório.

## Resultados controlados com chamados GLPI

Tabela exportada somente para leitura do laboratório e importada em base
descartável no Subspace: **9.269 chamados**. O texto escolhido tem uma
ocorrência exata, mas **4.781 nomes compartilham seus primeiros 16 bytes**.
Com 64 bytes, o bloco tem um candidato. O valor não consta nas evidências;
seu hash permite verificar que todas as medições usaram a mesma pesquisa.

Índice adicional testado:

```sql
CREATE INDEX name_lookup64 ON glpi_tickets(name(64));
```

| Consulta | audit20 CPU | audit22 CPU | audit20 parede | audit22 parede |
|---|---:|---:|---:|---:|
| COUNT por nome exato | 0,60 ms | 0,03 ms | 0,681 ms | 0,065 ms |
| Nome exato, ORDER BY data, LIMIT 100 | 0,70 ms | 0,03 ms | 0,793 ms | 0,074 ms |
| Nome inexistente | 0,03 ms | 0,03 ms | 0,061 ms | 0,062 ms |

Dez aquecimentos, cinco lotes de mil consultas, medianas por lote.
CPU do servidor medida em `/proc/*/stat`, sem outros testes concorrentes.
Controle com pacotes instalados: audit20 → audit22 → audit20 → audit22;
houve uma medição intermediária inicial de 100 execuções por lote, mantida
separadamente. Os resultados têm os mesmos hashes. O plano novo usa
`name_lookup64`; a consulta ordenada mantém o sort necessário sobre a data.
Na repetição após reinstalar audit22, COUNT permaneceu em 0,03 ms CPU;
a consulta ordenada ficou em 0,04 ms CPU e 0,076 ms de parede.

O ganho é desta pesquisa e desta distribuição, não uma alegação de
superioridade geral sobre MariaDB. O índice adicional também precisa ser
mantido nas escritas; este teste não mede o custo de uma carga intensa de DML.

No próprio laboratório, os cinco casos do benchmark também retornaram os
mesmos resultados do MariaDB. A mediana de parede da contagem por nome
presente caiu de **2,455 para 0,250 ms**; com ordenação, de **2,987 para
0,263 ms**. MariaDB mediu 0,296 e 0,319 ms nesses dois casos. As buscas
ausentes e os dois filtros mistos mantiveram aproximadamente 0,24–0,25 ms.
Esse ambiente tem tráfego concorrente; o controle isolado acima é a evidência
principal de CPU. O novo índice ocupa 1.793.536 bytes no laboratório.

## Verificação e persistência

- Regressões C: **248 verificações, zero falhas**, incluindo UPDATE,
  rollback, ALTER TABLE, integridade e seleção do índice após o rebuild.
- SQL 851/0; dialeto 506/506; PostgreSQL 333/0 com uma divergência
  previamente declarada; triggers 29/0; transações 43/0.
- ASan/UBSan/LeakSanitizer: **248/0, sem diagnósticos**; dbsql, dbschema,
  dbflat e dbvar instrumentados, UBSan configurado para parar no erro.
- `test/text_prefix_review.py`: **72 comparações iguais** contra MariaDB
  ao criar, atualizar, desfazer, excluir, reconstruir e recriar índices.
  Mais 12 consultas por verificação de reabertura; índices antigos também
  foram abertos e consultados pela versão nova sem mudar sua definição.
- O controle negativo com audit20 reproduziu cinco divergências nas 12
  consultas; a volta para audit22 restabeleceu 12/12. Uma versão antiga pode
  reconstruir a árvore com a largura antiga ao encontrar a largura nova;
  por isso a alternância foi testada em contêiner descartável.
- Novo alvo `make textprefixcheck`, usando os mesmos parâmetros de conexão
  de `planreviewcheck`. Cria e remove base própria. As fases separadas do
  script permitem testar reinício real entre setup e verify.
- Matriz geral: **167 consultas × três sementes = 501 comparações iguais**,
  incluindo metadados; oito planos controlados corretos. Corpus amplo de
  358 casos manteve 282 MATCH, 60 SAME_ERROR_CODE e 16 pendências conhecidas,
  sem novas divergências. As pendências não são contadas como sucessos.
- Cinco consultas GLPI de atribuição iguais, incluindo a listagem de
  **9.269 chamados**; oito SELECTs do corpus adicional iguais. Persistem
  a diferença de collation e duas diferenças de representação do EXPLAIN.
  CHECK TABLE em tickets, tickettasks, tickets_users e users: OK.
  Heap de nomes dos chamados intacto, com **19.478.244 bytes**.

## Collation continua pendente

Esta entrega corrige prefixos, decisões de plano e recursos da migração.
**Não implementa `utf8mb4_unicode_ci` nem corrige sua restrição UNIQUE.**
Essa collation usa regras UCA 4.0; substituí-la por regras Unicode modernas
sem compatibilidade não resolve a divergência. Comparações, agrupamentos,
buscas, UNIQUE e migração de chaves precisam concordar.
[Referência MariaDB sobre versões UCA](https://jira.mariadb.org/browse/MDEV-27009).

## Evidências

Logs, matrizes e medições por lote (referência interna).
O corpus de controle negativo e a reprodução do crash estão separados dos
resultados finais, para não esconder falhas anteriores.
O contêiner e as exportações temporárias dos chamados foram removidos após
a validação; as evidências conservam hashes e métricas.

SHA256 do pacote audit22:
`ce7c4e0248f996c06f15bb47f9a5fde7fa14ca3537fb33aa6be9ab39259a54cb`.
