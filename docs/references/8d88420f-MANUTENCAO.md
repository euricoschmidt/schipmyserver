<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Manutenção e diagnóstico com `dbschip-admin`

`/schip/bin/dbschip-admin` é a ferramenta de manutenção de qualquer banco SchipDB. Ela
abre o banco pelos metadados em `<raiz>/<banco>/sets/` e opera sobre os arquivos
em `<raiz>/<banco>/data/`, sem depender do executável da aplicação.

## FKs SQL: reconstrução e migração para slots fixos

```sh
dbschip-admin -d meubanco -o fk-build
dbschip-admin -d meubanco -t minha_tabela -o fk-build
```

O formato v3 usa até dois arquivos por tabela, `.fk.s.lkn` e `.fk.m.lkn`,
com `reclen = 16 * número de relações` e gerações no cabeçalho. `-t` inclui
FKs de entrada e saída; relações já ativas também são preservadas na
reescrita dos arquivos compartilhados. Não é o comando `manut` dos Pt/Lt
nativos. O rebuild não pode ter escritas pendentes na transação.

Na migração v2, preserve backup e pare consumidores antigos. Execute com o
usuário do serviço; bancos grandes podem exigir o mesmo limite de descritores:

```sh
runuser -u schipmyserver -- prlimit --nofile=65536:65536 -- \
  env SCHIP_DBROOT=/var/lib/schipmyserver \
  dbschip-admin -d meubanco -o fk-build
```

Após publicação válida, os `.fk2_*` e `.ready` antigos são removidos. Referências
órfãs ou erros de E/S retornam falha; não apagar dados automaticamente para
contornar o erro. O caminho SQL permanece disponível para relações inativas.
Em versões novas, recompile consumidores: houve mudança de ABI em Tlnk/Tfile.
Detalhes em [FOREIGN_KEYS.md](649246aa-FOREIGN_KEYS.md).

```
dbschip-admin -d <banco> -o <comando> [opções]
```

O `-hash` costuma ser necessário: sem ele, qualquer divergência entre o dataset
compilado e o schema em disco encerra o processo antes de executar o comando —
que é justamente a situação em que se quer usar a ferramenta.

### Diretório raiz (`<raiz>`) e `SCHIP_DBROOT`

`<raiz>` é o `_DbRootDir`, cujo padrão é **`/var/lib/schipmyserver`**. Antes de abrir o banco,
`dbschip-admin` (e qualquer app SchipDB) faz `chdir(<raiz>)`, resolvendo então
`<banco>/sets/` e `<banco>/data/` relativos a ela.

A raiz pode ser trocada em tempo de execução pela variável de ambiente
**`SCHIP_DBROOT`**, sem recompilar nada:

```bash
SCHIP_DBROOT=/opt/bc-protege/data dbschip-admin -d bcprotege -o check -hash
```

Isso dá flexibilidade para operar bancos fora da raiz padrão — múltiplas instâncias,
cópias de teste, restaurações em caminho alternativo — apontando a mesma
ferramenta (ou a mesma aplicação) para qualquer raiz. Se `SCHIP_DBROOT` não
estiver definida, vale o padrão `/var/lib/schipmyserver`.

---

## 1. Diagnóstico: o dataset em operação

O comando mais útil quando algo não fecha é `-o dataset`. Ele **regenera o
dataset C a partir dos metadados que estão em disco**, ou seja, do layout que a
biblioteca realmente usa nas leituras e gravações:

```bash
dbschip-admin -d meubanco -o dataset -hash
# grava /tmp/dbmeubanco.c e /tmp/dbmeubanco.h
```

A geração é **fiel** ao que está em disco: tipo da tabela (inclusive
`Nullmap`), todos os flags de campo (`Icg`, `Icp`, `Ixs`, `Mt`), o catálogo de
índices adicionais (`s_index`) e os `DEFAULT` de cada coluna. Compilar o
arquivo gerado e chamar `Tdb_new()` reproduz o mesmo conjunto de chaves.

> Datasets gerados **antes de 2026-08-18** não têm essa fidelidade: os flags
> compostos, o `Nullmap`, o `s_index` e os defaults não eram emitidos. Regere,
> não conserte à mão.

