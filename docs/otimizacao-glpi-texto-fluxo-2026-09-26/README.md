<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# Evidências da terceira etapa GLPI

[Análise e limites](../otimizacao-glpi-texto-fluxo-2026-09-26.md).
Conteúdo privado do laboratório, não publicar externamente.

- `glpi-stage3-cpu*.jsonl`: duas rodadas completas, queries, hashes,
  tempos, CPU e EXPLAIN de ambos os servidores.
- `glpi-stage3-text-cpu*.jsonl`: igualdade textual sem resultado e igualdade
  pelo nome do ticket id=5000, com resultado. Não há controle audit5 deste
  último caso; não atribuir ganho causal à mudança a partir desses números.
- `glpi-stage3-compat.jsonl`: corpus; oito SELECTs coincidem, ordenação por
  texto diverge por collation. Os dois EXPLAINs têm formatos diferentes.
- `glpi-stage3-asan-run.log`: 139 testes com dbsql.c instrumentado por
  ASan/UBSan e `ASAN_OPTIONS=detect_leaks=1`, sem diagnósticos.
- `validation-summary.txt`: vereditos das suítes SQL, grupos, PG e dialeto.
- `glpi-stage3-package-test.py`: fixture e asserções por cliente MySQL contra
  pacote instalado no contêiner, porta 23316 e raiz `/tmp/db` descartável.
  Cria o banco `stage3`, 2.048 linhas, verifica todos os 257 grupos,
  DESC/LIMIT, EXPLAIN, colisão de prefixo e tamanho do heap durante leituras.
- `glpi-stage3-package-result.log`: resultado dessa validação com orçamento
  de 32 MiB. Contêiner removido após os testes.
- `glpi-stage3-lab-state.log`: pacote final, serviço ativo e tamanho do heap.

Os benchmarks base estão na [primeira etapa](../auditoria-glpi-2026-09-26/README.md)
e usam `GLPI_AUDIT_CONNECTIONS` para ler credenciais de JSON privado.
Para reproduzir a rodada textual, mantenha os mesmos loops e substitua a
lista de consultas por `text_eq` e `SELECT id,name FROM glpi_tickets WHERE
name=<literal do nome do id=5000> ORDER BY id`, usando `PDO::quote` no literal.
As credenciais não estão nestas evidências.

Regressão local: `make groupstresscheck` e `make sqlcheck`. Testes em
`test/groupstress.c`. Pacote `0.5.8~glpiaudit6`, SHA-256:
`ff135439e04487bc58050ef11ecc5b315ff79ff09cbb19417b400efa5dd4704f`.
