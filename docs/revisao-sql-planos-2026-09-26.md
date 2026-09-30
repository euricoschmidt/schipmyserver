> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# Revisão de correção e planos da camada SQL

26/09/2026. Continuação da revisão GLPI, depois da correção do técnico
atribuído. Pacote de laboratório: **0.5.8~glpiaudit18**.
Evidências e patches (referência interna).

## Resultado

A revisão confirmou defeitos que produziam respostas incorretas sem erro
SQL. Foram corrigidas quatro classes: vínculos de GROUP/ORDER com aliases
repetidos, precedência de nomes qualificados, desempate entre NULLs e
isolamento do estado de ordenação/agregação em SQL aninhado. Não são todos
defeitos de parser: envolvem também resolução de colunas e execução.

Na matriz direcionada inicial de 141 consultas, o audit13 tinha **77
divergências de dados/ordem**. São variações construídas para expor essas
classes de defeito, não uma estimativa da porcentagem de consultas do
produto que falha. A matriz foi ampliada para **145 consultas**, executadas
em **três ordens físicas de inserção**: **435 comparações finais iguais** ao
MariaDB em valores e ordem. Há quatro diferenças de tipos do protocolo,
contadas separadamente e ainda abertas.

Não foi medido o armazenamento no kernel isoladamente. O resultado localiza
os defeitos encontrados na camada SQL; não comprova superioridade geral de
desempenho sobre o MariaDB e não equivale a homologação integral do dialeto.

## Correções

### Aliases em GROUP BY e ORDER BY

O executor criava uma imagem independente para cada alias repetido, mas os
ponteiros de agrupamento/ordenação ainda podiam referenciar a imagem anterior.
Isso afetava números, datas, horários, decimais, texto, alias de saída,
posição da coluna e `alias.*`. Contagens por grupos ficavam erradas e
ordenação podia usar outra linha/tabela.

A resolução de GROUP/ORDER foi extraída para uma rotina privada única,
`dbsql_order_resolve.inc`. A mesma rotina é usada na resolução inicial e
depois da criação dos clones. Sem clones não se repete esse trabalho.
As sondas de JOIN corrigidas no audit13 continuam reapontadas.

### Qualificador não pode virar alias de outra coluna

`SELECT p.flag AS n, q.n ... GROUP BY q.n` podia usar `p.flag` como chave,
porque o resolvedor tentava substituir `n` pelo alias de saída mesmo com
`q.` explícito. Havia o mesmo problema no parser de ORDER BY.

Agora a substituição por alias só ocorre em nomes sem qualificador. A
regressão diferencia também **agrupar corretamente** de **ordenar os grupos
corretamente**: corrigir apenas o agrupamento ainda deixava a ordenação
desse caso errada.

### Dois NULLs precisam empatar antes da próxima chave

O comparador rápido verificava a diferença entre indicadores NULL, mas
quando ambos eram nulos ainda podia comparar o conteúdo numérico da união
de valores. Esses bytes não representam um valor válido naquele caso.
O heap do top-N podia conservar a linha errada em `ORDER BY n,id LIMIT ...
OFFSET ...`.

Agora dois NULLs passam diretamente à próxima chave. Foram preservadas a
direção por coluna e as regras de posicionamento de NULL de cada dialeto.

### Ordenação e agrupamento precisam sobreviver a uma subconsulta

A subconsulta executada no WHERE podia substituir o comparador da consulta
externa. Preservar apenas ASC/DESC e os tipos ainda era insuficiente:
subconsultas com GROUP BY também substituíam os mapas de posições usados
para ordenar os grupos externos.

Toda chamada SQL aninhada agora salva/restaura callback, estado do
comparador, regras NULLS, plano/mapas da ordenação agrupada e o acumulador
ativo. O estado adicional é privado; **não houve alteração de ABI pública**.
Uma regressão ordena grupos por data enquanto uma subconsulta correlacionada
agrupa e ordena por outra coluna.

## Escolha de índice

O teste controlado usa 2.048 linhas e oito consultas com resultado conhecido:
predicado seletivo antes/depois de um flag comum, texto ausente, prefixo
textual concentrado e atualização que inverte a seletividade. **8/8 planos
e resultados esperados**. A escolha acompanha os dados atuais, sem estatística
persistente obsoleta nesses cenários.

Isso não torna o planejador um otimizador completo baseado em custo. A
amostragem é limitada; ORDER BY/LIMIT, índices compostos e escolha entre
múltiplos índices elegíveis ainda exigem evolução. O prefixo textual de
16 bytes da tabela GLPI continua gerando 4.781 candidatos para um resultado
no caso já medido. Esta revisão não altera o formato persistido nem
reconstrói índices. Esses custos devem ser apresentados como custo da
consulta completa, separados de um eventual benchmark isolado da engine.

## Compatibilidade que continua aberta

O corpus amplo executou **358 casos** em bases descartáveis, com sessões
novas e comparação de dados, tipos, erros e avisos. Resultado final:

| Classificação | Casos |
|---|---:|
| Correspondência | 282 |
| Mesmo código de erro | 59 |
| Diferença de metadados | 4 |
| Código de erro diferente | 1 |
| Pré-condição/DDL sem suporte | 6 |
| SQL aceito na referência e rejeitado aqui | 3 |
| Diferença de dados | 1 |
| Aceitou operação rejeitada pela referência | 1 |
| Diferença de avisos | 1 |

