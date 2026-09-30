# Evidências da auditoria GLPI, 26/09/2026

- `glpi-cpu-baseline.jsonl`: pacote anterior no laboratório.
- `glpi-cpu-final.jsonl`: pacote 0.5.8~glpiaudit2 no mesmo host.
- `glpi-compat-final.jsonl`: corpus adicional. EXPLAINs não devem ser comparados como resultados equivalentes; `group_state` no benchmark tem bases divergentes.
- `perf-before.txt`: recorte de símbolos do perfil de CPU anterior.
- `glpi-audit-heap-before.log` / `glpi-audit-heap-after.log`: bytes antes/depois e resultado, usando pacotes instalados no contêiner do Subspace.
- `glpi-audit-package-aggregate.log`: ordem 12/8/3 e 3/8/12 no pacote final.
- `glpi-audit-package-final.log`: faixa com OR, ordem textual e tamanho estável do heap.
- `glpi-package-regression.sql`: fixture em banco próprio; não usar `--force`, pois erro SQL precisa interromper a validação.

Os PHPs fazem apenas SELECT/EXPLAIN. `glpi_cpu_audit.php` mede conexões abertas, busca todos os resultados, informa mediana e ticks de CPU do servidor; `--profile` restringe a um caso de agrupamento. O CPU abrange todos os processos de mesmo nome; tráfego concorrente contamina o resultado. A versão usada inicialmente lia as duas definições PDO já existentes em `/tmp/bench_same_host.php` no laboratório. As cópias preservadas aqui recebem as mesmas definições por JSON privado, sem executar código de configuração.

Criar um arquivo local restrito contendo objetos `maria` e `schip`, cada um com `dsn`, `user` e `password`. Usar DSNs TCP para ambos, mesmo host e mesma base, por exemplo `mysql:host=127.0.0.1;port=3306;dbname=glpi` e porta 3316 para Schip. Não guardar esse arquivo no Git.

```sh
GLPI_AUDIT_CONNECTIONS=/caminho/privado/conexoes.json php glpi_cpu_audit.php > cpu.jsonl
GLPI_AUDIT_CONNECTIONS=/caminho/privado/conexoes.json php glpi-compat-corpus.php > compat.jsonl
```

Requisitos: PHP com PDO MySQL, acesso a `/proc` dos servidores e `getconf`. Rodar no host dos bancos para que a contagem de CPU corresponda aos processos medidos. Hashes comparam valores e ordem; não homologam metadados nem collations. Resultados grandes são representados por contagem/hash, sem títulos ou conteúdo dos chamados.
