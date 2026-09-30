> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Correção das falhas do pg_dump — 2026-09-08

**Atualização de implantação:** a correção foi incluída no pacote normal
0.3.86 e [instalada no subspace e observium](atualizacao-0.3.86.md).
O pacote isolado mencionado abaixo corresponde à etapa anterior de validação.

As falhas reproduzidas com `pg_dump` 17.11 foram corrigidas no servidor.
Embora a queda acontecesse no cliente, a causa era a resposta incorreta da
camada de compatibilidade dos catálogos PostgreSQL.

## Causas e correções

1. **Políticas confundidas com usuários.** A consulta `getPolicies()` contém
   uma subconsulta a `pg_roles`. O reconhecimento por substring devolvia uma
   linha `oid/rolname` para a consulta de políticas. Sem a coluna `polrelid`,
   o cliente terminava em `strtoul(NULL)`, confirmado por gdb. O handler de
   usuários agora reconhece a projeção de `collectRoleNames()` no início da
   consulta, sem capturar essa subconsulta.
2. **Propriedades do banco confundidas com codificação.** No formato custom e
   com `--create`, `dumpDatabase()` consulta as propriedades completas do banco.
   Como a consulta contém `pg_encoding_to_char`, recebia somente a codificação,
   também provocando acesso a colunas ausentes. Foi acrescentada a resposta de
   19 colunas, antes do handler de codificação e da listagem `\l`.
3. **Configurações persistentes não modeladas.** O catálogo
   `pg_db_role_setting` agora responde vazio, pois não há configurações
   persistentes equivalentes. Antes sua consulta seguia para o executor SQL
   e falhava em `unnest` durante o dump custom.

Os contratos foram conferidos nas funções correspondentes do
[código oficial do PostgreSQL 17](https://github.com/postgres/postgres/blob/REL_17_STABLE/src/bin/pg_dump/pg_dump.c).
As mudanças estão em `src/pgmeta.c`; não alteram o laço de conexões nem TLS.

## Validação

- `make pgdumpselectcheck`: passou com nome exato, schema, curinga, exclusão,
  identificador citado, ausência de tabela, dump completo e `--create`.
- O teste foi ampliado para produzir arquivo custom e restaurá-lo com
  `pg_restore --exit-on-error`. Tanto a restauração SQL quanto a custom
  preservam as linhas e o comportamento de `CHECK NOT VALID`: aceitam a linha
  antiga inválida e recusam novas violações.
- `make pgdumpcheck`: passou.
- `make pgcheck`: 264 verificações, zero falhas.
- `make pgpolicycheck`: sete verificações, zero falhas.
- O mesmo teste de exportação/restauração passou no subspace com `pg_dump`
  17.11, usando `.deb` instalado isoladamente e as bibliotecas privadas da
  produção. O processo retornou zero.

Log local (referência interna) e
log do pacote no subspace (referência interna).

Pacote de validação:
`build/schipmyserver-pgdump-bench_0.3.85+pgdump1_amd64.deb`, instalado somente
em `/opt/schipmyserver-pgdump-bench`. SHA-256 do executável:
`5ea0756b0b14d81234249f2acfbebb1d85bdec58bf3b9d8d25dc0f8d3c6f1aa3`.
Na etapa de validação isolada, a produção não foi substituída; depois, o
[pacote normal 0.3.86 foi instalado nos dois hosts](atualizacao-0.3.86.md).
Os registros de falha do benchmark anterior
permanecem como evidência histórica, não como estado desta correção.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

