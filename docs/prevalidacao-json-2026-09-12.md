> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Validação antecipada de células JSON — candidata 0.4.32

A importação de JSON 2.2 agora confere todas as células de comprimento
variável mapeadas para o banco de destino antes de iniciar a gravação.
Um valor inválido na última tabela não deixa linhas das tabelas anteriores
já importadas. O contador de importação também só é reiniciado depois dessa
validação. Dados e metadados existentes permanecem intactos quando ela falha.

O validador e o gravador compartilham o parser das células `schip-var-v1`.
São conferidos formato, hexadecimal, blocos, largura de destino, NULL,
NOT NULL, sintaxe de VARJSON e quantidade/separadores de elementos em arrays.
A passagem antecipada não inicializa registros, altera bitmap NULL nem
aloca blocos externos de dados. Decodifica uma célula por vez em memória.

Tabelas e campos inexistentes no destino continuam ignorados, como no
importador anterior. JSON 2.0/2.1 seguem pelo caminho legado; a proteção nova
se aplica às células enquadradas de JSON 2.2. Os valores são decodificados
novamente durante a importação, portanto há trabalho adicional de validação.

## Escopo e limites

Não é uma transação atômica para toda a importação. Conflitos de chave,
valores de outros tipos, falhas de escrita e encerramento do processo ainda
podem interromper uma importação após algumas gravações. Também não altera
a semântica de importar sobre registros já existentes. WAL e DDL durável
continuam pendentes.

Nenhuma mudança de struct, catálogo, bitmap de capacidades, codec ou versão
de transporte: backup binário v6 e JSON 2.2 permanecem compatíveis com 0.4.31.
Não existe migração de bases nesta etapa.

## Verificação

`jsonpreflightcheck`: 61 verificações sem falhas. Os cenários colocam uma
linha válida antes do erro, na mesma tabela ou em tabela anterior, com dados
preexistentes no destino. Conferem ausência de inserções parciais, contador,
reabertura e importação válida posterior. Casos inválidos: versão da célula,
hexadecimal, número ímpar de dígitos, NULL com conteúdo, largura excedida,
atributo duplicado, array vazio, texto legado em 2.2, NOT NULL e VARJSON.

Regressões: varwiden 62, storage 182, metajson 65, nativeid 71, indexid 91,
tableid 74, columnid 100, objectmeta 61, backupwidth 76, indexmodel 191,
SQL 788, PostgreSQL 319 e transações 43. Total: 2.184 verificações sem falhas.
`git diff --check` aprovado.

Pacote aprovado em contêiner Ubuntu 24.04 no subspace, sem montar dados de
produção. A mesma suíte reproduziu a falha na 0.4.31 e passou na 0.4.32.
Dez suítes executadas com bibliotecas instaladas; backup anterior restaurado;
bibliotecas 0.4.31 restauraram o backup binário e o JSON gerados pela nova.
Harness: `test/json_preflight_package.sh`. Log remoto:
`/var/tmp/schip-jsonpreflight-0TZhkn/result.log`.

Pacote: `build/schipmyserver_0.4.32_amd64.deb`. SHA-256:
`055104b0eb722eca39eec625f347d3f3ba1cc7809caea2360c01a4b77acd3906`.
Subspace confirmado ativo na 0.4.21. Observium não alterado;
nenhuma conversão de produção.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

