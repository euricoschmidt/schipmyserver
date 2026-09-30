> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# GLPI: igualdade textual indexada e contagem de grupos em fluxo

Atualização: a [quarta etapa](otimizacao-glpi-metadados-custo-textual-2026-09-26.md)
cobre custo de prefixos textuais, metadados qualificados e uma correção crítica
no armazenamento de VARCHAR alterado. Os limites descritos abaixo representam
o estado do pacote audit6.

26/09/2026. Terceira etapa da continuação autorizada. A [etapa anterior](otimizacao-glpi-grupos-indices-2026-09-26.md)
reduziu os acumuladores e introduziu amostragem de seletividade numérica.
Esta etapa habilita igualdade indexada de VARCHAR e evita materializar os
grupos em contagens cuja ordem já é garantida pelo índice.

## Igualdade textual

Antes, o planejador excluía os tipos textuais, mesmo quando havia índice.
Agora `VARCHAR = literal` pode dirigir a leitura, conservando os critérios
de elegibilidade do AND externo, exclusão de condições negadas e cobertura
do índice. Índice UNIQUE composto com componente anulável continua rejeitado
quando pode omitir linhas necessárias.

O índice guarda bytes de conteúdo, frequentemente apenas um prefixo; o campo
VARCHAR no registro contém um cabeçalho `Tvarlen`. A implementação prepara
a semente com os bytes do literal e zero-padding, sem passar o cabeçalho
à árvore. A parada compara o prefixo físico da chave. **O WHERE completo
sempre confirma o texto**, inclusive em consultas com um único predicado.
Isso evita parar ao encontrar outro texto que compartilha o prefixo, ou
contar todos os textos desse bloco como iguais. O bloco de chave zero pode
conter NULL e string vazia; o filtro mantém a distinção.

O caminho de coleta de recids de UPDATE/DELETE agora compartilha a mesma
preparação de semente do SELECT. Não houve alteração de representação,
reconstrução dos índices ou mudança de ABI pública.

Escopo: igualdade de VARCHAR, inclusive índices de prefixo e primeiro campo
de chave composta elegível. CHAR, LIKE, IN textual, desigualdades e correlação
textual conservam os caminhos anteriores. A comparação continua binária,
como no executor existente; a mudança não implementa `utf8mb4_unicode_ci`.

**Limite de custo:** um prefixo comum pode trazer muitos candidatos. A amostra
de seletividade introduzida na etapa anterior ainda cobre somente tipos
numéricos/temporais; candidatos textuais não ganham estimativa de custo por
este trabalho. Assim, ainda é necessário comparar a seletividade do prefixo
e o custo de buscar os valores externos com uma varredura. O índice estar
preenchido no EXPLAIN não significa que o plano seja globalmente ideal.

## Contagem em fluxo

O novo `lib/libschip/src/dbsql_group_stream.inc` reconhece um caso com prova
de contiguidade: chave numérica integral não anulável, com largura completa
no primeiro componente do índice escolhido, GROUP BY dessa coluna e COUNT(*).
Colunas adicionais de agrupamento são permitidas quando a primeira chave é
única e simples; nesse caso cada grupo contém uma única linha. É o caso
de agrupar tickets por `id,name` com ordenação por `id`.

Os grupos são emitidos na mudança da chave, usando um único acumulador.
Desaparecem o vetor de grupos, o hash e a ordenação final nesses casos.
O estado de agregação passa a ser constante no número de grupos: um buffer
fixo público de 35.280 bytes e seu cabeçalho privado, em vez dos cerca de
19,4 MiB calculados para o caso de 9.269 grupos na etapa anterior. Isso não
inclui buffers de protocolo/resultados nem representa RSS total do processo.

O caminho exige seleção apenas de chaves de grupo e COUNT(*) simples,
sem WHERE, HAVING, JOIN, DISTINCT ou OFFSET. Aceita ordenação simples pela
chave, ASC/DESC e LIMIT, incluindo zero. SUM, COUNT(coluna), expressões,
ordenação por agregado e demais situações permanecem no executor geral.
Não se aplica a grupos textuais com índice de prefixo.

`EXPLAIN` acrescenta **`Streaming group-by`** quando essa implementação será
utilizada. Os demais limites do EXPLAIN permanecem: `rows` ainda representa
o total físico, e não uma contagem observada de trabalho.

## Resultados no laboratório

Mesmo host `10.100.2.53`, PDO/TCP em loopback, resultados completamente lidos,
aquecimento e repetições. CPU: soma de `utime+stime` em `/proc/*/stat`, ticks
de 10 ms. Mantidos os scripts da primeira auditoria. Há carga/variação externa;
os arquivos brutos contêm as duas rodadas para não esconder essa limitação.

