<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Revisão independente dos achados de compatibilidade

Data: 2026-09-06. Servidor em `a2114c59370cad138146cf3be273a4d5f0305d22`, com alterações locais; libschip em `580a937`, também com alterações locais.

O artefato do Claude não pôde ser aberto neste ambiente. Após a primeira revisão, o usuário forneceu o relatório completo como anexo de texto, que foi lido integralmente. Esta revisão verifica esse relatório, o código, o histórico e reproduções locais. Não houve alteração no subspace nem correção de código durante a revisão.

## Veredito

| Achado | Resultado |
| --- | --- |
| Regressão do contrato legado de NOT NULL | Confirmada pelo `dmlcheck`; impacto em uma execução real do Observium não foi reproduzido. |
| INSERT e UPDATE diferentes seriam necessariamente incompatíveis | Não procede dessa forma: MySQL permite diferenças entre comandos e entre INSERT de uma ou várias linhas no modo não estrito. Há outras divergências reais, detalhadas abaixo. |
| Erro NOT NULL com código de sintaxe | Confirmado: o servidor envia `1064 (42000)`, em vez de `1048 (23000)`. |
| PREPARE com LIMIT e information_schema | Confirmado: três falhas no `prepcheck`. |
| Serialização das transações | Confirmada por banco, inclusive entre tabelas distintas; o mecanismo antecede este lote. O teste não demonstra uma regressão recente nos índices. |
| Quebra de ligação de joinndb | Confirmada ao retirar o agrupamento das bibliotecas. A correção já commitada resolve a ligação. |
| SELECT 1 sem selecionar banco | Funciona no código atual, incluindo resultado inteiro; a correção está no commit citado. |
| Todo o lote estaria sem commit | Ainda há alterações substanciais sem commit, mas parte do lote já entrou no commit das duas correções. |
| DIVERGE falso positivo / SIGSEGV resolvido | O detector específico não foi verificado nesta revisão. Tempo sem queda, isoladamente, não prova resolução do SIGSEGV. |

## 1. NOT NULL: regressão real, mas diagnóstico precisa de distinções

Comparação local com MariaDB 11.8.6, definindo explicitamente o mesmo `sql_mode` em cada conexão. O padrão observado no Schip foi `NO_ENGINE_SUBSTITUTION`, sem STRICT (até 0.4.63; desde 0.4.64 o padrão é o do MariaDB 11.8, com `STRICT_TRANS_TABLES,ERROR_FOR_DIVISION_BY_ZERO` — ver docs/varredura-diferencial-2026-09-15.md, achados 23/32).

Tabela de prova: `id INT PRIMARY KEY, n INT NOT NULL DEFAULT 9, s VARCHAR(20) NOT NULL DEFAULT 'fallback'`. No modo não estrito:

| Operação | Schip atual | MariaDB de referência |
| --- | --- | --- |
| INSERT de uma linha com NULL explícito | Recusa, código 1064 | Recusa, código 1048 |
| INSERT omitindo n e s | Grava 9 e 'fallback' | Grava 9 e 'fallback' |
| INSERT de duas linhas, uma com NULL | Recusa | Aceita; NULL vira 0 e string vazia |
| UPDATE atribuindo NULL | Grava 9 e 'fallback' | Grava 0 e string vazia |

Com `STRICT_TRANS_TABLES`, ambos recusaram NULL explícito nas três formas testadas, mas o código de erro do Schip continuou incorreto. Ambos aceitaram a omissão das colunas com defaults declarados.

