<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Versão 0.3.89 — 2026-09-10

**Atualização posterior (2026-09-10, mesmo dia):** a primeira tentativa de
instalação sobre catálogo legado falhou no Zabbix com `keylen not math: 110`
(diagnóstico em [incidente-0.3.89-catalogo-legado.md](incidente-0.3.89-catalogo-legado.md)).
A migração então foi executada com o procedimento de 8 passos documentado
ali: **0.3.89 está instalado e confirmado em `root@subspace` e em
`root@observium` (produção)**, com os catálogos convertidos para 64 bytes
via `scripts/schip-catalog64.py` e validação em portas isoladas batendo com
a contagem de produção antes do corte. Diretórios originais preservados
como `.v1-<versão>-20260910` em ambos os hosts.

Versão de entrega do estado de desenvolvimento validado até o pacote isolado
`0.3.88+compat.24`. Gerada a pedido do usuário para continuidade por outro agente.

## Artefato gerado

- Pacote: `build-0.3.89/schipmyserver_0.3.89_amd64.deb`.
- Cópia local de distribuição: `../public/schipmyserver/schipmyserver_0.3.89_amd64.deb`.
- SHA-256 das duas cópias: `c62bfed97cd6f436e173f666a65e83f8d317c33cd0b3b784e49ddbacb016e8f4`.
- Metadados conferidos: pacote `schipmyserver`, versão `0.3.89`, arquitetura `amd64`;
  verificação de arquitetura do empacotador aprovada. Dependência mínima detectada:
  glibc 2.39. Não assumir instalação em distribuições com glibc mais antiga.

Compilação em diretório novo, com SDK local e `dbschip-admin` recompilado:

```sh
make -j4 deb OBJ_DIR=build-0.3.89 SCHIP_LIB="$PWD/build-0.3.89-sdk/lib" SCHIP_BIN="$PWD/build-0.3.89-sdk/bin"
```

As bibliotecas usadas na entrega estão preservadas em `build-0.3.89-sdk/lib`,
fora de `/tmp`. O pacote inclui bibliotecas privadas em `/usr/lib/schipmyserver`.

## Conteúdo e estado

- Identificadores físicos de tabela/coluna com 64 bytes e ferramenta de conversão
  de catálogo em `scripts/schip-catalog64.py`. MariaDB documenta 64 caracteres;
  PostgreSQL usa 63 bytes por padrão. Esses contratos não são equivalentes em Unicode.
- Correções acumuladas de SQL, metadados, defaults, JSON, integridade e catálogo
  de triggers: consultar o relatório de implementação, que discrimina cada etapa.
- TIME nativo em microssegundos com sinal, precisão de 0 a 6, sem reinterpretar
  inteiros antigos. Duração MariaDB e horário PostgreSQL têm declarações distintas.
- Comparações, agregados, atribuições, metadados e protocolos binários de TIME;
  preservação de frações em coerção numérica e rejeição de TIME inválido em triggers.

## Validação anterior à entrega

Na compilação nova da versão 0.3.89, repetidos e aprovados: 788 SQL, 282
PostgreSQL, 39 TIME SQL e 28 TIME binários. Evidências:
[SQL/TIME](implementacao-mariadb-2026-09-10/release0389-tests.log),
[PostgreSQL](implementacao-mariadb-2026-09-10/release0389-pg.log) e
[geração do pacote](implementacao-mariadb-2026-09-10/release0389-build.log).
O `.deb` normal 0.3.89 não foi instalado nesta entrega; a validação instalada
anterior foi feita no pacote isolado compat.24, conforme os resultados abaixo.

- 788 verificações SQL e 282 PostgreSQL, sem falhas.
- 39 verificações SQL de TIME e 28 binárias com clientes oficiais, locais e no
  `.deb` compat.24 instalado separadamente no subspace.
- Codec TIME: 7.063 verificações e 162 comparações com MariaDB 11.8.6;
  sanitizadores do codec sem falhas. Isso não é um teste sanitizado do servidor inteiro.
- Matriz MariaDB: 358 casos, 279 MATCH, 59 SAME_ERROR_CODE, 4 METADATA,
  2 WARNINGS, 8 SETUP_GAP, 3 REJECTS_VALID, 2 DATA, 1 ACCEPTS_REFERENCE_REJECTED.
- GLPI 11.0.8 instalado em banco descartável: 442 tabelas, 32 nomes acima de
  31 bytes, entidade raiz 0. Conferência de esquema ainda retorna 2, com 34 tabelas
  divergentes (antes 36), sem diferenças de TIME. Restam FLOAT, CHAR e JSON.

## Pendências antes de promoção

Não executar atualização direta de bancos legados sem conferir o formato dos
catálogos, backup e conversão. TIME legado como inteiro não identifica sozinho
seu tipo original; valores perdidos não podem ser recuperados por adivinhação.

Continuam pendentes: cobertura temporal completa, interval PostgreSQL, conversão
de dados e evolução do esquema, collations, DECIMAL ampliado, views/generated
columns, integridade referencial completa e recuperação após crash. Persistem
limites físicos/estruturais; esta versão não torna todas as estruturas ilimitadas.

## Continuidade e evidências

- [Memória de transferência](../memory.md).
- [Implementação acumulada](implementacao-compatibilidade-mariadb.md).
- [TIME: escopo, testes e limitações](time-compatibilidade.md).
- [Limites dinâmicos anteriores](limites-dinamicos-2026-09-09.md).
- Logs e matriz em `docs/implementacao-mariadb-2026-09-10/`.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

