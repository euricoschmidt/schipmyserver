> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# JOIN ordenado por índice — implementação e medições

Implementado em `lib/libschip/src/dbsql.c`, pacote de teste
`0.5.9-3~joinorder1`. Compilação local; ambos os pacotes comparados foram
instalados com `dpkg` no contêiner `schip-joinorder-20260927`, em **root@subspace**.
Nenhum fonte da engine foi enviado. Produção permanece **0.5.9-2**.

## Mudança

O executor pode dirigir um INNER JOIN de duas tabelas pelo índice do ORDER BY,
sondar a outra tabela e encerrar depois de produzir LIMIT resultados válidos.
ON/WHERE e OFFSET continuam aplicados no executor existente. Candidatos sem
correspondência ou rejeitados pelo filtro não consomem LIMIT. A multiplicidade
do JOIN é preservada. Reutiliza navegação, sondagem, emissão e `sql_join_swap`.

`sql_join_order_scan` decide por execução, sem copiar o plano e sem guardar
uma escolha dependente dos parâmetros no cache. A inversão nova é desfeita
em todas as saídas. EXPLAIN usa a mesma decisão, inclusive após preparar
aliases independentes de self-joins, e informa `Using index for order-by`.
JOINs não elegíveis continuam com `Using filesort` e o heap anterior.

Limites deliberados desta primeira implementação:

- Uma coluna direta no ORDER BY, sem agregação, DISTINCT ou LATERAL.
- INNER JOIN por igualdade entre duas tabelas; sondagem interna indexada.
- LIMIT positivo e LIMIT+OFFSET até 1.024, uma heurística conservadora.
- Índice completo para o valor ordenado e para todas as linhas; campo NOT NULL
  em tabelas com mapa de nulos. Usa a prova existente `sql_scan_orders_by` e
  `sql_key_indexa_tudo`, incluindo largura/prefixos textuais.
- Se o seletor existente encontra filtro indexado em qualquer lado,
  conserva-se o plano anterior. Ainda não é um estimador geral de custos.
- LEFT/FULL/CROSS, ordem composta, expressões, NULL e UNIQUE composto
  incompleto permanecem no caminho anterior quando falta prova de validade.

Sem mudança de ABI pública, formato de armazenamento ou configuração.

## CPU: antes e depois

16.384 linhas iguais nas três engines, três lotes de 1.000 consultas,
dez aquecimentos e conferência do resultado em cada execução. CPU lida de
`/proc/PID/stat`; Schip em processo único isolado, PostgreSQL por backend,
MariaDB pelo processo do serviço. Clientes rodam no mesmo host. MariaDB e
PostgreSQL são os serviços de referência existentes; seu ambiente não foi
reconfigurado para este teste.

```sql
SELECT a.id,b.v FROM t a JOIN t b ON b.id=a.id
ORDER BY b.v DESC LIMIT 1;
```

Aqui **v é INT NOT NULL** e tem índice completo. Medianas em segundos de CPU
por 1.000 consultas:

| Engine | Antes | Depois |
|---|---:|---:|
| SchipDB | 7,06 | **0,15** |
| PostgreSQL 17.11 | 0,12 | 0,12 |
| MariaDB 11.8.6 | 0,05 | 0,04 |

Schip: **47,1× menos CPU**, redução de **97,9%**. Amostras após a mudança:
0,16/0,14/0,15 s. MariaDB está perto da resolução da medição (4–6 ticks),
portanto diferenças de centésimos não sustentam uma conclusão precisa.

Controle com `nv` anulável, contendo NULLs, zero e números negativos:
Schip 7,05 → 6,53 s, mantendo filesort/heap. **Não atribuir essa variação ao
novo atalho**, que foi explicitamente recusado. Essa fixture é diferente do
benchmark anterior, cuja coluna anulável continha apenas valores não nulos.
Para equivalência SQL, PostgreSQL usa `DESC NULLS LAST` nesse controle; seu
índice padrão não entrega essa ordem e a mediana é 4,28 s. Isso não representa
o resultado de 0,12 s do caso original nem uma regressão no PostgreSQL.

## Validação

| Verificação no Subspace | Resultado |
|---|---:|
| Nova matriz contra MariaDB e PostgreSQL, executada antes/depois | 38/38 |
| Planos novos da matriz | 19 ordenados, 19 controles/fallbacks |
| JOIN/top-N contra MariaDB | 45/45 valores |
| Planos e aliases, incluindo metadados | 167/167 |
| Escolha de índices | 8/8 |
| Cadeia de aliases GLPI | 8/8 |
| Cliente SQL nativo groupstress, instalado em pacote auxiliar | 609/609 |

A matriz inclui ASC/DESC, duas ordens de FROM, self-join, ON residual,
primeiros candidatos rejeitados, ausência de resultados, duplicatas,
OFFSET, LIMIT 0, filtros seletivos, texto indexado por prefixo e UNIQUE
composto anulável. As consultas são repetidas para exercitar reutilização;
casos com empates projetam valores equivalentes ou têm desempate explícito.
O filtro externo da derivada não é movido antes do LIMIT interno.

Permanece a diferença **preexistente** de representação do literal externo
`1` na suíte top-N: string no Schip versus inteiro no MariaDB, sem diferença
de valor. EXPLAIN de tabela derivada já é recusado na baseline; a nova matriz
confere o SELECT da derivada e o EXPLAIN de sua consulta interna separadamente.
Contadores de candidatos/sondagens não foram instrumentados; o ganho acima
é medido em CPU, não inferido de uma contagem estimada.

O esquema real do REDCap foi consultado somente para leitura: `ch_id` é
PRIMARY KEY NOT NULL, `cron_id` dos crons é PRIMARY KEY e `cron_enabled`
não possui índice. Portanto a forma atual da consulta de último cron atende
aos guardas. **Não foi medido ganho na base de produção**, que continua com
o pacote anterior; a matriz valida a forma dessa consulta com dados próprios.

## Reprodução e evidências

Novo teste: `test/join_order_index_review.py --pid PID_DO_SERVIDOR --output arquivo.json`.
Roda no Subspace e cria/remove bases próprias nas três engines. `--baseline`
confere valores sem exigir os planos novos. Usa MariaDB root por socket,
Schip root na porta isolada 23316 e PostgreSQL bench em banco temporário.

`scripts/package-join-order-tests.sh VERSAO` empacota o cliente groupstress
compilado localmente; dentro do contêiner ele usa as libs privadas do pacote.
O contêiner de teste foi removido após coleta; imagem Ubuntu preexistente e
serviços de produção foram preservados.

- CPU e matriz anteriores (referência interna)
- CPU e matriz após implementação (referência interna)
- JOIN/top-N (referência interna)
- Planos/aliases (referência interna)
- Escolha de índices (referência interna)
- Verificação nativa (referência interna)
- Hashes dos pacotes e fonte da engine (referência interna)
- [Análise e restrições anteriores](analise-join-order-by-2026-09-27.md)

Pacote local: `build/schipmyserver_0.5.9-3~joinorder1_amd64.deb`.
Sem commit ou publicação remota; `make deb` também conserva sua cópia no
diretório público local, conforme o fluxo existente do projeto.
