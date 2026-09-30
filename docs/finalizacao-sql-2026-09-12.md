> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Erros na finalização de comandos SQL — candidata 0.4.36

INSERT/REPLACE, UPDATE e DELETE verificam o resultado do commit ou rollback
de sua transação automática. UPDATE FROM também verifica sua transação ou
savepoint, e a alteração do catálogo CHECK verifica a finalização própria.
Os savepoints de comandos DML reportam falha de rollback/liberação pelo
mesmo caminho de diagnóstico.

Antes, uma falha de sincronização no commit automático podia deixar o
resultado SQL marcado como sucesso. Agora o resultado é de erro e informa
que o estado ou a durabilidade são incertos. Quando há um erro anterior
do comando, o diagnóstico DML conserva uma versão limitada dessa mensagem.
Affected/matched/insert_id são zerados no erro de finalização, e errcod é
zerado para não apresentar a falha como mera violação de constraint.

Não se tenta desfazer automaticamente um commit que retornou erro:
`Tdb_commit` encerra a transação mesmo quando a sincronização falha, pois as
gravações já ocorreram. No caso de savepoints a transação continua pertencendo
ao chamador; a liberação não equivale a confirmar a transação inteira.

## Testes e limites

`sqlfinishcheck`: 209 verificações. Injeção exclusiva de testes em Tdb_sync,
retorno de rollback, rollback_to e release_savepoint. Confere alcance da
injeção, erro SQL explícito, contadores, classificação, mensagem anterior e
ciclo de vida da transação. A injeção de retorno de rollback/savepoint ocorre
após chamar a operação real; testa o tratamento do erro pelo executor.
`undoerrorcheck` continua cobrindo falhas dentro das operações de undo.

Cobertura: commit de INSERT, REPLACE, UPDATE, DELETE, UPDATE FROM e CHECK;
rollback de INSERT/UPDATE/UPDATE FROM; savepoints de DML/UPDATE FROM.
Falhas de memória podem ainda substituir o diagnóstico no tratamento global
de orçamento. Resultados já transmitidos por um callback não podem ser
retirados. A suíte de injeção testa o resultado do executor C, sem injeção
nos clientes de rede; as suítes normais SQL e PostgreSQL também são rodadas.
Como libschipsql é estática, comparar apenas libschip.so não reproduz o
executor antigo. A comparação dos pacotes usa os executáveis schipmycli
instalados por cada versão, com falha em Tdb_sync confirmada no log.

Não é uma auditoria completa de todos os chamadores de commit/rollback.
Não adiciona WAL, recuperação após crash nem undo infalível. Não modifica
structs, catálogos, capacidades, dados ou formatos: backup v6 e JSON 2.2
permanecem compatíveis. Nenhuma conversão de bases é necessária.

Regressões anteriores: 2.440 verificações; novas: 209; total local: 2.649
verificações sem falhas. Incluem dados/índices, SQL, PostgreSQL, transações,
relacionamentos, metadados e backups. A biblioteca de injeção é exclusiva
dos testes e não faz parte do pacote.

Continuam pendentes tipos/codecs, collations, namespaces, exportação SQL
de metadados, auditoria dos demais caminhos de erro e WAL/DDL durável.

## Pacote instalado

Aprovado em contêiner Ubuntu 24.04 no subspace, sem montar dados de produção.
O CLI do pacote 0.4.35 reportou sucesso com falha de sincronização injetada;
o CLI da 0.4.36 reportou erro de commit. Ambas as injeções foram confirmadas.
Quatorze suítes passaram com as bibliotecas instaladas novas; backup anterior
restaurado; executável/bibliotecas 0.4.35 restauraram backup binário e JSON
gerados pela nova. `git diff --check` aprovado.
Harness: `test/sql_finish_package.sh`. Log remoto:
`/var/tmp/schip-sqlfinish-5A16sv/result.log`.

Pacote: `build/schipmyserver_0.4.36_amd64.deb`. SHA-256:
`c0b2624c0a8eff2b7825d2d12b30bbce64a426ebd062ee594f75c9f0dce5b4a8`.
Subspace confirmado ativo na 0.4.21; observium não alterado.
Nenhuma conversão de produção.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

