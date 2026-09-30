<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Guia de Início Rápido (Getting Started)

Este guia apresenta o **SchipDB** do ponto de vista prático do desenvolvedor C. Você aprenderá como compilar a biblioteca, estruturar um schema, gerar o dataset nativo em C e criar uma aplicação de alta velocidade aproveitando acesso direto a structs em arquivos mapeados em memória (`mmap`).

---


## Compilador: gcc ou clang

Os dois compilam. A arvore usa clang quando ele existe e cai no `cc` do sistema
quando nao existe; `make CC=gcc` ou `make CC=clang` forcam a escolha. A deteccao
e as flags de LTO vivem em `lib/libschip/toolchain.mk`.

Ele mora na libschip mas serve a arvore inteira -- inclusive `libschipbase`,
`libschipjson`, `libschiphttp` e `libschiptree`, que sao **dependencias** da
libschip. Nao e' dependencia de codigo (nenhuma delas linka contra libschip):
e' configuracao de build compartilhada. Cada Makefile PROCURA o arquivo em vez
de fixar o caminho, e para com mensagem se nao achar -- melhor do que compilar
uma das libs com flags diferentes das do resto.

clang com `lld` e' o caminho recomendado -- foi com ele que as medidas de
desempenho foram feitas. Mas nada exige clang, e vale saber por que:

| | clang | gcc |
|---|---|---|
| objeto LTO | bitcode LLVM | GIMPLE |
| linker | `lld` (`-fuse-ld=lld`) | o padrao, plugin via `collect2` |
| arquivador | `ar` | **`gcc-ar`** (o `ar` comum descarta os simbolos LTO) |

Os dois formatos **nao se misturam**, e a falha e' silenciosa: linkar objeto LTO
de gcc com `lld` nao da erro de compilacao -- gera biblioteca vazia e o
executavel morre com `undefined symbol: main`. Por isso a escolha e' feita uma
vez, em `toolchain.mk`, e nao repetida em cada Makefile.

Para compilar sem LTO nenhum: `make LTO=0`.

## 1. Conceito Central: Por que o SchipDB é ultra-rápido?

No SchipDB, os registros ficam em um arquivo binário plano (*flat-file*) mapeado com `mmap`. Em vez de fazer parsing de SQL ou buscas por nome de campo no caminho quente (ex.: `json_get("nome")`), a ferramenta `-o dataset` gera um cabeçalho C (`.h`) e fonte (`.c`) com as structs nativas da aplicação.

* **Hot Path (Caminho Quente):** Acesso direto às structs geradas (`R_banco.tabela->campo`), sem serialização ou overhead de cópia.
* **Relacionamentos Persistidos (1:N):** Lista duplamente encadeada persistida em arquivos `.lkn` externos (`Pt`/`Lt` não ocupam espaço no registro), permitindo iterar filhos via `Tdb_forlist` sem varredura de tabela ou buscas secundárias.
* **Índices Schiptree:** Índices B-tree persistentes com `mmap` para busca exata, ordenação e limites.

---

## 2. Compilando a Biblioteca

Para compilar a biblioteca estática (`libschip.a`) e dinâmica (`libschip.so`):

```sh
make examples
make check
# Pacotes prontos: debs/; instalação descrita em INSTALL.md.
```

Os binários compilados serão colocados no diretório configurado no `Makefile` (por padrão `/usr/lib/schip/` ou no diretório de build).

### Diretório raiz dos bancos

Cada banco vive em `<raiz>/<banco>/` (com `sets/` e `data/`). A raiz padrão é
`/var/lib/schipmyserver` (`_DbRootDir`) — a mesma que o pacote do
schipmyserver instala, para que a biblioteca e o servidor não discordem sobre
onde o banco mora. Para operar bancos em outro caminho — múltiplas
instâncias, cópias de teste, restaurações — defina a variável de ambiente
**`SCHIP_DBROOT`** antes de rodar a aplicação ou o `dbschip-admin`:

```bash
export SCHIP_DBROOT=/opt/meuprojeto/data
/schip/bin/teste -o dataset          # agora resolve /opt/meuprojeto/data/teste/...
```

---

## 3. Estrutura e Geração de Dataset

O SchipDB permite definir a estrutura do seu banco através do utilitário `-o dataset` ou declarativamente via `dbschema.h`.

Para o banco de exemplo `teste`, executar o gerador:

```bash
/schip/bin/teste -o dataset
```

Este comando gera os arquivos `dbteste.h` e `dbteste.c` contendo:
* Structs C nativas (ex: `s_teste_vendedor`, `s_teste_cliente`);
* Estrutura global de ponteiros `P_teste` (ex: `P_teste.cliente`);
* Imagens globais de registro `R_teste` (registro ativo), `D_teste` (defaults), `O_teste` (imagem anterior);
* Arrays de metadados `N_teste` (`Tfile[]`) e `F_teste` (`Tfdata[]`).

---

## 4. Exemplo Prático Completo em C

Abaixo está um exemplo completo que demonstra abertura do banco, inserção direta em struct, consulta por índice, navegação de lista 1:N e execução SQL.

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Cabeçalhos públicos do SchipDB e do dataset gerado */
#include <dblib.h>
#include <dbteste.h>

/* Callback opcional chamado ao inicializar o banco */
void app_init(Tdb *db) {
    printf("Banco '%s' aberto com sucesso!\n", db->id);
}

