<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Correção de IN grande — pacote 0.3.87 — 2026-09-09

## Resultado

O planejador passa a usar o índice para listas grandes de inteiros em IN,
incluindo as deleções que saturavam os workers do Observium. O pacote normal
0.3.87 foi instalado no **observium**, preservando a configuração byte a byte.
No subspace, o pacote isolado `schipmyserver-in-bench_0.3.87+in2_amd64.deb`
foi instalado para validação; o serviço de produção desse host não foi atualizado.

Na tabela isolada de 2,7 milhões de linhas, a seleção de mil IDs passou de
6,073 s na 0.3.86 para 0,000889 s na versão corrigida, nesta medição.

| Operação | IDs na lista (distintos e existentes) | Parede (s) | CPU servidor (s) |
|---|---:|---:|---:|
| SELECT | 10.000 | 0,00563 | 0,01 |
| SELECT | 100.000 | 0,0550 | 0,05 |
| SELECT | 1.000.000 | 0,555 | 0,55 |
| UPDATE | 1.000.000 | 1,458 | 1,46 |
| DELETE | 1.000.000 | 1,058 | 1,05 |

As listas incluíam também IDs repetidos e ausentes. As contagens e a soma do
campo atualizado foram conferidas. Cada caso teve uma execução; não são
percentis nem médias de várias repetições. CPU foi medida em `/proc/PID/stat`
com resolução de 10 ms; o zero registrado no caso de mil IDs está abaixo dessa
resolução. A carga e as verificações posteriores não entram nos tempos.

[Referência 0.3.86](benchmarks/2026-09-09-large-in/schip-in-baseline.log),
[medição corrigida](benchmarks/2026-09-09-large-in/schip-in-fixed-final.log) e
[regressão no pacote instalado](benchmarks/2026-09-09-large-in/schip-in-regression-final.log).

## Implementação

Em `lib/libschip/src/dbsql.c`:

- IN de inteiros extraído da árvore fornece o vetor ordenado existente ao
  planejador, sem duplicar o vetor ou aumentar o buffer fixo de valores.
- SELECT, JOIN, UPDATE e DELETE fazem uma busca no índice por valor distinto.
  Como o vetor já está ordenado, repetições são descartadas comparando vizinhos.
- Inteiros unsigned também usam busca binária no filtro. Antes, esse caso
  comparava cada registro com todos os elementos da lista.
- Valores que não cabem no tipo da coluna são ignorados na preparação da
  busca, evitando conversão com wrap e visitas duplicadas.
- NULL é preservado na representação do vetor e na lógica de IN/NOT IN.
  NOT IN e condições sob OR/NOT não passam a dirigir uma busca restritiva.
- Listas que cabem em 8 KiB, mas excedem o cache de 1.024 elementos, também
  usam o vetor quando a coluna é inteira. A decisão ocorre após conhecer o
  tipo, preservando a comparação anterior de colunas textuais e decimais.
- O cancelamento é consultado entre buscas, inclusive para IDs ausentes.

`include/dbsql.h` ganhou um identificador do nó em `Tsql_where` e referências
emprestadas ao vetor em `Tsql_scan_plan`. São estruturas públicas: biblioteca,
SDK e servidor foram recompilados; o servidor usou uma árvore nova
`build-infix/`, sem reaproveitar objetos anteriores. SDK/bibliotecas foram
publicados pelo alvo `make publish` da libschip.

## Validação

O alvo `make largeincheck` cobre o limite de 8 KiB, 1.024/1.025 elementos,
10 mil elementos, IDs esparsos/repetidos/ausentes, índices únicos e não únicos,
limites de TINYINT UNSIGNED, tipos decimal/texto, IN/NOT IN com NULL, OR,
JOIN, rollback de UPDATE/DELETE e oito conexões removendo os mesmos registros.
Confere o conjunto completo de sobreviventes e o conteúdo das linhas.

Também passaram 784 verificações SQL, 264 PostgreSQL, 506 casos válidos de
dialeto, 43 de transações e a suíte pg_dump com restauração SQL/custom.
[Log final local](benchmarks/2026-09-09-large-in/local-validation.log).

Para repetir a medição grande com o pacote instalado em uma base isolada:

```sh
python3 test/large_in_bench.py /usr/sbin/schipmyserverd
```

O teste cria uma base própria em `/var/tmp`; não acessa bancos de produção.
A otimização de índice trata vetores de literais inteiros e colunas inteiras.
Outras coerções conservam o caminho anterior. Permanecem o limite existente
de 1.048.576 linhas afetadas por instrução de UPDATE/DELETE e as limitações
de NOT NULL implícito e de limites separados descritas no ensaio anterior.

## Observium e artefatos

Após a primeira aplicação da correção, o coletor conseguiu efetuar a limpeza
de FDB: COUNT passou de 2.664.746 para 4.032. Nenhuma deleção manual foi
executada na produção. `CHECK TABLE vlans_fdb` retornou OK. Na janela inicial,
não apareceram novos erros de DELETE; os oito workers somaram 100,84 s de CPU
em 236,66 s de observação e voltaram à espera normal.
[Resumo dessa janela](benchmarks/2026-09-09-large-in/observium-first-cycle.json).
Esse resumo identifica a primeira compilação instalada; a compilação final
inclui o refinamento de compatibilidade para texto e repetiu toda a validação.
O volume de dados mudou com a limpeza: não comparar essa janela como um
benchmark de carga idêntica à anterior.

Na compilação final, 36 amostras em 176,29 s registraram 26,13 s de CPU
somando os oito workers (2,62–4,36 s por worker), com retorno à espera normal.
O PROCESSLIST ainda chegou a mostrar 52 s, portanto não se afirma latência
baixa para todas as consultas/esperas. Não houve novas recusas SQL na janela
consultada, e `SELECT 1` e `CHECK TABLE vlans_fdb` passaram novamente.
[Coleta final](benchmarks/2026-09-09-large-in/observium-final-cycle.json),
[planos finais](benchmarks/2026-09-09-large-in/observium-plans-final.jsonl) e
[verificação da implantação](benchmarks/2026-09-09-large-in/deployment-final.json).

Pacote final: `build-infix/schipmyserver_0.3.87_amd64.deb`.
SHA-256 do pacote:
`fbc72cc7e0997fb1c8b464a6dc65fe1837f1f58b4a91a60349c6941ed2d6d657`.
SHA-256 do executável final em produção, PID 1931703:
`a696a2717f7747715d1c7b4373b514138d36ac3f52318787911867d43eced453`.
O backup dos arquivos do pacote 0.3.86 e da configuração está em
`/root/schipmyserver-before-0.3.87.90z4jpcc`; a revisão intermediária foi
preservada em `/root/schipmyserver-before-0.3.87.7hlazrxx`.
Esses backups não contêm os bancos.

Após a limpeza dos registros pelo coletor, foi aplicada a
[compactação de vlans_fdb](https://github.com/euricoschmidt/schipmyserver/blob/main/docs/compactacao-vlans-fdb-2026-09-09.md): arquivos
ativos reduzidos de 570,14 MiB para 25,09 MiB, com preservação integral dos
4.052 registros e backup físico do banco inteiro anterior à manutenção.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