Comparar esse par com o dataset compilado na aplicação responde de imediato a
pergunta "o registro em disco tem o mesmo formato que a minha struct?". As
divergências que importam:

| Divergência | Consequência |
|---|---|
| Campo a mais ou a menos na struct | Todos os campos seguintes ficam deslocados |
| Tamanho de `Type_char` diferente | Idem, a partir daquele campo |
| Ordem das tabelas em `N_*[]` diferente | Os enums `f_<banco>_<tabela>` mudam de valor e as ligações apontam para a tabela errada |

Uma conferência automatizável, útil em qualquer projeto:

```bash
dbschip-admin -d meubanco -o dataset -hash
diff <(sed 's/[[:space:]]\+/ /g' /tmp/dbmeubanco.h) \
     <(sed 's/[[:space:]]\+/ /g' src/dbmeubanco.h)
```

> **`Pt` sem `Lt` e `Pt` duplicado nem chegam a este ponto.** Um `Pt` sem `Lt`
> correspondente no pai, ou dois `Pt` do mesmo filho apontando para o mesmo
> pai, encerram o processo direto na abertura do banco (`Tdb_linkset`, erros
> `Tdb_err_orphanpt`/`Tdb_err_ptdup`) — antes mesmo de `-o dataset` rodar. Não
> é um `-hash` que resolve: é erro de declaração do schema, precisa corrigir o
> dataset (adicionar o `Lt` que falta, ou remover o `Pt` duplicado).

---

## 2. Reparo

### `-o check` — integridade das chaves estrangeiras

Percorre cada tabela e valida que todo campo com `cdfile` (chave estrangeira
que não seja `Lt`) aponta para um registro existente no pai.

```bash
dbschip-admin -d meubanco -o check -hash
```

Saída por tabela, com contagem de registros, bytes e erros:

```
Fase 1:      25900 Registros,     4062300 bytes,         0 erros  -> transacao.
```

Não altera nada. É o primeiro comando a rodar quando se suspeita de corrupção.

> **`-o check` não vê índice danificado.** Ele confere chave estrangeira, não
> a árvore. Medido em 2026-08-29 numa base com o índice `functions_2`
> comprovadamente corrompido — a busca exata perdia uma linha viva e a
> varredura por faixa devolvia outra duas vezes — e o `-o check` passou em
> silêncio. Para índice, veja abaixo.

### Índice suspeito: remova o arquivo e deixe recriar

Índice é dado **derivado**: o arquivo de dados é a fonte da verdade. Quando um
índice responde errado — uma contagem que não bate com a listagem do mesmo
predicado é o sintoma clássico — o reparo é apagar o `.idx` com o servidor
parado e reabrir a tabela:

```bash
systemctl stop schipmyserverd
rm /var/lib/schipmyserver/<banco>/data/<tabela>_<chave>.idx
systemctl start schipmyserverd     # "indice ... nao abriu; recriando a partir dos dados"
```

O servidor reconstrói na abertura, uma passada pelos dados alimentando todas
as chaves. Desde 0.3.27 ele faz isso **sozinho** quando encontra o índice sujo
(sessão anterior morta no meio de uma alteração).

> **Sobre o `-o index`:** ele termina em 0,084 s sobre 200 mil linhas com
> 8,5 MB de índice — tempo que não comporta uma reconstrução completa. Mas
> num laboratório controlado **não** se conseguiu produzir um caso em que
> isso desse resposta errada: um `.idx` comprovadamente atrasado continuou
> respondendo certo. A suspeita sobre o tempo fica registrada; a conclusão de
> que ele "não repara" **não** está provada. Prefira apagar o `.idx`, que é o
> caminho cujo funcionamento foi medido.

### `-o manut` — reconstrói as listas encadeadas

Refaz os relacionamentos 1:N (`Pt`/`Lt`) a partir dos valores das chaves
estrangeiras. Para cada tabela com relações, chama `Tdb_linkclear()` — que zera
as cabeças e os ponteiros — e reencadeia tudo percorrendo os registros.

