> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Rollback de importação JSON — candidata 0.4.33

Depois da validação prévia, a importação inicia uma transação própria ou
cria um savepoint na transação do chamador. Em erro detectado, desfaz suas
gravações e restaura o contador anterior. Em sucesso, confirma a transação
própria; na transação do chamador apenas libera seu savepoint, permitindo
que o chamador confirme ou desfaça o conjunto posteriormente.

Savepoints são empilhados. A entrada interna `__schip_json_import` é sempre
a mais recente; uma entrada anterior com o mesmo nome continua intacta após
a liberação da interna. Alterações anteriores do chamador são preservadas
quando somente a importação falha.

## Registros e índices

A importação preserva recids explícitos e passa a recusar slots já ocupados.
Ela não é um UPDATE. Para restaurar sobre dados existentes, é necessário
usar um destino vazio, truncado, ou IDs que não estejam ocupados. Isso impede
que uma gravação direta de restauração contorne a atualização dos índices.

Foi corrigida também a limpeza de uma inserção com recid explícito e undo
registrado cuja chave é rejeitada. Tflat_writeindex já remove as chaves que
inseriu parcialmente; o slot físico é então marcado como apagado sem tentar
remover índices novamente. Assim o rollback não apaga a chave única do
registro preexistente que causou o conflito.

## Garantias e limites

Usa o mecanismo de undo existente, com seus limites de memória e de erro.
Não há WAL, garantia diante de queda de energia/processo, nem promessa de
restauração física byte a byte ou recuperação imediata de espaço externo.
Erros retornados pelas APIs de rollback/commit são reportados como erro de
finalização. Esta etapa não transforma DDL em operação durável.

Não altera structs, catálogos, codecs, capacidades ou formatos: backup
binário v6 e JSON 2.2 permanecem. A validação de células da 0.4.32 continua
anterior ao início das gravações. Nenhuma conversão de bases é necessária.

## Testes

`jsonrollbackcheck`: 55 verificações sem falhas. Cobre transação própria,
savepoint do chamador (inclusive mesmo nome), conflito após inserção anterior,
slot ocupado, recid com lacunas, valores externos de 500 bytes, contador,
preservação dos índices/dados antigos, reabertura, rollback pelo chamador de
uma importação bem-sucedida e commit da importação própria.

Regressões anteriores: 2.184 verificações; total: 2.239 sem falhas.
Incluem importação/backup, identidades, descritores, índices, SQL, PostgreSQL
e transações. Persistem as pendências de tipos/codecs novos, collations,
namespaces, exportação SQL dos metadados e WAL/DDL durável.

## Pacote instalado

Aprovado em contêiner Ubuntu 24.04 no subspace, sem montar dados de produção.
A mesma suíte reproduziu a falha na 0.4.32 e passou na 0.4.33. Onze suítes
rodaram com bibliotecas instaladas; backup anterior restaurado; bibliotecas
0.4.32 restauraram backup binário e JSON gerados pela nova versão.
Harness: `test/json_rollback_package.sh`. Log remoto:
`/var/tmp/schip-jsonrollback-vDc8ME/result.log`.

Pacote: `build/schipmyserver_0.4.33_amd64.deb`. SHA-256:
`432e08bfb117bf3aab8dc4b4bf8c378f1c6880505ed6a214a206813a18d31487`.
Subspace confirmado ativo na 0.4.21; observium não alterado.
Nenhuma conversão de produção.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

