> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# JOIN com ORDER BY: continuidade da análise GLPI

**Atualização:** primeira implementação e validação concluídas em pacote
de teste, com os limites abaixo preservados. Ver
[resultados medidos](join-order-index-2026-09-27.md).
O restante deste documento registra a análise anterior à implementação.

Revisão de código e do diálogo **Analisar migração GLPI e SQL**,
thread `01a0df04-2e4b-7190-88ef-9291d9f31c06`, incluindo a correção REDCap
0.5.9-1 e a revisão 0.5.9-2. Não implementa uma nova otimização nem atribui
ganho medido a uma alteração ainda não realizada.

## O que já foi resolvido

O diálogo registra correções que precisam ser preservadas:

- audit22: índice de prefixo não garante a ordem do texto completo;
- audit34: deduplicação deve anteceder o corte de DISTINCT/LIMIT;
- isolamento do estado de ordenação/agregação em consultas aninhadas;
- audit41: UNIQUE composto não prova unicidade do prefixo, e componentes
  anuláveis podem tornar um índice incompleto para a sondagem do JOIN;
- audit44: tratamento do componente NULL normalizado em índices duplicados;
- 0.5.9-1: heap top-N no JOIN conserva LIMIT+OFFSET candidatos e evita o
  excesso de memória que derrubava a consulta do REDCap;
- 0.5.9-2: slots apagados esperados não inundam o logger padrão.

O heap resolve o espaço da ordenação, mas o executor continua avaliando
os candidatos. A confirmação do benchmark mediu 6,27 s por mil execuções
no SchipDB, contra 0,12 s no PostgreSQL e 0,05 s no MariaDB. São medições
anteriores desta sessão, não resultados de uma nova implementação.
Medições e planos (referência interna).

## Bloqueios localizados no código

Referências em `lib/libschip/src/dbsql.c`, linhas da revisão inspecionada:

| Ponto | Comportamento atual | Melhoria possível |
|---|---|---|
| `sql_join_inverter`, 14632 | Recusa inversão se `p->orderby_var` existe | Considerar uma direção que satisfaça o ORDER BY, com prova de validade e custo |
| Executor JOIN, 15418 | `c.need_sort` é ativado sempre que há ORDER BY sem agregação | Dispensar ordenação quando o fluxo do JOIN preserva toda a ordem solicitada |
| `sql_scan_orders_by`, 11274 | Já valida parte das condições no SELECT simples | Compartilhar a prova de ordem com JOIN, sem duplicar os guardas |
| `sql_join_fundo`, 14976 | No caminho de sort, acumula antes de aplicar LIMIT | No fluxo comprovadamente ordenado, emitir e parar após os resultados necessários |
| EXPLAIN, 11358 | Usa o critério do scan simples, separado da decisão do JOIN | Consumir a mesma decisão de acesso do executor |

O comentário de `sql_join_inverter` ainda diz que o executor não ordena.
Isso ficou desatualizado com a implementação de sort/heap; remover apenas
a proibição de inverter não basta para tornar o novo plano correto.

## Plano recomendado

Para a consulta do benchmark:

```sql
SELECT a.id,b.v
FROM cpu_t a JOIN cpu_t b ON b.id=a.id
ORDER BY b.v DESC LIMIT 1;
```

O candidato desejado dirige por `b`, percorre um índice compatível com
`b.v DESC`, sonda `a.id`, aplica ON/WHERE completos e encerra após a primeira
linha válida. Se o primeiro candidato não casar ou for rejeitado pelo filtro,
continua buscando. LIMIT não pode ser aplicado à tabela isolada antes do JOIN.
OFFSET conta linhas válidas do resultado, incluindo a multiplicidade dos JOINs.

Na consulta REDCap, o candidato correspondente parte do histórico pela
ordem de `h.ch_id`, encontra o cron e verifica `cron_enabled`. Deve prosseguir
enquanto encontrar crons desabilitados ou sem correspondência. Confirmar
no catálogo a chave, sua cobertura e a nulabilidade antes de habilitar o plano.
O filtro de data da consulta externa deve permanecer depois do LIMIT interno;
empurrá-lo para dentro alteraria o significado da consulta.

