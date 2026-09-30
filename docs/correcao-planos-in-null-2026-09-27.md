> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Planos com IN e bordas NULL — audit44

## Problemas reproduzidos

O estimador de seletividade rejeitava candidatos IN e desistia da comparação
de todos os índices. A escolha voltava à prioridade estática e à ordem dos
predicados. Em uma tabela de 16.384 linhas, `dense IN(0,2) AND rare=1`
usava o índice que visitava todas as linhas, embora `rare=1` encontrasse
uma. Inverter os predicados mudava drasticamente o custo.

A matriz ampliada encontrou também perda de resultados após atualizar uma
coluna BIGINT UNSIGNED indexada para NULL. A chave duplicada normaliza NULL
para zero, mas a imagem no registro pode ser ULONG_MAX. A comparação dessa
imagem encerrava a leitura antes de encontrar um zero válido. Isso afetava
SELECT, UPDATE e DELETE, sem erro SQL.

## Correções

`dbsql_scan_cost.inc` passa a estimar IN com lista numérica nativa, usando
os mesmos bytes e comparação do executor. Uma linha é contada uma vez,
mesmo quando a lista repete valores. A amostragem continua limitada a 64
posições e não altera o filtro executado. IN representado por árvore,
sondas correlatas e index merge continuam fora desse estimador.

`sql_scan_done` não usa a imagem de um campo NULL para encerrar a faixa.
O filtro SQL continua rejeitando NULL; o atalho de igualdade que dispensa
o filtro completo agora o rejeita explicitamente. Não há alteração no
formato persistente, em estruturas públicas ou nas chaves gravadas.

## Evidências

- `test/plan_in_review.py`, alvo `make planincheck`: 141 casos com INT,
  BIGINT UNSIGNED e DECIMAL, predicados em ambas as ordens, listas repetidas,
  faixas, nulos, alteração de distribuição, UPDATE e DELETE.
- Audit43 instalada: seis divergências de resultados e 39 planos inadequados.
  Audit44 instalada: zero divergências e zero planos inadequados.
- Planos anteriores: oito escolhas corretas; 167 consultas diferenciais com
  resultados e metadados iguais ao MariaDB.
- Bordas de índice: 146 casos, nenhuma falha.
- Suítes locais: agregação 550/0, SQL 851/0, statements 44/0, PostgreSQL
  333/0 e uma divergência anteriormente declarada.
- ASan/UBSan/LSan: agregação 550/0, contratos da árvore sem falhas e nenhum
  diagnóstico. Recompilado dbsql instrumentado; reutilizados os outros seis
  módulos instrumentados da audit42.

## CPU

Pacotes instalados no container descartável `schip-plan44`, em subspace.
Medição em `/proc/PID/stat` somando servidor e worker, dez aquecimentos,
três lotes de mil consultas por caso, resultado conferido a cada execução.
Fixture com 16.384 linhas; medianas em segundos de CPU por lote:

| Predicado | Audit43 | Audit44 |
|---|---:|---:|
| dense IN(0,2) AND rare=1 | 1,86 | 0,03 |
| rare=1 AND dense IN(0,2) | 0,03 | 0,04 |
| dense=0 AND rare IN(1,2) | 1,96 | 0,04 |
| dense=0 AND rare=1 | 0,03 | 0,04 |

O ganho está nos dois planos antes inadequados. Nos controles, a diferença
é de um tick de CPU (0,01 s); os valores pequenos não sustentam uma conclusão
precisa sobre regressão ou ganho. Esta medição compara versões do Schip,
não demonstra superioridade geral sobre MariaDB nem representa toda a carga GLPI.

Pacote `build/schipmyserver_0.5.8~glpiaudit44_amd64.deb`.
SHA-256: `49b8b2518789d3eea054cc0a2e5dc6ed507a0be49ee8bc6a3255eaff2b22889d`.
Evidências na pasta `correcao-planos-in-null-2026-09-27/`. O arquivo
plan44-before.json contém a matriz inicial com 117 casos e o baseline de CPU;
baseline43.json contém os 141 casos finais. plan44-in-only.json registra a
etapa intermediária que corrigiu planos mas ainda expunha o problema de NULL;
plan44-final.json registra o pacote final.

## Laboratório

Audit44 instalada e serviço ativo em 10.100.2.53. Backup frio verificado por
comparação de arquivos em `/var/backups/schipmyserver/glpi-before-plan44-20260927`;
audit43 preservada para rollback. Produção não foi alterada.

Validação GLPI concluída: cinco de cinco cenários de atribuição iguais ao
MariaDB, incluindo 9.269 linhas no agregado. Corpus nove de onze comparações
completas iguais; index_order_a/index_order_b diferem apenas no EXPLAIN,
com hashes de resultados coincidentes. Benchmark cinco de cinco com
resultados iguais. Hashes de conteúdo de chamados e usuários coincidiram.
CHECK TABLE retornou OK para glpi_tickets, glpi_tickettasks,
glpi_tickets_users e glpi_users. Resumo sem registros pessoais coletado;
removidos os três JSONs brutos temporários. Container descartável removido
após a coleta e conferência das evidências.
