<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Deleção concorrente com 20 milhões de registros — 2026-09-08

## Resultado final

**Passou nas seis etapas**, usando NOT NULL explícito na chave e BETWEEN.
Foram 40 milhões de inserções e 20 milhões de remoções confirmadas, sem erro
SQL ou divergência nas verificações. A base final contém 20 milhões de linhas.

| Etapa | Linhas afetadas | Linhas restantes | Parede (s) | CPU servidor (s) |
|---|---:|---:|---:|---:|
| Inserção, 4 processos × 2 threads | 20.000.000 | 20.000.000 | 63,28 | 56,22 |
| Deleção, 1 processo × 8 threads | 5.000.000 | 15.000.000 | 6,03 | 12,19 |
| Deleção, 8 processos × 1 thread | 5.000.000 | 10.000.000 | 6,03 | 12,32 |
| Deleção, 4 processos × 2 threads | 5.000.000 | 5.000.000 | 6,01 | 12,34 |
| Deleção sobreposta, 4 × 2 | 5.000.000 | 0 | 5,50 | 5,48 |
| Reinserção, 4 × 2 | 20.000.000 | 20.000.000 | 45,81 | 40,67 |

[Resultados estruturados](benchmarks/2026-09-08-delete-20m/results.jsonl) e
[log completo](benchmarks/2026-09-08-delete-20m/schip-delete-indexed-20m.log).
O roteiro curto de 100 mil linhas também passou com os dois predicados,
antes da explicitação de NOT NULL: [limites separados](benchmarks/2026-09-08-delete-20m/smoke.log)
e [BETWEEN](benchmarks/2026-09-08-delete-20m/smoke-between.log).

Base final preservada no subspace em `/var/tmp/schip-delete-icgwd3qn` (2,0 GiB
reportados por `du -sh`, incluindo logs). A instância isolada foi encerrada.
Após o ensaio, `schipmyserverd.service` de produção permanecia ativo, PID
597183 e NRestarts=0. Não houve alteração do pacote ou das configurações.

SHA-256 do executável instalado testado:
`5ea0756b0b14d81234249f2acfbebb1d85bdec58bf3b9d8d25dc0f8d3c6f1aa3`.
SHA-256 do roteiro executado:
`388bc4acd3e63f288ec2d135b7d1e5da5f474f5039b1bdf1493dc997539fbf70`.

## Método

O teste `test/delete_concurrency.py` usa o servidor do pacote instalado
`schipmyserver_0.3.86_amd64.deb` no subspace, com oito workers e uma base
isolada em `/var/tmp`. Não utiliza bancos nem portas do serviço de produção.
O cliente usa o protocolo MySQL, sem bibliotecas externas, com uma conexão
independente por thread e processos Python iniciados por `spawn`.

Tabela final: chave primária BIGINT **NOT NULL explícito**, outro BIGINT NOT NULL
e VARCHAR(64) NOT NULL. O teste exige que EXPLAIN escolha o índice para BETWEEN
antes de carregar os dados.
As chaves vão de 1 a 20.000.000; o segundo número repete a chave e o texto é
`delete-payload`. O VARCHAR exercita o caminho de escrita de tamanho variável.
INSERT e DELETE trabalham em lotes/faixas de até 1.000 registros, em autocommit.
O predicado padrão de DELETE é `id BETWEEN início AND fim`, inclusivo.

| Etapa | Processos clientes | Threads por processo | Operação |
|---|---:|---:|---|
| Carga inicial | 4 | 2 | Inserir 20 milhões |
| Deleção por threads | 1 | 8 | Remover os primeiros 5 milhões |
| Deleção por processos | 8 | 1 | Remover os próximos 5 milhões |
| Deleção combinada | 4 | 2 | Remover os próximos 5 milhões |
| Deleção sobreposta | 4 | 2 | Todos tentam remover os mesmos 5 milhões restantes |
| Reinserção | 4 | 2 | Inserir novamente os 20 milhões |

Cada DELETE disjunto deve confirmar exatamente o tamanho de sua faixa;
na etapa sobreposta, a soma das remoções confirmadas deve ser exatamente
5 milhões, embora oito clientes percorram a mesma faixa. Qualquer erro SQL
interrompe o teste; não há repetição automática que esconda recusas.

