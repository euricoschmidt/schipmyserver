<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# Evidências: segunda etapa GLPI, 26/09/2026

Referência: [análise e resultados](../otimizacao-glpi-grupos-indices-2026-09-26.md).
Dados do laboratório privado; não publicar externamente.

- `glpi-cost-final-cpu*.jsonl`: duas rodadas completas de `glpiaudit5`, com
  SQL, tempos, ticks de CPU, hashes e planos de ambos os servidores.
- `glpi-focused-audit*.jsonl`: controle adicional de quatro consultas, ordem
  audit5 → audit3 → audit5, com pacote instalado em cada etapa. A versão audit3
  já tem grupos compactos, mas não tem amostragem nem a liberação de EXPLAIN.
- `glpi-cost-final-compat.jsonl`: corpus real. Os dois EXPLAINs não têm formato
  idêntico ao MariaDB; analisar planos, não apenas o campo `equal`.
- `glpi-cost-final-plan.sql` / `.tsv`: índice `status` ou `date` nas duas ordens.
- `glpi-cost-asan-run.log`: vazamento de EXPLAIN antes da correção.
  `glpi-cost-asan-final.log`: mesmos 37 testes após a correção, sem diagnóstico.
- `glpi-compact-control-old-run.log`: executor antigo falhando no orçamento
  da mesma fixture compacta. Controle compilado do snapshot anterior à etapa.
- `glpi-compact-package.sql`: fixture de 2.048 linhas em 1.024 grupos.
  Após criá-la, adicionar `ALTER TABLE t ADD KEY kg(g), ADD KEY kn(n)`.
  `glpi-cost-package5-check.sql` e `.tsv`: comandos e respostas do pacote final
  instalado no contêiner Subspace, orçamento `SCHIP_MEMORY_LIMIT=33554432`.
- `validation-summary.txt`: vereditos das suítes, sem logs longos.

Os scripts de CPU e compatibilidade reproduzíveis estão na
[pasta da etapa anterior](../auditoria-glpi-2026-09-26/README.md), usam
`GLPI_AUDIT_CONNECTIONS` apontando para JSON privado e não contêm credenciais.
O controle focado conserva somente `date_range`, `flag_date`, `or_index` e
`or_scan`; altera a janela desejada de 0,6 para 3 segundos, mantendo teto de
300 repetições. Não executar medições concorrentes no mesmo servidor.

Regressões locais: `make groupstresscheck` e `make sqlcheck`. O teste C está
em `test/groupstress.c`, incluindo conferência de todos os grupos e retorno
após falta de memória. A instrumentação usada recompila `dbsql.c` com
`-O1 -g1 -fno-omit-frame-pointer -fsanitize=address,undefined`, liga esse objeto
antes da biblioteca SQL e executa com `ASAN_OPTIONS=detect_leaks=1` em raiz
de banco descartável. As demais bibliotecas não foram instrumentadas.

SHA-256 do `.deb` final `0.5.8~glpiaudit5`:
`fe1ad8c63e12456923c8f6c26c791d3153c1c9e64be5d9882640fd667f951503`.
O contêiner temporário foi removido após a validação.
