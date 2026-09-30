> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Propagação de erros de rollback — candidata 0.4.35

O executor de undo verifica os retornos ao remover uma inserção, ler e
reescrever a imagem anterior de uma atualização, restaurar uma exclusão,
reinserir seus índices e restaurar conteúdo externo. Uma falha retornada
por essas operações faz `Tdb_rollback` ou `Tdb_rollback_to` retornar ERRO.
As entradas restantes continuam sendo processadas, sem ocultar a falha.

Uma inserção rejeitada pode ter seu slot já removido pela limpeza da
gravação. O rollback distingue esse caso normal: slot além do contador ou
marcado como excluído não é removido novamente. Isso preserva a proteção
da chave conflitante implementada nas etapas anteriores.

## Limites

Esta é propagação de erro, não recuperação garantida. O mecanismo existente
libera as entradas processadas mesmo quando há falha. Rollback completo
encerra a transação; rollback para savepoint mantém a transação do chamador.
Um retorno ERRO significa que o estado pode estar parcialmente restaurado;
não se deve interpretar uma chamada posterior bem-sucedida como reparação
automática da falha anterior. Não foi criado um mecanismo de repetição do undo.

Operações que continuam sem retorno de erro, como `Tlnk_put` e partes do
caminho de remoção de índices, ainda não têm sua falha integralmente coberta.
Também não há WAL, garantias de crash recovery ou nova atomicidade de DDL.
Chamadores que ignoram o retorno de rollback continuam precisando de revisão.

Não altera structs, catálogos, capacidades, arquivos de dados ou formatos:
backup binário v6 e JSON 2.2 permanecem. Não requer conversão de bases.

## Validação

`undoerrorcheck`: 120 verificações. Uma biblioteca exclusiva de testes,
`undo_faults.so`, intercepta chamadas via LD_PRELOAD e injeta uma falha por
cenário. A suíte confirma que a falha realmente ocorreu e que o rollback a
propagou, nas seis operações, tanto para rollback completo quanto savepoint.
As bases desses testes são descartáveis: não se afirma que uma operação de
undo que falhou deixou os dados recuperados.

A biblioteca de injeção não é incorporada às bibliotecas do produto nem
ao pacote. As regressões de caminhos normais incluem a limpeza de inserção
rejeitada, importação, reescrita UNIQUE, índices, relacionamentos, SQL,
PostgreSQL, metadados e backups. Total local: 2.440 verificações sem falhas
(2.320 anteriores e 120 novas).

Continuam pendentes tipos/codecs novos, collations, namespaces, exportação
SQL de metadados, propagação completa de erros e WAL/DDL durável.

## Pacote instalado

Aprovado em contêiner Ubuntu 24.04 no subspace, sem montar dados de produção.
Na 0.4.34 as falhas foram injetadas e omitidas pelo retorno de rollback;
na 0.4.35 a mesma suíte passou. Treze suítes executadas com bibliotecas
instaladas; backup anterior restaurado; bibliotecas 0.4.34 restauraram
backup binário e JSON gerados pela nova versão. `git diff --check` aprovado.
Harness: `test/undo_errors_package.sh`. Log remoto:
`/var/tmp/schip-undoerrors-pyZs11/result.log`.

Pacote: `build/schipmyserver_0.4.35_amd64.deb`. SHA-256:
`e71877b9dc27ea307066bee47c10de02341959655eb9f856802f8acdc3243298`.
Subspace confirmado ativo na 0.4.21; observium não alterado.
Nenhuma conversão de produção.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

