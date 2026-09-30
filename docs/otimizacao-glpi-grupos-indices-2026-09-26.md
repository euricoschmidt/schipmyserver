> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# GLPI: acumuladores compactos e escolha de índices

**Continuação:** a [terceira etapa](otimizacao-glpi-texto-fluxo-2026-09-26.md)
implementou igualdade textual indexada e contagem de grupos em fluxo,
validada no pacote `glpiaudit6`. Este texto registra o estado de `glpiaudit5`.

26/09/2026. Continuação autorizada da [auditoria anterior](auditoria-glpi-2026-09-26.md).
O custo excessivo de GROUP BY foi reduzido na camada SQL, sem alterar a ABI
pública nem o formato dos dados. A escolha entre índices numéricos e temporais
passou a considerar seletividade amostrada. Isso melhora os casos medidos,
mas não demonstra superioridade geral do motor sobre MariaDB/InnoDB.

## Implementação

### Estado dos grupos

`lib/libschip/src/dbsql_agg.inc` define um estado privado com arrays dimensionados
pelas colunas, agregados de expressão, chaves e tabelas efetivamente presentes
no plano resolvido. Os payloads ficam em blocos estáveis de 64 grupos; o vetor
de cabeçalhos pode crescer sem invalidar os ponteiros. A liberação funciona
também depois da reordenação dos cabeçalhos. Agregados sem GROUP BY conservam
um único buffer fixo na pilha. `Tsql_agg` público permanece inalterado.

Para o formato `SELECT id,name,COUNT(*) ... GROUP BY id,name ORDER BY id`,
o cabeçalho privado mede 560 bytes e o payload, 1.200 bytes. Com 9.269 grupos,
capacidade geométrica de 16.384 cabeçalhos e 145 blocos de payload, a reserva
dessas estruturas cai de **578.027.520 para 20.311.040 bytes**: aproximadamente
**551,3 para 19,4 MiB**, redução de 96,5%. É cálculo de layout/capacidade,
não medição de RSS total; hash, ordenação, resultados e alocador são adicionais.
Ainda há arrays dimensionados por coluna que um COUNT simples não utiliza;
especialização por tipo de agregado pode reduzir mais.

O caminho de limpeza também passa a liberar os valores textuais de MIN/MAX
sem depender da antiga identificação incompleta dos tipos dinâmicos.
Falha de orçamento dos blocos devolve erro explícito, e uma consulta posterior
continua funcionando.

### Seleção de acesso

`lib/libschip/src/dbsql_scan_cost.inc` compara candidatos elegíveis do AND externo
com até **64 posições estratificadas** do mapa de registros, sem alocação,
movimentação do cursor ou estatística persistente. Os valores são comparados
na representação nativa, respeitando NULL e slots apagados. A consulta continua
avaliando o WHERE completo: a amostra escolhe o acesso, não decide resultados.

Aplicação: índices concorrentes diferentes, tabela com pelo menos 256 slots,
mapa completo e comparações numéricas/temporais suportadas. São necessários
16 registros vivos na amostra. Condições opacas, IN, correlação, representação
não suportada e evidência insuficiente conservam a heurística anterior.
Empates usam prioridade e nome do índice, evitando depender apenas da ordem
textual dos filtros nos casos amostrados. Igualdade em índice único simples
continua prioritária; prefixo de índice único composto deixa de ser tratado
como prova de unicidade.

No laboratório, estas duas consultas agora escolhem `status`:

```sql
EXPLAIN SELECT id FROM glpi_tickets WHERE is_deleted=0 AND status=1;
EXPLAIN SELECT id FROM glpi_tickets WHERE status=1 AND is_deleted=0;
```

A combinação `is_deleted=0 AND date>='2024-01-01' AND date<'2025-01-01'`
agora escolhe `date`, também nas duas ordens dos filtros. Não há nomes de GLPI
ou de suas tabelas nas regras. A amostra é refeita na escolha de acesso e os
testes verificam mudança de distribuição após UPDATE.

Limites: 64 posições podem errar em distribuições adversas; não são histogramas
nem um otimizador completo por custo. Não compara todos os prefixos compostos,
index merge, custo de ordenação/LIMIT ou ordem geral dos JOINs. O EXPLAIN ainda
mostra `rows` total, não a estimativa da amostra, e `possible_keys` incompleto.

### Vazamento em EXPLAIN

A execução retornava por `if(pp->explain) return sql_exec_explain(pp)` antes da
liberação do plano não adotado pelo cache. Seis EXPLAINs dos novos testes
expuseram **18.762.528 bytes em seis alocações** no LeakSanitizer. O retorno
agora libera o plano que continua pertencendo à chamada, preservando os planos
adotados pelo cache. A mesma suíte passou sem diagnóstico após a correção.

## Medição no GLPI real

Comparação entre o término da primeira etapa (`glpiaudit2`) e `glpiaudit5`,
no mesmo laboratório `10.100.2.53`. Mesma metodologia PDO/TCP, leitura integral,
aquecimento, mediana de parede e CPU do servidor por `/proc/*/stat`.
Ticks de 10 ms, carga externa e número variável de repetições limitam precisão.
Os arquivos brutos incluem a repetição da rodada para expor a variação.