```bash
dbschip-admin -d meubanco -o manut -hash
```

É o reparo indicado quando:

- `Tdb_forlist()` devolve menos filhos do que existem, ou entra em laço;
- um `Tdb_delete()` foi interrompido e deixou a lista partida;
- a aplicação gravou com um dataset cujo layout de ligações estava errado, e o
  layout já foi corrigido — os dados estão lá, só as listas ficaram inconsistentes.

Roda em duas fases: a primeira recalcula as cabeças nos pais, a segunda
reencadeia os filhos.

### `-o index` — reconstrói os índices

Chama `Tflat_reindex()` em cada tabela com campo `Ix`, refazendo os arquivos
`<tabela>_<campo>.idx` a partir dos registros.

```bash
dbschip-admin -d meubanco -o index -hash
```

Indicado quando uma busca por chave não encontra um registro que existe, ou
depois de recuperar um `.dat` sem os `.idx` correspondentes. Tabelas sem índice
são informadas e ignoradas.

### `-o fields` — conversão em massa de campos

Percorre os registros aplicando conversão a um tipo (`--type`) ou a um campo
específico (`-c`), e informa quantos foram verificados, quantos tinham erro e
quantos foram corrigidos. Use com `-t <tabela>` para limitar o alcance.

### `-o trim` — devolve o espaço não usado ao filesystem

```bash
dbschip-admin -d meubanco -o trim -hash
```

Percorre **todas as tabelas e todos os índices** do banco e trunca cada arquivo
ao seu high-water real (`count`), devolvendo ao filesystem a cauda pré-alocada
não usada. Isso reclama, por exemplo, o espaço de um índice que cresceu com
milhões de chaves e depois foi esvaziado, mas cujo arquivo ficou preso no
tamanho de pico.

Por que o arquivo fica grande sem isso: o índice cresce em blocos e só encolhe
no `close` quando o processo é o **último** a fechá-lo; uma saída suja (crash,
`kill`, contador de usuários inflado) deixava a cauda presa. O `-o trim` faz
essa redução sob demanda.

- **Seguro em base viva.** Cada arquivo só é truncado se o `dbschip-admin` for o
  **único dono** naquele instante (lock exclusivo OFD). Se a aplicação estiver
  com o arquivo aberto, ele é **pulado** — nada é truncado por baixo de quem
  usa. Para reaproveitar tudo, rode com a aplicação parada.
- **Reporta** os bytes liberados por arquivo e o total. Confirmação independente:
  `du -sh <banco>/data/` antes e depois.
- Não altera dados nem estrutura lógica; só remove espaço livre no fim dos
  arquivos.

Observação: o piso de cada arquivo é o diretório-raiz plano do índice
(`root_bits`, fixado na criação). Um índice `root_bits=16` nunca desce de
~512 KB mesmo vazio; se as tabelas costumam ser pequenas, reduzir o `root_bits`
na criação (recriando os arquivos) baixa esse piso.

---

## 3. Inspeção

| Comando | O que faz |
|---|---|
| `-o list` | Percorre todas as tabelas contando registros; com `-v`, exibe cada um |
| `-o struct` | Despeja a estrutura interna (`Tfile`, `Tvar`, `Tkey`, `Tlink`) em `/tmp/<tabela>.set` |
| `-o dump` | Exporta o banco inteiro em JSON |
| `-o json` | Exporta schema (com flags, índices e `DEFAULT`) e dados, via `Tags_database()` |
| `-o test` | Rotina de teste embutida por tabela |
| `-o menu` | Abre a TUI de navegação e manutenção em terminal |
| `-o keypad` | Diagnóstico de teclado da TUI |

---

## 4. Migração e importação

| Comando | O que faz |
|---|---|
| `-o migrate` | Migra os dados quando o schema mudou. É o único comando que tolera divergência de hash sem `-hash` |
| `-o fk-build` | Reconstrói/migra listas de FKs SQL para slots fixos; `-t` seleciona entrada e saída |
| `-o jsonimport` / `-o import-json` | Importa os **dados** de um JSON para dentro do banco; com `-n`, recria o banco antes |
| `-o jsonschema -i <arq.json>` | Cria o banco a partir do **schema** de um `-o json` (sem dados) |

