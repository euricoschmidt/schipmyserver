> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Crescimento sob demanda e orçamento de memória

As coleções abaixo crescem conforme o uso. Quando o orçamento ou a alocação
impede o crescimento, a operação devolve erro; os elementos existentes não
são descartados para aceitar os novos.

| Coleção | Mudança |
| --- | --- |
| Foreign keys | Caches de filhos/pais e pendências sem os antigos tetos; cópias locais protegem cascatas reentrantes |
| Transação | Vetores dinâmicos de locks de tabelas e savepoints |
| MySQL | Statements binários e SQL nomeados, posições/tipos/valores dos parâmetros e quantidade de variáveis de sessão |
| PostgreSQL | Statements nomeados, SQL preparado, OIDs e parâmetros do Bind |
| Autorização | Leitura completa dos catálogos de contas, grants e opções, sem cortar em 1.024 registros |
| Recursos das contas | Contadores compartilhados crescem; cada worker atualiza seu mapeamento sob mutex compartilhado |
| Consultas | Grupos, hashes, DISTINCT, linhas de ordenação e coleta de registros para UPDATE/DELETE |
| Resultado | Buffer JSON cresce sob orçamento e devolve erro em vez de continuar escrevendo após falha |

## Configuração

`SCHIP_MEMORY_LIMIT` aceita um número inteiro positivo de bytes. O padrão é
**2.147.483.648 bytes (2 GiB)** desde a 0.4.61 (era 64 MiB, que recusava um valor
de 100 MiB): o maior valor dos dois dialetos é 1 GiB, e gravá-lo e devolvê-lo
consome ~1,25× isso. Ver `docs/zabbix-alertas-2026-09-15.md`. Exemplo para
restringir a 256 MiB:

```sh
SCHIP_MEMORY_LIMIT=268435456 ./build/schipmyserverd -1 -p 3307
```

Em serviço systemd, definir a mesma variável com `Environment=` no override
da unidade e reiniciar o serviço. Não são aceitos sufixos como `64M`.
Valor vazio, zero, inválido ou fora da representação resulta em orçamento
zero: não desabilita a proteção.

O limite se aplica separadamente às estruturas controladas de cada sessão,
transação, catálogo e consulta. No executor SQL, texto temporário, snapshots
de FK, vetores de trabalho e JSON compartilham o orçamento da consulta externa,
incluindo consultas aninhadas. O JSON retornado passa a pertencer ao chamador,
que continua responsável por `Tsql_free()`.

**Não é um teto de RSS do processo nem cobre todas as alocações do motor.**
Planos SQL, undo da transação, alguns buffers de protocolo e outras estruturas
legadas continuam fora dessa contabilidade. A soma de sessões, catálogos e
resultados retidos pode superar o valor configurado.

## Comportamento em falha

`dbmemory.h` verifica overflow e orçamento antes de alocar. A falha de
`realloc` preserva ponteiro, capacidade, conteúdo e contabilidade. O crescimento
é geométrico; perto do orçamento usa parte do saldo para evitar realocar um
vetor grande a cada inserção, deixando espaço para outras estruturas.

Os caminhos alterados não ignoram uma FK ou grant por falta de espaço. A leitura
de catálogo incompleta ou com erro é recusada. O fechamento de statements e o
fim da consulta/transação devolvem a memória contabilizada. Capacidade livre
dos registros de sessão pode ser mantida para reutilização até a desconexão.

Variáveis de sessão ainda têm nome e valor de tamanho limitado; valores grandes
são recusados, preservando o valor anterior, em vez de truncados no SET.

## Limites que permanecem

- Plano SQL: 192 colunas, 8 JOINs além da primeira tabela, 1.024 nós de expressão,
  32 argumentos por função e outros limites de parser/representação.
- Tabelas por banco: `Tdb_max_tables` (16.384), layout e identificadores do motor.
- Comprimentos de nomes, chaves e campos persistidos, além de alguns buffers
  de texto e do SQL preparado.
- Limites dos protocolos, como os 16 bits da contagem de parâmetros no
  `PREPARE_OK` MySQL, e proteções de recursão, timeout e admissão.

Remover esses limites exige alterar seus consumidores e, em alguns casos,
o formato dos dados; não basta trocar uma constante. Não houve migração de
formato persistido nesta alteração.

## Verificação

- `make dynamiclimitscheck`: crescimento, overflow, falha preservando memória,
  40 FKs/cascatas, 100 savepoints e 40 locks de tabelas.
- `make querylimitscheck`: 10.000 linhas em GROUP BY/DISTINCT, ordenação simples
  e com JOIN conferida linha por linha, top-N, falha por orçamento e preservação
  dos dados quando a coleta de DELETE falha.
- `make sessionlimitscheck`: 100 variáveis, statements e parâmetros pelos
  protocolos MySQL/PostgreSQL; rejeição de valor longo sem sobrescrever o anterior.
- `make sessionmemorycheck`: orçamento de 64 KiB, esgotamento, erro explícito,
  liberação e reutilização de statements nas duas portas.
- `make authlimitscheck`: 1.050 contas/grants, login e revogação/reconcessão.
- `make sqlcheck`: regressão geral do SQL.

As estruturas públicas `Tsql_result` e o callback de escrita de variável
mudaram: consumidores da libschip precisam recompilar. O servidor foi
recompilado após `make clean`. A validação remota usa um `.deb` separado em
`/usr/lib/schip/dynamic-limits-regression`, com Valgrind nos testes
de memória e sessões e autenticação também com dois workers.

Resultados finais: 365 verificações de estruturas/FKs, 20.022 de consultas,
921 de sessões, 685 de esgotamento/recuperação, 5.262 de contas/grants,
784 de SQL e 243 de autenticação geral, sem falhas. O teste de consultas
grandes usa orçamento de 512 MiB; o de esgotamento de sessões usa 64 KiB.
Valgrind: zero erros e zero bytes de heap retidos ao encerrar os testes
instrumentados do motor, consultas e sessões. A instrumentação encontrou
um tipo não inicializado no SELECT sintético; `Srv_selitem` passou a ser
inicializado antes de resolver cada expressão, e a repetição passou.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