| Consulta | audit2, parede ms | audit5, parede ms | CPU audit2 → audit5, ms/consulta | MariaDB, mesma rodada ms |
|---|---:|---:|---:|---:|
| GROUP BY id | 273,734 | 62,803 | 313,333 → 56,429 | 17,836 |
| GROUP BY id,name | 279,557 | 89,518 | 363,333 → 85,000 | 52,150 |
| GROUP BY tickets_id | 213,833 | 16,157 | 190,000 → 14,286 | 7,390 |
| JOIN + GROUP BY, top 5 | 155,352 | 34,447 | 153,333 → 37,222 | 23,549 |
| is_deleted + faixa de data | 3,666 | 1,382 | 3,729 → 1,300 | 4,668 |
| Igualdade textual | 2,996 | 3,033 | 2,880 → 2,989 | 0,254 |

Na repetição, os três GROUP BYs ficaram em 62,991 / 91,870 / 16,137 ms,
e o JOIN em 31,764 ms. O JOIN MariaDB variou de 23,549 para 45,749 ms;
não é adequado declarar vencedor geral desse cenário. Os GROUP BYs ainda
ficam atrás do MariaDB, embora a diferença tenha diminuído muito.

Os **12 cenários de tickets/tarefas** coincidiram integralmente nas duas
rodadas. `glpi_crontasklogs` permanece excluído: as bases possuem conteúdo
diferente. No corpus de compatibilidade, oito SELECTs coincidem e a ordenação
textual continua divergente pela collation; dois registros adicionais de
EXPLAIN têm formato/cardinalidade diferentes entre servidores, não resultados
SELECT incorretos. O índice escolhido `status` coincide nas duas ordens.
O heap `glpi_tickets.name.var` permaneceu em 19.478.244 bytes.

As consultas com OR tiveram variação relevante entre rodadas. Para investigar,
foi feita uma sequência de pacotes instalados **audit5 → audit3 → audit5**,
com aquecimento e até 300 repetições por consulta. Audit3 já contém grupos
compactos e conserva a escolha de índices anterior à amostragem:

| Consulta | audit5 A, ms | audit3 controle, ms | audit5 B, ms |
|---|---:|---:|---:|
| Faixa de data | 1,311 | 1,318 | 1,303 |
| is_deleted + faixa de data | 0,929 | 2,446 | 1,365 |
| OR com acesso indexado | 2,952 | 5,605 | 2,927 |
| OR com varredura | 6,250 | 7,535 | 7,356 |

Todos os resultados coincidiram com MariaDB. A rodada completa tinha mostrado
5,76 ms no OR indexado e 12,28 ms na varredura; a repetição e o controle não
sustentam atribuir regressão estável à mudança. Também não se reivindica ganho
causal da amostragem nesses ORs: ela não escolhe entre acessos concorrentes
nesses casos. As medições expõem ruído/carga que requer ambiente mais controlado.

## Validação e instalação

- `groupstresscheck`: **37 verificações, zero falhas**. Confere todos os 1.024
  grupos com COUNT, SUM, MIN, MAX, AVG, DISTINCT de expressão, MIN/MAX textual,
  GROUP_CONCAT ordenado; HAVING/ORDER BY ocultos; LEFT JOIN; orçamento e retomada;
  seletividade, ordem dos filtros, PK, UPDATE, NULL e exclusões.
- Controle com executor anterior: a mesma fixture mista falha sob 32 MiB;
  o estado compacto passa. O orçamento de 1 MiB falha explicitamente.
- Executor `dbsql.c` instrumentado com ASan/UBSan e detecção de vazamentos:
  **37/0, sem diagnósticos** na versão final. Demais bibliotecas desse teste
  usam o build normal; não equivale a instrumentar todo o processo.
- `sqlcheck`: **851/0** após a última correção. `dialetocheck`: **506/506**;
  `pgcheck`: **333/0, uma divergência declarada**, com grupos e seletividade
  já implementados, antes da correção pontual de liberação do EXPLAIN.
- `.deb` final instalado em contêiner Ubuntu do Subspace com orçamento de
  32 MiB: conferidos **1.024 grupos exatos**, COUNT e escolha `kg` nas duas
  ordens dos filtros; depois instalado no laboratório.

O teste antigo de crescimento tinha fixture fora da precisão de `comissao`
(precisão 4, escala 2). Os 300 valores agora vão de 0,0 a 29,9; mantêm os
300 grupos e os estágios de crescimento, com expectativas ajustadas.
O target de build passa a depender também das bibliotecas para evitar testar
um executável ligado contra SQL antigo.

Pacote: `0.5.8~glpiaudit5`, SHA-256
`fe1ad8c63e12456923c8f6c26c791d3153c1c9e64be5d9882640fd667f951503`.
Produzido em `build/` e `/tmp/glpi-audit-packages`, sem publicar release estável.
Contém a árvore de trabalho anterior e estas mudanças; não é patch isolado
sobre o último commit. Produção GLPI não foi alterada. Serviço principal do
Subspace permanece **0.5.7 ativo**. Laboratório termina em **glpiaudit5 ativo**.

## Trabalho ainda necessário

1. Índices textuais e collation coerente com o contrato SQL; a igualdade por
   `name` continua em varredura e cerca de 12 vezes mais lenta neste caso.
2. Agregação em fluxo sobre índice ordenado e top-N por grupo; ainda há
   materialização evitável e os GROUP BYs permanecem atrás do MariaDB.
3. Custos de prefixos compostos, ordenação/LIMIT e JOIN, com contadores reais
   de linhas visitadas, sondagens e memória no EXPLAIN.
4. Ampliar o corpus com SQL efetivamente emitido pelos fluxos do GLPI.
   Esta etapa não elimina todas as lacunas do parser/resolvedor e não é
   certificação de compatibilidade integral do aplicativo.

[Evidências reproduzíveis](otimizacao-glpi-2026-09-26/README.md).