Após cada etapa são verificados COUNT, MIN/MAX das chaves, SUM dos dois
números e a ausência de divergência entre chave/número ou de texto alterado.
Com a restrição de unicidade da chave primária inteira, a contagem e os limites
conferem o conjunto contíguo esperado. Consultas individuais têm prazo de 120 s.
Os arquivos de banco e logs são preservados para inspeção, inclusive em falhas.

O tempo de CPU vem de `/proc/PID/stat`, somando mestre e workers apenas durante
a carga. O tempo de parede inclui criação dos clientes e a barreira de partida
de dois segundos; a verificação posterior não entra nesses tempos. PSS/RSS são
fotografias após a carga, não o pico de uso. Estes cenários têm tamanhos de
tabela diferentes durante as deleções e não constituem uma comparação
controlada de desempenho entre threads e processos.

## Reprodução

```sh
make deleteconcurrencycheck
# Validação curta do roteiro:
make deleteconcurrencycheck DELETEROWS=100000
# Teste real usando o pacote instalado:
python3 test/delete_concurrency.py /usr/sbin/schipmyserverd --rows 20000000
```

`DELETEROOT` permite mudar o diretório que recebe a base (padrão `/var/tmp`).
O teste grande é explícito e não integra a suíte rápida `queuecheck`.
Ele testa autocommit MySQL; não acrescenta cobertura de PostgreSQL, rollback,
falha de energia ou durabilidade após reinício.

## Limitações encontradas nos ensaios iniciais

A primeira execução usou `BIGINT PRIMARY KEY` sem NOT NULL explícito e
`id >= início AND id < fim`. A carga de 20 milhões
passou pela verificação em 71,96 s de carga e 66,10 s de CPU. A etapa seguinte
de DELETE mostrou CPU elevada sem alcançar o primeiro marco de progresso de
250 mil registros por cliente. Essa execução foi interrompida deliberadamente;
o erro de conexão no fim do [log](benchmarks/2026-09-08-delete-20m/bounds-interrupted.log)
é consequência do encerramento da instância de teste, não um crash espontâneo.
A base foi preservada em `/var/tmp/schip-delete-9d4fpjfb` no subspace.

A segunda execução manteve a chave implícita e trocou o predicado por BETWEEN.
A carga de 20 milhões passou pela conferência (68,72 s de carga, 61,72 s CPU),
mas o DELETE continuou lento e também foi interrompido deliberadamente.
[Log](benchmarks/2026-09-08-delete-20m/implicit-pk-between-interrupted.log);
base preservada em `/var/tmp/schip-delete-dmgyx08_`.

[EXPLAIN em tabelas com a mesma definição](benchmarks/2026-09-08-delete-20m/plans.log)
confirmou **ALL** para os dois
predicados quando NOT NULL não é explícito, e **range / índice id** quando é.
Uma amostra de GDB durante a deleção encontrou o worker em
`sql_where_native_cmp → sql_eval_cond3 → sql_eval_wexpr → sql_collect_recids`.
Portanto, o gargalo observado nesses ensaios é a varredura completa; a troca
isolada por BETWEEN não o resolveu. A execução final explicita NOT NULL.

Além disso, a inspeção de `lib/libschip/src/dbsql.c` identificou que `sql_collect_recids`
usa o limite de parada de `sql_scan_done`. Para `SCAN_INDEX_GT`, esse caminho
não usa o segundo predicado como limite superior; `SCAN_INDEX_RANGE`, usado
por BETWEEN, encerra ao ultrapassá-lo. Assim, pequenas deleções por limites
separados podem percorrer muitas linhas fora da faixa solicitada.

Esse segundo problema foi identificado no código, sem uma comparação de
tempos controlada usando NOT NULL explícito com os dois predicados.

Os parâmetros `--implicit-pk` e `--predicate bounds` mantêm esses casos
reproduzíveis. A execução completa usa NOT NULL explícito e BETWEEN para as
mesmas faixas e não representa uma correção do planejador. As limitações
devem continuar registradas mesmo que esse ensaio passe.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

