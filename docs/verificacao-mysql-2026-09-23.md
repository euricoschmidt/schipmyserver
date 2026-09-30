> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Verificação do dialeto MySQL/MariaDB — 2026-09-23

> **Entregue na 0.5.7** (23/09/2026). As versões `0.5.6~auditN` citadas
> abaixo foram builds de trabalho e nunca foram liberadas; tudo o que elas
> carregavam está no pacote `schipmyserver_0.5.7_amd64.deb`. Ver
> [atualizacao-0.5.7.md](atualizacao-0.5.7.md).

Mesmo método das verificações do MSSQL e do PostgreSQL: comparação com o
**MariaDB 11.8.6 real** (alcançado no `subspace`), e isolamento de cada
divergência antes de tocar em código.

## Linha de base

| suíte | antes |
|---|---|
| `coltypescheck` | 105 verificações, 0 falhas, 0 faltam |
| `dialetocheck` (espelho contra MariaDB real) | **502 de 506 (99%) — faltam 1, divergem 3** |

As 3 divergências são o que importa: casos em que o servidor devolve um
**valor diferente** do MariaDB, sem erro.

## 1. `GROUP_CONCAT` devolvia `CHAR` com o preenchimento

```
GROUP_CONCAT(c) sobre CHAR(10)
  schip : 'a          ,bb         '
  maria : 'a,bb'
```

Isolado forma por forma contra o MariaDB real:

| expressão | schip (antes) | MariaDB |
|---|---|---|
| `SELECT c` (CHAR) | `a` | `a` |
| **`GROUP_CONCAT(c)`** | **`a          ,bb         `** | `a,bb` |
| `GROUP_CONCAT(v)` (VARCHAR) | `um,dois` | `um,dois` |
| `CONCAT(c,'X')` | `aX` | `aX` |
| `LENGTH(c)` | `1` | `1` |
| `WHERE c='a'` | `1` | `1` |

Ou seja: **só o `GROUP_CONCAT` de coluna `CHAR`**. Todo o resto já aparava.

**Causa.** No ramo do `GROUP_CONCAT`, o caminho não-varlen chamava
`sql_tochar_bounded()` e seguia — sem o `sql_trim_spaces()` que o caminho de
linha (`Tchar_like` em `sql_emit_row`) e o `COUNT(DISTINCT)` logo abaixo já
aplicavam.

**Correção.** Aparar ali também, com a **mesma guarda** dos outros caminhos:
`Tchar_like` (só `Type_char`). `VARCHAR` fica de fora de propósito — nele o
espaço no fim é **dado**, e o MySQL o preserva. Um trim cego teria corrompido
VARCHAR.

Depois: `GROUP_CONCAT`, `SEPARATOR` e `DISTINCT` todos idênticos ao MariaDB.

## 2. Literal de texto no corpo de um gatilho derrubava o comando

A suíte acusava `FALTA INSERT apos OR REPLACE` e `DIFERE OR REPLACE troca
corpo`. Parecia defeito do `CREATE OR REPLACE TRIGGER`. **Não era** — é muito
mais amplo.

Reproduzido e isolado:

| valor no corpo do gatilho `AFTER INSERT` | resultado |
|---|---|
| `VALUES (NEW.id, 123)` | ok |
| `VALUES (NEW.id, NEW.v)` | ok |
| `VALUES (NEW.id, upper('ab'))` | ok |
| **`VALUES (NEW.id, 'txt')`** | **`ERROR 1064: FROM esperado`** |

Qualquer gatilho com um **literal de texto nu** no corpo fazia o
`INSERT`/`UPDATE` que o dispara falhar — com um erro de sintaxe que não tem
relação nenhuma com o comando que o cliente escreveu.

**Causa.** `trg_expr_motor()` avalia cada valor do corpo montando
`SELECT <expr>` e executando **no motor**. Com um literal de texto isso vira
`SELECT 'txt'`, e o parser do motor recusa item de `SELECT` sem `FROM`. Quem
atende `SELECT 'x'` vindo de um **cliente** é o servidor (`srvsel.c`); o
gatilho chama o motor direto e não passa por lá.

**Correção.** Literal sozinho (`TK_STRING`/`TK_NUMBER`/`TK_NULL` seguido do
fim da expressão) é resolvido no próprio avaliador, sem SQL. Além de corrigir,
poupa um parse e uma execução de SQL **por valor, a cada linha** do comando
disparador.

Conferido contra o MariaDB: literal, `NEW.*`, função e `NULL` agora dão o
mesmo resultado nos dois — inclusive o `NULL`, que ambos recusam em coluna
`NOT NULL`.

> **Por que isso nunca apareceu em produção:** os gatilhos de changelog do
> Zabbix são `insert into changelog (object,objectid,operation,clock) values
> (1,new.hostid,1,unix_timestamp())` — números, `new.*` e uma função, **sem
> um literal de texto**. Conferi os corpos reais no `subspace` antes de
> afirmar isso.

## Resultado

| suíte | antes | depois |
|---|---|---|
| `dialetocheck` | 502/506 (99%), 3 divergem | **506/506 (100%), 0 divergem** |
| `triggercheck` | 29, 0 falhas | 29, 0 falhas |
| `coltypescheck` | 105, 0 falhas | 105, 0 falhas |

Sem regressão: `sqlcheck` 823/0, `dmlcheck` 118/0, `pgcheck` 333/0 (1
divergência declarada), `mssqlcheck` 175/0, `joinncheck` 27/0, `transcheck`
43/0, `metacheck`/`dumpcheck` ok. `observiumquerycheck` nas 2 conhecidas.

Implantado como `0.5.6~audit17`. Produção conferida: Zabbix gravando ao vivo
sobre PG (247 linhas em 90 s, 412 hosts), REDCap/GLPI/WordPress/phpList/Drupal
corretos, zero crash.

## Observação anotada, fora deste escopo

A tabela `changelog` do Zabbix está **vazia** (0 linhas no total). Verifiquei
que **não** tem relação com o defeito acima — os gatilhos dela não usam
literal de texto. Fica registrado porque merece uma olhada própria.

## Aberto

- `observiumquerycheck`: as 2 falhas conhecidas (coluna ambígua `device_id`
  escolhe a 1ª do FROM; decimal de 20 dígitos vira `9999999999999999.9999`).
- `zbxtriggercheck` e `qcheck` exigem `DUMP=` e não foram exercitados.
