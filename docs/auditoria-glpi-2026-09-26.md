> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados. Proprietario e confidencial. -->

# Continuidade da migração GLPI: correção, índices e desempenho

**Atualização posterior:** a continuação autorizada implementou acumuladores
compactos, estimativa limitada de seletividade e correção de vazamento no
EXPLAIN. Consulte os [resultados da segunda etapa](otimizacao-glpi-grupos-indices-2026-09-26.md).
O texto abaixo registra o estado ao término da primeira etapa (`glpiaudit2`).

26/09/2026. **Há falhas na camada SQL que desperdiçam a velocidade do armazenamento e, em alguns casos, devolvem resultados errados.** Não há evidência nesta análise para atribuir toda a diferença ao parser nem para concluir que a engine é globalmente mais lenta que o InnoDB. Também não foi feito um benchmark isolado do motor para comprovar superioridade geral sobre ele.

## Contexto recuperado e escopo

Recuperado o diálogo iniciado em 25/09/2026 sobre migrar GLPI 11.0.8 de `10.100.2.171` para o laboratório `10.100.2.53`. A conversa contém 39 entradas de usuário e termina durante a investigação de `JOIN + GROUP BY`, após interrupções. Fonte local: a árvore privada de desenvolvimento. Foram lidos também plano, walkthrough e scripts da mesma sessão; o walkthrough estava atrasado em relação ao fim da conversa.

O histórico inclui correções de derivadas no FROM, tratamento de crases, abertura/fechamento de bancos por worker, VARCHAR compacto, faixas de data e ordenação de grupos. Afirmações anteriores de funcionamento integral não são sustentadas pelos testes desta retomada.

Revisados o servidor e a libschip locais, já com alterações não commitadas. As mudanças desta sessão estão em `lib/libschip/src/dbsql.c`, `schipmyserver/test/sqlsmoke.c` e estes registros. As alterações anteriores nos demais fontes foram preservadas. O pacote contém a árvore de trabalho existente, além destas correções; não é um patch isolado sobre o último commit.

Validado `.deb` instalado em contêiner descartável no Subspace, com comparação entre o pacote anterior e o novo. Depois, atualizado **somente o laboratório GLPI** para `0.5.8~glpiaudit2`. O serviço principal do Subspace continua na versão anterior; a produção `10.100.2.171` não foi alterada.

## Falhas reproduzidas e corrigidas

### 1. Fusão de faixa usava limite dentro de OR

```sql
SELECT COUNT(*) FROM glpi_tickets
WHERE id >= 1 AND (id < 3 OR id > 9000);
```

O pacote anterior retornava **1**; a expressão equivalente sem acesso indexado e o MariaDB retornavam **313**. O loop que escolhia a faixa validava os predicados obrigatórios do AND externo, mas o loop que efetivamente copiava o limite superior não repetia essa validação. Assim, uma alternativa do OR encerrava a leitura inteira.

Corrigido em `sql_choose_scan_on`: somente condições garantidas pelo AND da raiz podem limitar a faixa. Acrescentadas regressões de OR com faixa temporal e controle de faixa simples. A versão final devolve 313. A consulta antiga aparentemente rápida estava errada; seu tempo não deve ser usado como desempenho válido.

### 2. SELECT agrupado escrevia no heap de VARCHAR

`sql_group_restore` relia a linha representativa e depois chamava `Tvar_fromchar(..., Tvar_flg_rec)` para reconstruir as colunas agrupadas a partir do texto de exibição. Para VARCHAR com conteúdo externo, essa chamada chegava a `Tvarlen_write`: lock exclusivo, escrita e crescimento do `.var` durante SELECT. Dentro de uma transação, o caminho de reuso também pode escrever no bloco existente; essa variante é risco apontado pelo código, não teste de corrupção realizado nesta rodada.

Prova com dois valores sintéticos, no `.deb` instalado:

| Pacote | Heap antes do SELECT | Heap depois |
|---|---:|---:|
| 0.5.7 anterior | 108 bytes | 212 bytes |
| pacote corrigido, sobre a mesma base | 212 bytes | 212 bytes |

Removida a reconversão: a linha representativa já contém valores completos e tipados. Isso preserva também espaços finais que estavam sendo perdidos. A chave de comparação do grupo continua separada do valor exibido. O arquivo `glpi_tickets.name.var` permaneceu em **19.478.244 bytes** nas verificações finais do laboratório; não foi compactado nem truncado para recuperar espaço antigo.

### 3. Ordenação de VARCHAR de grupos convertia texto em inteiro

O novo ordenador de grupos usava `sql_val_from_str_type`, que não reconhecia `Type_varchar`, `Type_varbin` e `Type_varjson`: caía em `strtoll`. Textos comuns viravam zero e empatavam. Incluídos esses tipos no caminho textual e testes ASC/DESC com LIMIT.

### 4. ORDER BY por alias de agregado ordenava números como texto