int main(int argc, char **argv) {
    Tdb *db;

    /* 1. ABRIR OU CRIAR O BANCO DE DADOS */
    db = Tdb_open("teste", argv,
                  Tdb_flg_create | Tdb_flg_init | Tdb_flg_log_opened,
                  F_teste, N_teste, app_init);

    if (!db) {
        fprintf(stderr, "Erro ao abrir o banco de dados.\n");
        return 1;
    }

    /* 2. INSERÇÃO DE DADOS (HOT PATH VIA STRUCT NATIVA) */
    /* Prepara o buffer da tabela vendedor com valores padrão */
    Tfile_initrec(P_teste.vendedor, True);

    /* Atribuição direta nos campos da struct nativa C */
    R_teste.vendedor->cnpj = 66222333000181ULL;
    strncpy(R_teste.vendedor->nome, "Vendedor Central", sizeof(R_teste.vendedor->nome) - 1);
    R_teste.vendedor->comissao = 15.50;

    /* Grava o registro no mmap e atualiza índices automaticamente */
    Trec vendedor_recid = Tdb_write(P_teste.vendedor, Tflat_flg_newrec);
    if (vendedor_recid == ERRO) {
        printf("Erro ao gravar vendedor.\n");
    } else {
        printf("Vendedor inserido com sucesso (recid: %ld)\n", (long)vendedor_recid);
    }

    /* 3. INSERÇÃO DE FILHO RELACIONADO (1:N) */
    Tfile_initrec(P_teste.cliente, True);
    R_teste.cliente->cnpj = 11222333000199ULL;
    strncpy(R_teste.cliente->nome, "Cliente Exemplo Ltda", sizeof(R_teste.cliente->nome) - 1);
    R_teste.cliente->vendedorid = vendedor_recid; /* Chave estrangeira para o pai */

    Trec cliente_recid = Tdb_write(P_teste.cliente, Tflat_flg_newrec);
    printf("Cliente inserido (recid: %ld) vinculado ao Vendedor %ld\n",
           (long)cliente_recid, (long)vendedor_recid);

    /* 4. NAVEGAÇÃO 1:N INSTANTÂNEA VIA Tdb_forlist */
    printf("\n--- Clientes do Vendedor '%s' ---\n", R_teste.vendedor->nome);
    Tdb_forlist(P_teste.cliente, f_teste_vendedor, Tflat_flg_next) {
        /* O registro do cliente corrente é carregado automaticamente em R_teste.cliente */
        printf(" -> Cliente ID: %ld | Nome: %s | CNPJ: %llu\n",
               (long)P_teste.cliente->f->rec,
               R_teste.cliente->nome,
               (unsigned long long)R_teste.cliente->cnpj);
    }

    /* 5. CONSULTA SQL EMBUTIDA */
    printf("\n--- Consulta SQL Embutida ---\n");
    Tsql_result *res = Tsql_exec(db, "SELECT nome, comissao FROM vendedor WHERE comissao > 10.0");
    if (res && res->ok) {
        char *json = Tsql_json(res);
        printf("Resultado JSON: %s\n", json);
        Tsql_free(res);
    }

    /* 6. FECHAMENTO DO BANCO DE DADOS */
    Tdb_close(0, db);
    printf("\nBanco fechado com sucesso.\n");
    return 0;
}
```

---

## 5. Resumo das Operações Principais

| Operação | Código / Função | Descrição |
|---|---|---|
| **Abrir Banco** | `Tdb_open(name, argv, flags, F_banco, N_banco, callback)` | Abre o banco e carrega os mapeamentos `mmap`. |
| **Inicializar Buffer** | `Tfile_initrec(pfile, True)` | Zera/preenche valores padrão no buffer da tabela. |
| **Acesso a Campos** | `R_banco.tabela->campo` | Acesso direto sem busca por string no caminho quente. |
| **Inserir Registro** | `Tdb_write(pfile, Tflat_flg_newrec)` | Insere novo registro e atualiza índices e links. |
| **Atualizar Registro** | `Tdb_rewrite(pfile)` | Reescreve o registro posicionado alterando apenas índices modificados. |
| **Excluir Registro** | `Tdb_delete(pfile, recid)` | Desliga relacionamentos, remove índices e coloca o registro na lista de livres. |
| **Navegar Filhos 1:N** | `Tdb_forlist(filho, tabela_pai_id, Tflat_flg_next)` | Iteração instantânea em disco por ponteiros encadeados. |
| **Executar SQL** | `Tsql_exec(db, "SELECT...")` | Executa consultas SQL embutidas retornando `Tsql_result`. |
| **Fechar Banco** | `Tdb_close(0, db)` | Sincroniza o `mmap` (`msync`), ajusta contadores e fecha arquivos. |

---

## 6. Próximos Passos

Para entender a fundo a arquitetura e outros recursos avançados:
* [Arquitetura Interna](d18a876c-ARQUITETURA.md) — Metadados `Tdb`, `Tfile`, `Tvar`, `Tflat` e buffers.
* [Referência Rápida de API](80831d44-API_RAPIDA.md) — Lista completa de funções C e tipos de dados.
* [Relacionamentos e Blobs](c4dfeb21-LINKS_E_BLOBS.md) — Como funcionam os ponteiros `Pt`/`Lt` e subtabelas de blob.
* [Concorrência](12a19448-CONCORRENCIA.md) — Multi-processamento seguro com mutex robusto no `mmap`.

---

### Propriedade Intelectual e Contato

**libschip** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