Esses **17 casos fora das duas primeiras classes não são sucessos**. Os
resultados foram preservados, sem reclassificar falta de suporte como aprovação.

O ponto mais importante pendente é **collation**: `utf8mb4_unicode_ci` é
declarada, mas comparações continuam binárias em caminhos relevantes. O
corpus demonstra diferença para caixa/acentos e permite inserir `ABC` e
`abc` em UNIQUE onde MariaDB rejeita a segunda inserção. Isso afeta correção
e unicidade, não apenas apresentação ou desempenho. Exige implementação
coerente entre comparação e índice, com estratégia para índices existentes;
não foi mascarado nem alterado nesta revisão.

Outras pendências registradas: identificadores Unicode limitados por bytes,
aliases longos, generated columns/views, metadados de algumas conversões e
tipos, código de divisão por zero e contagem de avisos. Na matriz direcionada,
três subconsultas escalares numéricas são anunciadas como texto no protocolo,
e uma negação numérica tem largura de tipo diferente. Os valores coincidem,
mas clientes que dependem dos tipos precisam dessa distinção documentada.

## Testes permanentes e reprodução

- `test/sql_plan_review.py`: 145 consultas, datas/NULL/decimais/texto,
  aliases diretos e posicionais, agrupamentos, subconsultas e colisões de
  nomes. Sementes 20260926, 73 e 999 variam a ordem física de inserção.
- `test/sql_plan_choices.py`: oito decisões de acesso em distribuição
  controlada, incluindo alteração da seletividade por UPDATE.
- `test/groupstress.c`: **232 verificações, zero falhas** após incorporar
  as regressões; SQL **851/0**, dialeto **506/506**, PostgreSQL **333/0**
  com uma divergência anteriormente declarada.
- ASan/UBSan/LeakSanitizer: **232/0**, sem diagnósticos, com
  `UBSAN_OPTIONS=halt_on_error=1`. dbsql, dbflat e dbvar instrumentados;
  demais bibliotecas normais.
- Triggers **29/0** e transações **43/0**, incluindo execução aninhada.

Com dois servidores isolados já iniciados:

```sh
make planreviewcheck PLANREVIEW_PORT=23316 \
  PLANREVIEW_SOCKET=/run/mysqld/mysqld.sock
```

Os scripts criam e removem suas próprias bases de nomes aleatórios. Requerem
Python/PyMySQL e acesso administrativo **somente aos servidores de teste**.
O alvo falha em diferença de dados/ordem ou plano fora do esperado. Tipos
são relatados separadamente; `PLANREVIEW_FLAGS=--strict-metadata` também
falha pelas quatro diferenças conhecidas, sem ignorá-las. Esse alvo foi
adicionado ao Makefile; não foi configurado um serviço externo de CI.

## Pacote e limites operacionais

O `.deb` audit18 foi instalado no contêiner descartável do Subspace antes
do laboratório GLPI. O serviço principal do Subspace e a produção GLPI
não foram atualizados. Nenhum dado de aplicação ou vínculo foi corrigido
manualmente, reimportado ou reindexado por esta revisão.

SHA-256: `0ddabd4e8f6854c1b00f291c996c58b930c3ccaf2b3f08ffb41670ab4e4fbefa`.

## Conferência no GLPI real

Audit18 ativo no laboratório `10.100.2.53`. A comparação da listagem de
atores continua igual ao MariaDB nos **9.269 chamados**, sem regressão da
correção do técnico. Os **12 cenários amplos comparáveis** coincidem; o
cenário de crontasklogs continua excluído por diferenças dos dados. O corpus
GLPI mantém oito SELECTs iguais e as diferenças conhecidas de collation e
formato de EXPLAIN.

CHECK TABLE de tickets, tarefas, vínculos e usuários: OK. Heap de nomes:
**19.478.244 bytes**, sem crescimento. Na rodada focada, texto ausente ficou
em 0,240 ms, COUNT textual presente em 2,232 ms e busca textual ordenada em
2,936 ms, preservando os ganhos anteriores. Valores de parede não provam
ganho causal deste pacote; o trabalho desta etapa é de correção.

A consulta GLPI `or_scan` variou de 8,01 ms no registro anterior para
11,77 e 12,10 ms nesta rodada; isso permanece registrado, sem declarar
ausência geral de regressão. A CPU somada dos workers e a repetição também
mostraram variação, inclusive CPU por consulta superior à mediana de parede
em outro caso, sinal de que esse método pode incorporar carga concorrente.
Um controle A/B em tabela sintética de 10.000 linhas, no mesmo contêiner,
mediu o caminho de expressões em 3,35 ms/3,25 ms CPU no audit13 e
3,03 ms/2,95 ms CPU no audit18; a repetição audit18 deu 3,17/3,10 ms.
O caminho indexado ficou em 1,60/1,59 ms (1,57 ms na repetição).
Esse controle não reproduziu a piora, mas não substitui isolamento da
carga GLPI completa. Não se atribui essa variação à engine no kernel.

Uma avaliação técnica deve usar o contrato realmente verificado: resultados
e ordem, metadados, erros, collation, planos e tempo de CPU são dimensões
distintas. Os testes novos tornam as falhas corrigidas reproduzíveis e
detectáveis em regressão; as pendências acima impedem afirmar compatibilidade
integral com MariaDB.
