> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Ampliação de colunas variáveis — candidata 0.4.31

ALTER pode ampliar uma coluna de comprimento variável quando o tipo físico,
subtipo e quantidade de elementos permanecem iguais. Exemplos cobertos:
`MODIFY COLUMN txt VARCHAR(300)`, `CHANGE COLUMN bin bytes VARBINARY(300)`
e reordenação com `FIRST`. Redução de largura, troca texto/binário e mudança
de subtipo continuam recusadas por esse caminho.

O copiador lê o conteúdo e o grava na tabela temporária, reconstruindo
prefixos inline e referências aos arquivos externos. A regra vale para
representações variáveis existentes; não é conversão de CHAR para VARCHAR.
Índices são reconstruídos e IDs/descritivos já ativados acompanham o DDL.
Tabelas legadas sem descritores continuam sem ativação automática.

Não houve alteração de structs, catálogos, codecs de linha, bitmap de
capacidades ou backup binário v6. A reconstrução se limita à tabela alterada.
O limite da declaração continua sujeito aos limites atuais do motor; esta
etapa não equipara todos os tipos/limites a outros bancos.

## JSON 2.2

O teste com 70 mil bytes revelou estouro de pilha em Tags_vardump: o
formatador copiava o valor variável para um buffer de 1.024 bytes. Além do
tamanho, a representação textual antiga não preservava bytes zero e a
distinção NULL/vazio de forma confiável.

Valores de VARCHAR, VARBINARY e VARJSON passam a usar objetos de transporte:

```json
{"format":"schip-var-v1","null":0,"hex":["616263"]}
```

Cada bloco tem até 256 caracteres hexadecimais (128 bytes). Vazio usa `hex:[]`
com `null:0`; NULL usa `hex:[]` com `null:1`. Arrays de campos variáveis usam
arrays desses objetos. O importador valida versão, campos, blocos, tamanho
declarado e NULL antes de gravar a célula. VARJSON também passa pela validação
de sintaxe JSON. Conteúdo binário e textual é transportado por comprimento,
sem passar pelo formatador escalar de tamanho fixo.

O envelope de metadados continua SCHMETA1 sem alterações. O leitor aceita
JSON 2.0 e 2.1 pelo caminho legado e JSON 2.2 pelo novo caminho. O escritor
emite 2.2, inclusive para schema sem dados. A versão 0.4.30 pode ler a base
ampliada e o backup binário, mas deve recusar o JSON 2.2. Essa recusa evita
interpretar os objetos novos como texto comum.

O importador não oferece nova garantia de atomicidade do arquivo inteiro:
em uma falha, linhas anteriores podem já ter sido importadas. A validação
dos metadados continua anterior às linhas. Não foram alterados nesta etapa
os outros tipos do formatador JSON legado.

## Validação local

`varwidencheck`: 62 verificações. Cobre prefixo 7→64, largura até dois milhões,
conteúdo externo de 70 mil bytes (incluindo bytes zero), texto, NULL/vazio,
unicidade, identidade de coluna/índice/tabela, operações recusadas, reabertura
e restaurações binária/JSON. Um verificador Python independente confere o
JSON e os bytes, além de produzir casos inválidos de formato, hex, NULL,
tamanho de bloco e largura da coluna.

`storagecheck`: 182 verificações; cenário anterior de ampliação recusada foi
substituído por redução recusada e ampliação/reordenação bem-sucedida.
Regressões adicionais: nativeid 71, indexid 91, tableid 74, columnid 100,
objectmeta 61, metajson 65, backupwidth 76, indexmodel 191, SQL 788,
PostgreSQL 319, transações 43. Total: 2.123 verificações sem falhas.

Continuam pendentes novos codecs/tipos, collations, namespaces, exportação
SQL dos metadados e WAL/DDL durável. A ampliação não introduz atomicidade
de múltiplos arquivos diante de queda de processo/energia.

## Pacote instalado

Aprovado em contêiner Ubuntu 24.04 no subspace, sem montar dados de produção:
upgrade 0.4.30→0.4.31, nove suítes com bibliotecas instaladas, backup anterior,
SQL, restaurações, cinco casos de células JSON inválidas recusados. A 0.4.30
conseguiu abrir/copiar/restaurar a base e o backup binário; recusou JSON 2.2.
Harness: `test/var_widen_package.sh`. Log remoto:
`/var/tmp/schip-widen-GPnq6b/result.log`.

Pacote: `build/schipmyserver_0.4.31_amd64.deb`. SHA-256:
`a90958edd572c4099cc562dffb0a6bcb2441209a5a791c2445b30415177d0218`.
Subspace confirmado ativo na 0.4.21. Nenhuma conversão de produção;
observium não alterado.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

