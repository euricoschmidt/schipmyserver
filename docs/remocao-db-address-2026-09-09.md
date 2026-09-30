> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Remocao da dependencia de Db_address — 2026-09-09

A libschip deixou de embutir o dataset `dbaddress.c` e de abrir implicitamente
o banco `address`. Foram removidos `Db_address`, `Taddr_opendb`, `Taddr_getstr`,
`Tvar_addr`, `a_addr`, `P_addr`, `R_addr` e suas declaracoes/flags publicas.
`Tdb_close` nao fecha mais um banco global de enderecos recursivamente.

Os arquivos gerados `dbaddress.c` e `dbaddress.h` foram removidos da arvore
de headers, junto das copias antigas no SDK/distribuicao. `dblib.h` nao inclui
mais `dbaddress.h`, e o Makefile da biblioteca nao o publica mais.

Os tipos de armazenamento `Taddr`/`Taddr2` e os membros da uniao `Ttype`
nao foram alterados: eles nao dependem do banco global. Esta mudanca remove
a API antiga de resolucao/edicao de enderecos, sem mudar layouts de structs.

A recriacao `Tdb_open(Tdb_flg_create) -> Tdb_new -> Tdb_open` e independente
do suporte de enderecos e permanece. O registro `_Tdb` tambem permanece.

## Verificacao

- Build completo da libschip, ferramentas e publicacao dos headers aprovado.
- `make deb` do servidor aprovado.
- Varredura dos fontes/headers ativos e dos simbolos da biblioteca sem
  referencias a `Db_address` e as rotinas removidas.
- Pacote isolado `schipmyserver-workerdb-regression` versao
  `0.3.87+workerdb3` instalado no subspace, sem substituir o servico normal.
- SQL: 784 verificacoes, zero falhas (`/tmp/noaddress-sqlcheck.log`).
- Registro da biblioteca: 80 bancos, fechamento/reabertura e limpeza
  automatica aprovados (`/tmp/noaddress-registry.log`).
- Worker unico: 1.160 verificacoes com 80 bancos aprovadas
  (`/tmp/noaddress-workercheck.log`); Valgrind sem erros ou vazamentos
  (`/tmp/workerdb-valgrind.log`).

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