---

## 4b. Backup e restauração

| Comando | O que faz |
|---|---|
| `-o backup [-f <arq>]` | Dump binário autodescrito do banco (ou de `-t <tabela>`); sem `-f`, escreve em stdout |
| `-o restore -i <arq>` | Carrega o dump. **Cria o banco** se ele não existir, usando o schema do cabeçalho |

```bash
$ dbschip-admin -d meubanco -o backup -f meubanco.sbk
$ SCHIP_DBROOT=/var/lib/novo dbschip-admin -d meubanco -o restore -i meubanco.sbk
```

O `recid` é preservado (é o que mantém `Pt`/`Lt` corretos), blob vai junto, e o
destino **pode ter schema diferente** da origem — o casamento é pelo nome do
campo. Detalhes do formato e dos limites em [BACKUP.md](9dc9c8a1-BACKUP.md).

O formato **XML foi removido** em 2026-08-18: a exportação existia, mas o
importador nunca esteve ligado a comando nenhum.

---

## 5. Opções de linha de comando

Interpretadas por `Tdb_opts()`, valem para qualquer aplicação que abra um banco
SchipDB passando `argv` — não só para o `dbschip-admin`.

| Opção | Efeito |
|---|---|
| `-d <banco>` | Nome do banco |
| `-o <comando>` | Comando a executar; **encerra o processo ao final** |
| `-t <tabela>` | Restringe o comando a uma tabela |
| `-c <campo>` | Restringe a um campo |
| `--type <tipo>` | Restringe a um tipo de domínio (`char`, `date`, `val`, `cnpj`, …) |
| `-hash` | Tolera divergência entre o hash do dataset e o schema em disco |
| `-n` | Recria o banco |
| `-r` | Reseta as tabelas |
| `-x` | Modo de correção |
| `-s` | Inclui as tabelas de sistema |
| `-v` | Verboso |
| `-U` | Upgrade de estrutura |
| `-l` | Liga o log de gravações |
| `-j <arquivo>` / `-i <arquivo>` / `-f <arquivo>` | JSON, entrada e arquivo de trabalho |
| `-u <usuário>` / `-p <senha>` | Credenciais, quando o banco tem controle de acesso |
| `-T <segundos>` | Timeout |

> **Cuidado ao passar `argv` para `Tdb_open()`.** Se a linha de comando da sua
> aplicação contiver `-o`, `Tdb_cmd()` executa o comando e chama `exit(0)` —
> o servidor sobe, executa um dump e morre. Passe `NULL` como `argv` quando não
> quiser esse comportamento.

---

## 6. Roteiro de diagnóstico

Quando uma gravação falha, uma lista vem incompleta ou uma busca não acha o que
existe:

1. **`-o dataset`** e compare com o dataset compilado. Resolve a maior parte dos
   casos, porque quase toda corrupção de leitura/escrita é layout divergente.
2. **`-o check`** para saber se as chaves estrangeiras apontam para registros
   válidos. Zero erros aqui elimina a hipótese de dado órfão.
3. **`-o manut`** para listas Pt/Lt nativas; **`-o fk-build`** para listas de FKs SQL.
4. **`-o index`** se a busca por chave falhar.
5. Se o layout divergia, **corrija o dataset e recrie o banco** — `-o manut` e
   `-o index` reparam a estrutura, não o conteúdo gravado em offsets errados.

---

## Veja também

- [DATASET.md](c1a2776b-DATASET.md) — regras do dataset C, `Pt`/`Lt` e hash de estrutura
- [ARQUIVOS_E_INDICES.md](f7aa0bcb-ARQUIVOS_E_INDICES.md) — flat-file, mmap e índices
- [LINKS_E_BLOBS.md](c4dfeb21-LINKS_E_BLOBS.md) — listas encadeadas e `Tdb_forlist`
- [API_RAPIDA.md](80831d44-API_RAPIDA.md) — funções, tipos e flags

---

### Propriedade Intelectual e Contato

**libschip** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*