`ORDER BY tarefas DESC` sobre `COUNT(k.id)` colocava grupos com **8** acima de grupos com **30**. A preparação de ordenação procurava o tipo da coluna física do ORDER BY; um alias de agregado não possui essa coluna. Corrigida a classificação pelo valor calculado, com comparador genérico tipado. Regressões com SUM 3/8/12, ASC/DESC e desempate por segunda chave. O `JOIN + GROUP BY` final passa a coincidir integralmente com o MariaDB no corpus.

### 5. Ordenador reservava 32 chaves por grupo, mesmo usando uma

O vetor temporário agora usa somente `norderby` valores por grupo. `sizeof(Tsql_val)` é 296 bytes neste build: para 9.269 grupos e uma chave, os valores passam de aproximadamente **87,8 MB para 2,74 MB**, fora pequenos cabeçalhos. Não houve alteração de struct pública/ABI nesta sessão.

## Medição no mesmo host

MariaDB 11.8.6 e SchipMyServer no `10.100.2.53`, ambos por PDO/TCP em loopback, conexões persistentes durante a rodada, leitura completa dos resultados, aquecimento e 3–300 repetições por cenário. Mediana de parede e soma de `utime+stime` dos processos do servidor em `/proc/*/stat`. O tempo de conexão/SSH fica fora da medição.

Os ticks de CPU são de 10 ms e incluem outros trabalhos dos processos observados. A máquina não foi congelada nem dedicada exclusivamente ao teste. Consultas caras tiveram poucas repetições; os números são diagnóstico, não certificação de benchmark. Diferenças pequenas exigem mais amostragem controlada. Os scripts antigos com SSH por consulta não mediam apenas execução SQL; havia também uma comparação posterior mais adequada no mesmo host, recuperada do diálogo.

| Consulta | Schip antes, mediana ms | Schip final, mediana ms | MariaDB na rodada final, ms | CPU Schip antes → final, ms/consulta |
|---|---:|---:|---:|---:|
| PK, id/nome | 0,203 | 0,203 | 0,252 | 0,133 → 0,133 |
| COUNT tickets | 1,087 | 1,512 | 3,854 | 1,033 → 1,450 |
| Faixa de data | 1,304 | 1,376 | 1,561 | 1,279 → 1,336 |
| GROUP BY id com COUNT | 495,806 | 273,734 | 18,018 | 420 → 313,333 |
| GROUP BY id,name com COUNT | 1.192,379 | 279,557 | 50,937 | 1.213,333 → 363,333 |
| GROUP BY tickets_id, tarefas | 190,430 | 213,833 | 7,353 | 180 → 190 |
| JOIN + GROUP BY, top 5 | 188,242 | 155,352 | 37,019 | 183,333 → 153,333 |
| Listagem por data, LIMIT 15 | 3,329 | 3,417 | 0,236 | 3,217 → 3,377 |
| Igualdade textual sem resultado | 3,050 | 2,996 | 0,248 | 2,986 → 2,880 |

Antes, `GROUP BY id,name` perdia espaços e o top 5 do JOIN estava errado; os tempos anteriores descrevem o custo, não equivalência funcional. Na rodada final, todos os 12 cenários sobre tickets/tarefas coincidiram. O 13º cenário, `glpi_crontasklogs`, foi excluído da comparação válida: contagens observadas eram **100.584 no MariaDB e 97.187 no Schip**, com dados de cron divergentes. Não se pode chamar essa diferença de bug de agregação nem de ganho de engine.

O perfil de CPU anterior registrou **18,31% em `clear_page_orig`**, além de alocação de páginas, page faults, desmapeamento e locks. Isso é compatível com o custo de materializar os grupos, não prova de lentidão das buscas do armazenamento.

## Por que ainda perde em consultas complexas

### Acumuladores grandes continuam dominando GROUP BY

`sizeof(Tsql_agg) = 35.280 bytes`: contém arrays dimensionados para 192 colunas e 32 chaves, mesmo num simples COUNT. Para 9.269 grupos, o crescimento geométrico chega a 16.384 slots, aproximadamente **551 MiB somente no vetor de acumuladores**. O ordenador compacto não resolve esse vetor principal. Isso explica por que agrupar poucos estados custa muito menos que agrupar milhares de IDs, mesmo lendo quantidades parecidas de dados.

Próxima mudança estrutural: layout de estado por agregados realmente usados, chave/linha representativa separadas e alocação em blocos. COUNT(*) não deve pagar arrays de SUM, MIN, MAX, DISTINCT e GROUP_CONCAT. Depois, agregar em fluxo quando a ordem do índice servir ao GROUP BY e aplicar top-N a grupos sem materializar toda a ordenação. Essas mudanças **não foram implementadas** nesta sessão.

### Escolha de índice é heurística, não por custo

Em `sql_choose_scan_on`, as prioridades são igualdade única=4, igualdade comum/IN=3, faixa fechada=2, desigualdade=1. Empates preservam a primeira condição. Prova no laboratório:

```sql
EXPLAIN SELECT id FROM glpi_tickets WHERE is_deleted=0 AND status=1;
-- key: is_deleted
EXPLAIN SELECT id FROM glpi_tickets WHERE status=1 AND is_deleted=0;
-- key: status
```

