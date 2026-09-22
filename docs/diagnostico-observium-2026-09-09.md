<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Observium: CPU alta recorrente — 2026-09-09

**Atualização:** o problema de IN grande foi [corrigido e implantado no
Observium na 0.3.87](correcao-in-grande-2026-09-09.md). Este documento preserva
o diagnóstico anterior à correção.

## Conclusão

O estado preservado pelo usuário revelou workers ocupados avaliando listas
grandes de `fdb_id IN (...)` durante DELETE em `observium.vlans_fdb`.
O planejador abandona a busca pelo índice quando a representação da lista
ultrapassa o buffer de 8.192 bytes. A árvore de expressão usada como alternativa
não fornece esse IN ao planejador e passa a filtrar a tabela inteira.

O mesmo limite foi reproduzido no **binário 0.3.85 anterior à atualização**.
Esse defeito, portanto, já existia antes das alterações de conexões da 0.3.86.
As amostras não caracterizam um loop infinito permanente: vários workers
voltaram a `epoll_wait` espontaneamente, e os logs registram instruções
canceladas após o cliente encerrar a conexão. A execução SQL síncrona mantém
outras sessões do mesmo worker aguardando durante essas varreduras caras.

Nenhuma correção foi instalada nesta investigação. O serviço não foi
reiniciado, nenhuma consulta de produção foi cancelada pelo diagnóstico e
nenhum dado/configuração foi alterado.

## Evidências em produção

- Observação aproximadamente entre 09:24 e 09:30, horário de Brasília.
- Pacote 0.3.86; mestre PID 1700941, oito workers, serviço ativo, NRestarts=0.
- Executável em execução: SHA-256
  `5ea0756b0b14d81234249f2acfbebb1d85bdec58bf3b9d8d25dc0f8d3c6f1aa3`.
- `COUNT(*)` de `vlans_fdb`: 2.664.746 registros na consulta realizada;
  EXPLAIN reportou 2.664.954 slots. Esses números têm significados diferentes.
- A chave `fdb_id` é BIGINT UNSIGNED NOT NULL PRIMARY KEY; a falta de NOT NULL
  explícito encontrada no ensaio anterior não é o problema desta tabela.
- Em 36 amostras ao longo de 176,16 s, cinco workers acumularam entre 155,65
  e 161,42 s de CPU cada. Os outros três acumularam entre 3,48 e 3,76 s.
  [Resumo](benchmarks/2026-09-09-observium-loop/summary.json).
- PROCESSLIST chegou a mostrar consultas com 189 s; esse tempo inclui espera
  e não deve ser interpretado como CPU exclusiva daquela consulta.
- As pilhas dos workers [1700946](benchmarks/2026-09-09-observium-loop/stack-1700946.txt)
  e [1700948](benchmarks/2026-09-09-observium-loop/stack-1700948.txt) mostraram
  `sql_ex_eval → sql_collect_recids → sql_exec_delete → Srv_sql_run`.
  Outra amostra do [1700943](benchmarks/2026-09-09-observium-loop/stack-1700943.txt)
  encontrou espera normal em `epoll_wait`.
- Os logs registram repetidamente DELETE de `vlans_fdb` recusado porque
  o cliente encerrou a conexão durante a instrução. Também há erros sobre
  `stp_bridge` ausente; são um problema separado, sem evidência de serem a
  origem da CPU alta capturada.

## Reprodução sem executar DELETE na produção

EXPLAIN de SELECT sobre a chave, variando somente a quantidade de IDs
sintéticos de oito dígitos:

| IDs | Bytes da lista | Plano na 0.3.86 | Plano na 0.3.85 |
|---:|---:|---|---|
| 910 | 8.189 | range, índice fdb_id | range, índice fdb_id |
| 911 | 8.198 | ALL, sem índice | ALL, sem índice |
| 1.000 | 8.999 | ALL, sem índice | ALL, sem índice |

[Planos na produção 0.3.86](benchmarks/2026-09-09-observium-loop/in-plans.jsonl)
e [planos no binário anterior isolado](benchmarks/2026-09-09-observium-loop/baseline-plans.jsonl).
O limiar em número de IDs varia com a quantidade de dígitos e a representação;
911 não é um limite universal de elementos.

O 0.3.85 foi extraído, com suas bibliotecas, do backup
`/root/schipmyserver-before-0.3.86.z7P4Eu/files.tar`, para
`/var/tmp/schip-085-diagnostic`, sem instalação. Executável SHA-256
`d99a7daf8369d1dd09e6c6e613403b1e62745851aa6e53fdac0117e7403cb163`.
Esse teste usou banco vazio próprio e portas 23121/24121; a instância foi
encerrada após a reprodução.

## Origem e correção pendente

Em `lib/libschip/src/dbsql.c`, o parser compacto rejeita listas que não cabem
em `Tsql_where.value[8192]` e `sql_parse_where` recorre à árvore de
expressões. `sql_where_extrai` extrai comparações simples dessa árvore, mas
não IN. `sql_collect_recids` acaba percorrendo os registros e chamando o
avaliador genérico da lista para cada um.

O Observium monta a deleção dos IDs duplicados de FDB em
`/opt/observium/includes/polling/fdb-table.inc.php`, usando
`dbDelete('vlans_fdb', generate_query_values($fdbs_dup, 'fdb_id'))`.
As consultas capturadas são compatíveis com esse caminho. O PROCESSLIST
limita o texto exposto; não foi extraída a lista integral de cada DELETE.

A correção deve permitir usar o índice também para IN grandes na árvore,
preservando duplicatas na lista, NULL, tipos e atomicidade de DELETE/UPDATE.
Somente aumentar o buffer deslocaria a queda de desempenho para listas maiores.
Os testes devem incluir o limiar em bytes, listas acima de 1.024 elementos e
IDs esparsos em tabela grande; o ensaio anterior com BETWEEN não cobria isso.

Os registros brutos e os scripts de diagnóstico permanecem em
`/var/tmp/schip-observium-diagnostic-20260909`, acessível somente a root.
O depurador temporário foi colocado em `/var/tmp/schip-gdb`, sem instalar
pacotes no sistema; os anexos contêm somente as pilhas relevantes.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