| Consulta | audit5, mediana ms | audit6, mediana ms | CPU audit5 → audit6, ms/consulta | MariaDB na rodada audit6, ms |
|---|---:|---:|---:|---:|
| GROUP BY id | 62,803 | 14,577 | 56,429 → 11,282 | 18,518 |
| GROUP BY id,name | 89,518 | 20,951 | 85,000 → 16,538 | 51,677 |
| GROUP BY tickets_id | 16,157 | 9,623 | 14,286 → 7,358 | 7,347 |
| Igualdade textual sem resultado | 3,033 | 0,237 | 2,989 → 0,133 | 0,286 |

Na repetição, os três agrupamentos ficaram em **14,541 / 21,244 / 9,864 ms**;
o MariaDB, em **17,487 / 51,980 / 7,294 ms**. A igualdade textual sem resultado
ficou em **0,236 ms**, com índice `name`. Os dois primeiros agrupamentos
superaram MariaDB nestas medições; o agrupamento por tickets_id ainda não.
Esses resultados não demonstram superioridade geral da engine de armazenamento.

Foi acrescentada uma busca pelo nome real do ticket `id=5000`, retornando
`id,name ORDER BY id`. O índice `name` foi utilizado e o resultado coincidiu
com MariaDB nas duas rodadas. As medianas foram **4,299 e 2,267 ms**. Esse
caso com prefixo compartilhado mostra por que o ganho da busca sem resultado
não deve ser generalizado para toda igualdade textual. Não foi produzido
um controle audit5 desse novo cenário; não se afirma ganho causal nele.

Todos os **12 cenários comparáveis de tickets/tarefas** coincidiram integralmente
com MariaDB em ambas as rodadas. O cenário de `glpi_crontasklogs` continua
excluído por diferença de dados. O corpus de compatibilidade mantém oito
SELECTs iguais e a divergência conhecida de ordenação textual/collation;
os dois registros de EXPLAIN têm formatos e estimativas diferentes.

O heap real `glpi_tickets.name.var` terminou com **19.478.244 bytes**, o mesmo
tamanho das etapas anteriores. Não houve compactação/truncamento dos dados.

## Verificação e pacote

- **139 testes específicos, zero falhas**: colisão de prefixo com duplicata
  posterior; textos de 1 KiB; VARCHAR compacto e normal; índice composto;
  UNIQUE completo e incompleto; NULL/string vazia; espaços finais, caixa e
  acentos; OR; UPDATE e DELETE. Os testes de fluxo comparam todas as linhas
  contra o executor geral, inclusive ASC/DESC, LIMIT 0/3 e conjunto vazio.
- **851 verificações SQL, zero falhas**; dialeto **506/506**; PostgreSQL
  **333/0, uma divergência declarada**.
- `dbsql.c` recompilado com ASan/UBSan e LeakSanitizer: **139/0, sem diagnósticos**.
  As outras bibliotecas do teste permanecem no build normal.
- `.deb` instalado em contêiner Ubuntu no Subspace, orçamento de 32 MiB:
  2.048 linhas, **257 grupos conferidos integralmente**, DESC/LIMIT e busca
  textual com colisão/duplicata. Heap permaneceu em **43.988 bytes** após
  vinte buscas por literais longos. Contêiner removido depois da validação.
- Depois da validação isolada, instalado no laboratório, serviço ativo.
  Produção GLPI não foi atualizada, nem o serviço principal do Subspace.

Pacote **`0.5.8~glpiaudit6`**, SHA-256:
`ff135439e04487bc58050ef11ecc5b315ff79ff09cbb19417b400efa5dd4704f`.
Arquivos em `build/` e `/tmp/glpi-audit-packages`; não publicado como release
estável. Inclui as modificações anteriores da árvore de trabalho.

## Pendências identificadas

1. Estatísticas/custo de prefixos textuais e redução de leituras repetidas de
   VARCHAR externo durante a navegação indexada.
2. Collation Unicode consistente entre filtro, agrupamento, ordenação e índice.
3. Estender agregação em fluxo a outros agregados/filtros, e otimizar JOIN/top-N.
4. Compatibilidade de metadados: reproduzido `SHOW CREATE TABLE glpi.glpi_tickets`
   retornando erro 1146, enquanto selecionar o banco `glpi` e executar
   `SHOW CREATE TABLE glpi_tickets` funciona. O roteador em `src/mymeta.c`
   lê somente o primeiro identificador nesse comando. Não foi corrigido
   nesta etapa; é um caso concreto adicional para o corpus do parser.

[Evidências e reprodução](otimizacao-glpi-texto-fluxo-2026-09-26/README.md).