A distinção entre INSERT de uma linha e de várias linhas também está documentada no [manual oficial do MySQL](https://dev.mysql.com/doc/refman/5.7/en/constraint-invalid-data.html). MariaDB foi a referência executada nesta revisão; não foi executado um servidor MySQL Oracle.

Evidências no código:

- `../lib/libschip/src/dbsql.c:15742`: nova recusa de NULL explícito no INSERT antes de `sql_literal_store`, sem consultar STRICT.
- `../lib/libschip/src/dbsql.c:15503`: `sql_literal_store` considera o modo; no caminho permissivo, copia o default declarado. Essa cópia já existia no commit `a5e816d2`, de 22 de agosto.
- `src/schipmyserverd.c:1447`: classificação dos erros SQL sem classificação própria para a violação NOT NULL reproduzida.
- `test/dmlnovo.c:356`: teste documenta o contrato permissivo legado associado ao Observium e agora falha.

Portanto, há regressão do contrato legado, divergência no INSERT múltiplo, divergência no default usado pelo UPDATE e erro de protocolo. Não basta liberar todo INSERT com NULL para concluir compatibilidade MySQL; é preciso distinguir o contrato legado e a semântica por comando. A divergência do default no UPDATE já existia antes deste lote.

## 2. PREPARE: três falhas confirmadas

`prepcheck`: **62 verificações aprovadas, 3 falhas**:

- `LIMIT ?`: `numero LIMIT esperado`.
- PREPARE de consulta parametrizada a `information_schema.tables`, via MySQL.
- A mesma categoria de consulta, via PostgreSQL.

Em provas adicionais, SELECT direto em information_schema com comparação a NULL funcionou, mas PREPARE da mesma consulta falhou. PREPARE com `LIMIT 1` funcionou; com `LIMIT ?`, falhou.

A nova `sql_prep_validate` (`../lib/libschip/src/dbsql.c:19530`) gera uma consulta de prova substituindo parâmetros por NULL. Isso transforma LIMIT ? em LIMIT NULL, rejeitado pelo parser. A restrição numérica do parser já existia: a regressão decorre da nova validação antecipada com uma substituição inadequada para esse contexto.

O tratamento especial do catálogo ocorre depois de `sql_parse`, portanto não resgata as falhas anteriores. As reproduções confirmam a falha no caminho compartilhado de SQL PREPARE; não demonstram que todo metadado do protocolo binário esteja quebrado.

## 3. Concorrência: limitação confirmada, anterior ao lote

`forupdcheck`: **2 verificações, 1 falha**. Dois clientes, 60 incrementos cada: resultado 120 tanto sem quanto com FOR UPDATE. A falha é o controle negativo que exige perder atualizações sem FOR UPDATE.

Prova adicional com duas tabelas e três conexões:

1. A abriu transação e atualizou uma tabela no banco bench.
2. B tentou BEGIN no mesmo banco, pretendendo escrever em outra tabela. Permaneceu bloqueada durante os 300 ms observados.
3. C abriu e concluiu transação em outro banco em aproximadamente 1 ms, enquanto A ainda estava aberta.
4. Após o COMMIT de A, B prosseguiu; seu BEGIN levou aproximadamente 301 ms.

Isso demonstra serialização por banco já no BEGIN, inclusive entre tabelas distintas, e não bloqueio global de todos os bancos.

O mecanismo está no histórico anterior ao lote:

- `../lib/libschip/src/dbschip.c:943`: `Tdb_begin` adquire a posse da transação; trecho associado a `e79025f2`, de 21 de agosto.
- `src/schipmyserverd.c:498`: `Srv_trans_begin` aguarda a posse; lógica de espera associada a `25a45fb1`, de 22 de agosto.
- `test/forupd.c:86`: ambos os caminhos do teste usam BEGIN; o controle negativo não corresponde a esse modelo de execução.

É uma limitação real de concorrência. A ausência de perdas nesse teste não prova regressão recente, nem estabelece a causa dos workers a 100%. Aumentar o número de voltas não elimina a serialização. A revisão do teste deve comprovar bloqueio e progresso com sincronização explícita, sem depender de uma corrida necessariamente perder dados.

## 4. Build, cobertura e histórico

O build atual e a reconstrução forçada de `build/joinndb` passaram. Reexecutar a ligação sem `--start-group` / `--end-group` reproduziu:

```text
/usr/lib/schip/libschip.so: undefined reference to `Tsql_check_validate'
```

O agrupamento em `Makefile:85` resolve o caso. Vários alvos dependem de joinndb, incluindo prepcheck, forupdcheck e outras suítes. Quando a ligação falha, make retorna erro; os testes dependentes não chegam a executar. Não é um sucesso silencioso do make. A validação anterior desta compatibilização deixou uma lacuna ao não executar as suítes que expõem estes problemas.

O commit `a2114c5` contém as duas correções anunciadas, mas também alterações de compatibilidade em sql_mode, transações e divisão por zero. Assim, ele não separa exclusivamente as duas correções do restante do lote. Ainda existem alterações locais no servidor, na libschip e arquivos novos. Convém organizar o histórico por mudança e repositório, sem um commit indiscriminado de todos os arquivos.

## Reproduções desta revisão

Executadas em bancos temporários, sem reconstruir as bibliotecas compartilhadas nem implantar no subspace:

```sh
make
make -B build/joinndb
make prepcheck PREPROOT=/tmp/review-prep-root PREPPORT=13436 PREPPGPORT=15436
make forupdcheck JOINNROOT=/tmp/review-forupd-root BENCH_PORT=13437
make dmlcheck BENCHROOT=/tmp/review-dml-root BENCH_PORT=13439
```

`dmlcheck`: **75 verificações, 2 falhas**, ambas referentes ao INSERT NULL no contrato legado de NOT NULL. Logs locais: `/tmp/review-prep.log`, `/tmp/review-forupd.log`, `/tmp/review-dml.log`, `/tmp/review-null-matrix.log`, `/tmp/review-null-sqlstate.log`, `/tmp/review-prepare-probes.log`, `/tmp/review-concurrency.log` e `/tmp/review-ungrouped-link.log`. Arquivos em /tmp são evidências temporárias, não artefatos versionados.

## Pendências para concluir

1. Corrigir a validação de PREPARE e executar prepcheck.
2. Corrigir classificação de NOT NULL e coerção por comando/modo; resolver explicitamente a expectativa legada do Observium e testar o fluxo afetado.
3. Adequar o teste de concorrência ao contrato suportado; tratar aumento de paralelismo como mudança própria, se desejado.
4. Organizar commits e executar as suítes afetadas que ficaram fora da validação anterior.

**A compatibilidade não está finalizada.** As correções já verificadas não eliminam as falhas reproduzidas nesta revisão.

## Complemento após leitura do relatório completo

O texto integral mantém os achados já reproduzidos e acrescenta detalhes operacionais que não foram auditados diretamente nesta revisão:

- O falso DIVERGE foi atribuído a duas contagens feitas em consultas separadas enquanto o Zabbix insere registros. A explicação é plausível: consultas sem uma visão consistente podem contar estados distintos. Inverter a ordem e reconferir pode reduzir falsos positivos, mas não equivale, por si só, a comparar o mesmo estado. Sem examinar o detector corrigido e a cópia forense, não se pode confirmar a correção nem a integridade daquele índice.
- As 16 horas sem queda são um sinal favorável, não uma prova. O prazo sugerido de dois dias também não é um critério suficiente isoladamente: importam exposição ao caminho que falhava, regressões específicas e observação sob carga comparável. Os números de produção citados são do outro relatório, não uma nova medição desta revisão.
- A afirmação de que o achado 01 ficou escondido especificamente pela falha de joinndb precisa de evidência adicional: `dmlcheck` depende de `benchdb` e `dmlnovo` (`Makefile:964`), não de joinndb. Uma execução conjunta interrompida antes de chegar a dmlcheck poderia ocultá-lo, mas essa sequência não foi demonstrada. O impedimento direto de forupdcheck e prepcheck por joinndb está confirmado.
- Atribuir LIMIT ? exclusivamente a `sql_limit_integer` não descreve a causa reproduzida: a validação antecipada substitui o parâmetro por NULL antes do parser. A correção deve preservar a validação de LIMIT e tratar adequadamente parâmetros durante PREPARE.

A leitura integral não muda o veredito: há falhas reais a corrigir, mas nem a diferença entre INSERT e UPDATE nem o controle negativo de forupdcheck bastam para sustentar todas as interpretações do relatório.

## Correções posteriores: compat15

Após autorização do usuário, foram corrigidas as três falhas de PREPARE,
o tratamento de NULL por modo nos caminhos de INSERT/UPDATE reproduzidos
e os códigos de erro. A aceitação de INSERT simples no modo permissivo é
uma exceção legada mantida explicitamente para o Observium, e não uma
alegação de equivalência com MySQL. O teste de concorrência agora comprova
espera e progresso; o mecanismo de serialização não foi alterado.

Também foram corrigidos pg_dump -t/-T e COPY de nomes citados com ponto.
O pacote compat15 foi instalado e testado no subspace. Resultados, limites
e comandos estão na seção compat15 de [compat_audit.md](7585e95a-compat_audit.md).
As tabelas e pendências anteriores deste documento descrevem o estado
encontrado na revisão, antes dessas correções.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