A ordem textual altera o plano. O filtro pouco seletivo `is_deleted=0` também vence uma faixa de data apenas por ser igualdade. Não há distribuição de valores, frequência de duplicatas, estimativa de faixa nem comparação do custo total de leitura+filtro+ordenação. Alterar os scores apenas deslocaria os casos ruins.

`sql_find_key` devolve a primeira chave completa cujo primeiro campo coincide. Não compara todos os índices pelo prefixo composto aproveitável. O planejador de varredura descarta tipos textuais: o índice `glpi_tickets.name` existe, mas igualdade por `name` usa ALL. O teste sem resultado levou cerca de 3 ms no Schip contra 0,25 ms no MariaDB. Liberar esse caminho exige respeitar representação de VARCHAR, prefixos, NULL e collation; simplesmente remover a guarda é arriscado.

Próxima implementação: estatísticas e estimativas baratas por índice, avaliação de todos os prefixos elegíveis, custo de ordenação/LIMIT, seletividade combinada e fallback conservador. As estimativas precisam ser testadas em dados uniformes e muito concentrados e invalidadas/atualizadas com DML. Não inserir nome de tabela/aplicativo nas regras.

### JOIN e EXPLAIN ainda são limitados

`sql_join_inverter` trata duas tabelas com regras locais, sem busca geral de ordem por custo. Há restrições para OUTER JOIN e ORDER BY que exigem preservar semântica. O EXPLAIN atual devolve só a tabela dirigente; `possible_keys` repete a escolhida e `rows` mostra o total da tabela, não a cardinalidade estimada. Portanto não permite enxergar todo o trabalho do JOIN ou confirmar eficiência real.

É necessário mostrar todos os acessos e introduzir contadores observados de linhas visitadas, sondagens, grupos, memória e ordenação. Um EXPLAIN com `key` preenchida não basta para provar bom plano.

## Parser e compatibilidade: o que foi confirmado

O histórico tinha erros reais em derivadas no FROM e em limites de tokens com crases. A implementação atual usa caminhos diferentes: parser normal, reescrita de SQL para derivadas simples e executor específico de derivadas. Essa divisão aumenta a superfície de falhas na combinação de aliases, aspas, filtros e agregações. Evoluir a resolução sobre uma representação única do SQL é mais robusto que acumular substituições textuais.

Corpus adicional no laboratório: **8 de 9 consultas de resultado coincidiram**, incluindo dashboard mensal com crases e SUM(IF), derivada com OR externo, LIMIT interno, DISTINCT interno, LEFT JOIN, NOT BETWEEN e expressão derivada de campo agrupado. Os dois casos EXPLAIN são observações de plano, não testes de igualdade entre produtos.

A divergência restante é ordenação textual: MariaDB usa `utf8mb4_unicode_ci`, enquanto o comparador do Schip usa `strcmp`. Tipos corretos não implementam equivalência Unicode, acentos ou case folding. **A compatibilidade de collation continua aberta** e afeta ORDER BY, GROUP BY, igualdade e índices; precisa de teste diferencial próprio. Não foi alegado que o GLPI inteiro, plugins, upgrades ou todas as consultas estão homologados.

## Validação, entrega e próximos critérios

- `make sqlcheck`: **851 verificações, zero falhas**; antes da retomada, 833/0. Casos novos falharam antes das respectivas correções.
- `make dialetocheck`: **506/506**, zero divergências declaradas pela suíte; cinco casos inválidos ignorados pelo próprio teste.
- `make pgcheck`: **333 verificações, zero falhas, uma divergência declarada** pela suíte.
- `.deb` anterior e novo instalados no contêiner isolado: crescimento do heap, preservação de espaços, ordenação textual/numérica, faixa com OR e derivada verificados pelo protocolo MySQL.
- Pacote final `schipmyserver_0.5.8~glpiaudit2_amd64.deb`, SHA-256 `25b9f10494a03729c2f4c6adb98c28cef1a3b7933eda8644b1f87d80b074bc10`, instalado e serviço ativo no laboratório. Pacote anterior mantido em `/tmp/schipmyserver_0.5.7_amd64.deb` nesse host.
- Esta rodada não alterou formato de catálogo, não reimportou dados e não recuperou o espaço desperdiçado por SELECTs antigos. Não foi publicado release estável.
- Contêiner temporário removido ao fim; serviço principal do Subspace confirmado ativo em 0.5.7. Evidências preservadas no repositório.

Prioridade seguinte: **acumulador compacto por grupo**, depois **estatísticas/planejamento de acessos**, com collation como requisito de correção para habilitar índices textuais. Cada avanço deve comparar resultado, metadados, erros, plano observado, CPU e memória no mesmo dataset. A engine rápida só aparece no tempo total quando a camada SQL evita trabalho desnecessário e preserva o resultado.

Evidências e scripts sem credenciais: [diretório da auditoria](auditoria-glpi-2026-09-26/README.md).