Não tornar essa escolha incondicional: se outro acesso já encontra uma linha
por igualdade única, esse acesso pode ser mais barato que percorrer muitos
registros do índice de ordenação. Comparar os candidatos com os mecanismos
existentes, preservando o plano atual quando a evidência de custo não bastar.

## NULL: restrição importante do benchmark original

`cpu_t.v` foi criada como `INT`, sem NOT NULL. Ter inserido apenas valores
não nulos no benchmark não prova que o esquema garanta isso.

A implementação atual tem dois comportamentos distintos em `dbflat.c`:

- `Tkey_hasnull`, 573: UNIQUE omite chaves com componente NULL;
- `Tkey_gather`, 523: índice não único conserva a linha, com componente NULL
  normalizado em bytes zero. Isso não garante a posição SQL de NULL na ordem.

Portanto, é incorreto dizer que todos os índices atuais omitem NULL.
O comentário em `sql_choose_scan_on` ainda generaliza essa omissão; a guarda
conservadora contra ordenar coluna anulável continua importante, por razões
distintas conforme o tipo de índice. `sql_key_indexa_tudo` também deve continuar
sendo usado para verificar a cobertura dos componentes da chave.

O primeiro caminho seguro pode se restringir a colunas NOT NULL ou a uma
prova válida de rejeição de NULL pelo predicado obrigatório. Para acelerar
também a consulta original anulável, será necessário provar/tratar a ordem
dos nulos, respeitando o dialeto e NULLS FIRST/LAST. Amostragem de 64 posições
não serve como prova de ausência de NULL. Não alterar a fixture para NOT NULL
e apresentar esse ganho como se fosse a otimização do caso original.

## Escopo inicial e reaproveitamento

Começar com INNER JOIN de duas tabelas, igualdade simples, LIMIT pequeno,
ORDER BY direto de uma coluna do lado que dirige e índice completo com ordem
compatível. Preservar o heap como alternativa. Manter inicialmente fora do
atalho LEFT/FULL, CROSS/LATERAL, DISTINCT, agregações, expressões de ordenação
e ordens que dependam de colunas da tabela interna.

Reaproveitar `sql_join_swap`, a preparação de aliases/sondagens, a navegação
da árvore e a emissão existente. A decisão de acesso deve ser pequena, por
execução, compartilhada com EXPLAIN; evitar copiar o plano SQL inteiro ou
deixar uma decisão dependente de parâmetros persistir indevidamente no cache.
Preservar as proteções de owner/alias, prefixos textuais, collation,
largura/precisão e componentes de UNIQUE já corrigidas no diálogo.

Depois, ampliar para ordens compostas somente quando o índice garantir a
sequência completa, incluindo direções e desempates. Não basta a primeira
coluna estar ordenada. Um índice de prefixo textual também não basta.

## Validação proposta antes de publicar

Reutilizar a matriz `test/join_topn_review.py` e acrescentar: ordens invertidas
de FROM, self-join, ASC/DESC, duplicatas e empates determinísticos, zero linhas,
nenhum/parcial match, filtros rejeitando os primeiros candidatos, OFFSET,
NULL misturado a zero/negativos, UNIQUE composto anulável e prefixos textuais.
Exigir equivalência de resultados e coerência entre EXPLAIN e execução.
Nos casos com empates sem desempate explícito, comparar a semântica permitida,
não exigir uma ordem que a consulta não especifica.

Medir CPU e, idealmente, quantidade de candidatos/sondagens, incluindo um
controle com filtro único muito seletivo para detectar regressões de escolha.
Compilar localmente e instalar cada versão testada por `.deb` no Subspace,
conforme a instrução do usuário. Nenhum novo teste/deploy foi feito nesta revisão.

## Referências técnicas

O uso de índice compatível para evitar processar o restante em ORDER BY/LIMIT
é documentado pelo [PostgreSQL](https://www.postgresql.org/docs/current/indexes-ordering.html).
A documentação também explicita direções de varredura e posição dos nulos.
O [MySQL](https://dev.mysql.com/doc/refman/8.4/en/order-by-optimization.html)
detalha condições e limitações do aproveitamento do índice para ORDER BY.
