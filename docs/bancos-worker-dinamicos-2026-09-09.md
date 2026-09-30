> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Bancos por worker sob demanda — 2026-09-09

`Srv_dbtable` agora e um vetor dinamico de ponteiros para `Srv_dbslot`.
O limite fixo `Srv_dbtable_max` (32) foi removido. Cada slot e alocado
individualmente, mantendo estavel o endereco guardado em `Srvconn.dbslot`,
mesmo quando o vetor cresce ou outro banco fecha.

Conexoes do mesmo banco continuam compartilhando o slot e a contagem `refs`.
Ao sair a ultima referencia, o servidor fecha o `Tdb`, libera o lock e remove
e libera o slot. Quando o registro fica vazio, libera tambem o vetor.
Falhas ao adquirir o lock descartam o slot recem-alocado. O controle do dono
da transacao e a recarga de schema continuam no slot compartilhado.

## Regressao

`make workerdatabasescheck` inicia um servidor isolado com `-1` (um unico
worker epoll) e executa 1.160 verificacoes com 80 bancos simultaneos:

- Transacao aberta durante o crescimento do vetor, seguida de rollback.
- Consultas conferindo a identidade de cada banco.
- Compartilhamento entre conexoes e lock contra DROP enquanto ha referencia.
- Fechamento de bancos do inicio, meio e fim; reabertura e troca por USE.
- Fechamento de todas as conexoes e novas aberturas.

O executor usa diretorio temporario e exige pelo menos 4.096 descritores no
processo de teste. A sessao SSH do subspace fornece apenas 1.024 por padrao,
o que interrompeu a primeira execucao no 68o banco por falta de descritores.
O registro dinamico elimina o teto artificial, mas nao os limites do sistema
operacional. O executor nao altera limites de servicos de producao.

Validacao local e no subspace aprovada: 1.160 verificacoes, Valgrind com zero
erros e zero bytes pendentes (17.074 alocacoes liberadas). A regressao
`dbconcurrency` tambem passou no pacote instalado com um unico worker:
25 verificacoes, zero falhas.

No subspace, o pacote isolado `schipmyserver-workerdb-regression`, versao
`0.3.87+workerdb2`, instala servidor, bibliotecas e testes em
`/usr/lib/schip/workerdb-regression`, sem substituir o servico normal.
Logs: `/tmp/workerdb-check.log`, `/tmp/workerdb-valgrind.log` e
`/tmp/workerdb-concurrency.log`.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

