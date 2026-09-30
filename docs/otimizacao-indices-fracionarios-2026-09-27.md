> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Índices com limites fracionários — audit48

## Mudança

A audit47 corrigiu comparações que arredondavam o literal, mas deixava de
usar índices quando o limite não era exatamente representável. A audit48
recupera esses acessos para inteiros e decimais de escala fixa.

`sql_scan_literal_neighbor` comprova com aritmética decimal de 128 bits que
o valor convertido é um dos vizinhos do literal na malha da coluna. Isso
permite uma busca inclusiva: pode ler o vizinho excedente, mas não perde
nenhuma linha válida. O filtro exato da audit47 continua obrigatório.
Igualdades inexatas também podem sondar o índice, sem usar o atalho que
dispensava o WHERE. O estimador amostral aceita essas sondas e a combinação
de limites inferiores/superiores continua segura.

`native` mantém seu significado de conversão exata; a permissão para a
sonda conservadora é independente. Sem mudança de ABI, formato persistente
ou chaves. Overflow/wrap não comprovadamente vizinho, DOUBLE inexato e
coerções opacas conservam o caminho anterior. Não há plano novo para o
complemento de NOT BETWEEN nem eliminação geral de consultas impossíveis.

## Correção e planos

Novo `test/fractional_index_review.py`, alvo `make fractionalindexcheck`.
176 casos com INT negativo, BIGINT UNSIGNED próximo do limite e decimais de
18/30 dígitos, duplicatas, NULL, igualdade, faixas, combinações AND/OR/NOT,
ordenação, LIMIT/OFFSET, UPDATE e DELETE. Pacotes instalados no container
descartável schip-range48 em subspace:

- Audit47: zero divergências com a referência por varredura completa;
  112 consultas sem o índice esperado.
- Audit48: zero divergências e zero planos sem o índice esperado.
- Matriz da audit47: 1.200 casos, zero divergências.

Regressões adicionais: IN fracionário 320/0; vetores IN 208/0 e zero planos
inadequados; limites de índices 146/0; planos/aliases 167/0, inclusive
metadados do protocolo.

A referência MariaDB 10.11.14 deste ambiente apresentou quatro divergências
entre COUNT com índice e sua própria varredura completa. Reprodução mínima:
INT indexado contendo 0, 1 e NULL; `v=0.5` produz COUNT 1 pelo índice e 0
com `IGNORE INDEX(kv)` ou `v+0=0.5`. Uma projeção coberta pelo índice também
retorna 1 indevidamente. O teste guarda ambos os resultados do MariaDB e
usa a varredura completa como referência, sem copiar esse arredondamento.
Evidência mínima em `range48-maria-reference.log`.

Suítes locais: groupstress 584/0, SQL 851/0, statements 44/0, PostgreSQL
333/0 e uma divergência anteriormente declarada. ASan/UBSan/LSan: 584/0,
contratos da árvore sem falhas e nenhum diagnóstico; dbsql reinstrumentado,
demais seis módulos instrumentados reutilizados.

## CPU

Fixture de 16.384 linhas, dez aquecimentos, três lotes de mil consultas.
Medição em `/proc/PID/stat`, somando servidor e worker; resolução 0,01 s.
Resultados conferidos em cada execução. Medianas audit47 → audit48:

| Consulta | CPU por mil execuções |
|---|---:|
| id=8192.5 | 1,49 → 0,03 s |
| v<0.015 | 1,45 → 0,04 s |
| v>163.825 | 1,52 → 0,04 s |
| v BETWEEN 80.005 AND 80.025 | 1,80 → 0,04 s |
| v>=80.00 AND v<80.025 | 1,31 → 0,03 s |
| Controle id=8192 | 0,02 → 0,02 s |

Os cinco casos fracionários usam ref/range sobre id/kv. O ganho medido
contra audit47 não demonstra superioridade geral sobre MariaDB ou sobre
toda a carga do GLPI.

Pacote `build/schipmyserver_0.5.8~glpiaudit48_amd64.deb`.
SHA-256: `fc861ec83527aeeab90ee4db2d8c674a93b5ac4dfdd93a3ed42e8367c1451ac6`.
Evidências em `otimizacao-indices-fracionarios-2026-09-27/`.

## Laboratório

Audit48 instalada e serviço ativo em 10.100.2.53. Backup frio em
`/var/backups/schipmyserver/glpi-before-range48-20260927`, comparado arquivo
a arquivo; pacote audit47 preservado para rollback. Produção não alterada.

GLPI: cinco de cinco cenários de atribuição iguais ao MariaDB, incluindo
9.269 linhas no agregado. Corpus nove de onze comparações completas iguais;
as duas diferenças conhecidas em index_order_a/index_order_b são de
apresentação/estimativa no EXPLAIN, com hashes dos resultados iguais.
Benchmark cinco de cinco com resultados iguais; hashes de conteúdo de
chamados e usuários coincidem. CHECK TABLE: OK nas quatro tabelas
glpi_tickets, glpi_tickettasks, glpi_tickets_users e glpi_users.
Resumo sanitizado coletado; três JSONs brutos temporários e o container
descartável removidos após a coleta das evidências.
