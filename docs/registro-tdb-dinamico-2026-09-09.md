> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Registro dinamico de bancos — 2026-09-09

Em `lib/libschip/src/dbschip.c`, `_Tdb` passou de um vetor fixo de estruturas
para um vetor dinamico de ponteiros. Cada `Tdb` e alocado com `calloc` e
permanece no mesmo endereco ate `Tdb_close`. O vetor cresce geometricamente
conforme a demanda; fechar um banco desloca somente ponteiros, preservando
os handles dos outros bancos e as referencias `Tfile->db`.

`Tdb_open` continua compartilhando o mesmo handle por nome dentro do processo.
`Tdb_close` libera o objeto e, quando o ultimo banco fecha, libera tambem o
vetor. `_db` passa a apontar para um banco ainda registrado, ou NULL quando
nao resta nenhum. Um unico callback de `atexit` fecha os bancos restantes,
sem manter callbacks individuais apontando para objetos ja liberados.

O macro `Tdb_max_open` foi removido de `include/dbschip.h`. A estrutura publica
`Tdb` nao mudou. O limite independente `Srv_dbtable_max` do servidor permanece
em 32 bancos por worker nesta etapa; ele foi removido na
[alteracao seguinte](bancos-worker-dinamicos-2026-09-09.md).

## Verificacao

- `make libs` na libschip e `make deb` no schipmyserver: aprovados.
- `make dbregistrycheck`: 80 bancos simultaneos, deduplicacao, consultas e
  referencias preservadas apos fechar/reabrir bancos do meio, inicio e fim;
  esvaziamento completo, reinicializacao e limpeza automatica na saida.
- `make sqlcheck`: 784 verificacoes, zero falhas.
- Valgrind na regressao: zero erros e zero bytes pendentes na saida.
- No subspace, mesmas regressoes aprovadas com o pacote isolado
  `schipmyserver-tdb-regression`, versao `0.3.87+tdb1`, instalado via `dpkg`.
  Bibliotecas e testes em `/usr/lib/schip/tdb-regression`, selecionados
  com `LD_LIBRARY_PATH`. O pacote normal e o servico de producao nao foram
  substituidos. Logs remotos: `/tmp/tdb-regression.log`,
  `/tmp/tdb-valgrind.log` e `/tmp/tdb-sqlcheck.log`.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

