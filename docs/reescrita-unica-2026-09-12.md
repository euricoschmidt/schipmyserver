> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Unicidade na reescrita nativa — candidata 0.4.34

`Tdb_rewrite` passa a conferir todas as chaves únicas da imagem candidata
antes de remover entradas antigas ou gravar a linha. Uma chave encontrada
no mesmo recid é permitida; em outro recid é recusada com erro de duplicidade.
Chaves com NULL seguem a regra existente de exclusão da busca única.
A trava da tabela cobre a verificação e a gravação.

Isso protege também clientes da API C que não passam pelas verificações
do executor SQL. Antes, a API removia índices antigos, gravava a linha e
ignorava o erro ao inserir a nova chave, podendo retornar sucesso com dados
e índices divergentes. Agora colisões detectadas não alteram a linha antiga
nem seus índices. O buffer candidato do chamador não é convertido em dados
persistidos quando a chamada é recusada.

A função também verifica os retornos de `Tflat_writerec` e
`Tflat_writeindex`, propagando falha em vez de retornar um recid de sucesso.
Não foi acrescentado WAL nem recuperação completa de falhas de I/O após
iniciar as mutações. Os caminhos antigos de links e remoção de índices têm
APIs sem retorno de erro; esta etapa não promete cobrir essas falhas nem
torna o rollback existente infalível. A verificação preventiva é ignorada
durante a execução do próprio undo.

## Compatibilidade e custo

Nenhuma mudança de structs, catálogo, arquivos de dados, capacidades ou
versões de backup/JSON. Não há migração. A operação acrescenta uma busca
por chave única a cada reescrita normal, incluindo chaves inalteradas.
Desempenho sob carga não foi medido nesta etapa.

## Testes

`rewriteuniquecheck`: 78 verificações sem falhas. Usa diretamente a API C
para colisões na chave primária, UNIQUE nativa e índice composto nomeado,
alterando simultaneamente um campo com índice não único. Verifica as linhas
e as buscas anteriores, recusa em transação/savepoint, atualização válida,
reescrita sem mudança, rollback de atualização válida, NULL e reabertura.

Regressões incluem índices, SQL, PostgreSQL, transações, relacionamentos,
backups/importação e identidades. O teste de regressão é também executado
contra a biblioteca instalada da versão anterior para comprovar a falha.

Regressões anteriores: 2.239 verificações; nova suíte: 78; relacionamentos:
3. Total: 2.320 verificações sem falhas. `git diff --check` aprovado.

Continuam pendentes tipos/codecs novos, collations, namespaces, exportação
SQL dos metadados e WAL/DDL durável.

## Pacote instalado

Aprovado em contêiner Ubuntu 24.04 no subspace, sem montar dados de produção.
A mesma suíte reproduziu a falha na 0.4.33 e passou na 0.4.34. Doze suítes
rodaram com bibliotecas instaladas; backup anterior restaurado; bibliotecas
0.4.33 restauraram backup binário e JSON gerados pela nova versão.
Harness: `test/rewrite_unique_package.sh`. Log remoto:
`/var/tmp/schip-rewrite-D6tTao/result.log`.

Pacote: `build/schipmyserver_0.4.34_amd64.deb`. SHA-256:
`5d8f1b4be6fe5836d523e8c6f3c233f8ab85ea1230e3cb2013bb74eb3ddf57aa`.
Subspace confirmado ativo na 0.4.21; observium não alterado.
Nenhuma conversão de produção.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

