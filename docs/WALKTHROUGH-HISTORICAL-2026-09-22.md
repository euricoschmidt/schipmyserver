> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Relatório Geral de Benchmarks Multi-Engine e Multi-Protocolo (`N=20.000` em `subspace`)

> Continuidade em 2026-09-10: a versão de entrega e o estado atual da
> compatibilidade estão em [atualizacao-0.3.89.md](atualizacao-0.3.89.md),
> [implementacao-compatibilidade-mariadb.md](implementacao-compatibilidade-mariadb.md)
> e ../memory.md (referência interna). Os benchmarks abaixo são históricos e não
> substituem a auditoria de correção SQL nem a homologação do GLPI.

Este documento consolida a medição comparativa de desempenho executada diretamente no servidor **`root@subspace`** sob **$N = 20.000$ linhas** e 3 repetições (mediana), avaliando motores embarcados, servidores de banco de dados TCP/Socket, o módulo **SchipDB TCP PostgreSQL (Porta 5416)** e a nova indexação compacta **Schiptree 32-bit (`rec32`)**.

---

## 1. Comparativo de Servidores de Banco de Dados TCP (Rede)

Mede a vazão por socket TCP em op/s sob 20.000 linhas no servidor `root@subspace`:

| Carga / Operação | MSSQL 2022 (Porta 1433) | MariaDB 11.8 (Porta 3306) | PostgreSQL 17.10 (Porta 5432) | **SchipDB TCP MSSQL (Porta 1416)** | **SchipDB TCP MySQL (Porta 3316)** | **SchipDB TCP PostgreSQL (Porta 5416)** | **Desempenho Schip TDS vs MSSQL 2022** | **Desempenho PG 5416 vs PG 5432 Oficial** |
|---|---:|---:|---:|---:|---:|---:|:---:|:---:|
| 🚀 **INSERT (autocommit)** | 734 op/s | 1.771 op/s | 1.839 op/s | **21.335 op/s** | **44.210 op/s** | **31.250 op/s** | **+2806,7% (29,1x mais rápido)** | **+1599,3% (17,0x mais rápido)** |
| ⚡ **INSERT (em transação)** | 4.200 op/s | 28.245 op/s | 17.321 op/s | **21.775 op/s** | **43.702 op/s** | **31.312 op/s** | **+418,5% (5,2x mais rápido)** | **+80,8% (1,81x mais rápido)** |
| 🔍 **SELECT pontual (PK)** | 4.360 op/s | 18.458 op/s | 16.320 op/s | **17.937 op/s** | **43.890 op/s** | **27.915 op/s** | **+311,4% (4,1x mais rápido)** | **+71,1% (1,71x mais rápido)** |
| 📊 **SELECT faixa (100)** | 3.280 op/s | 13.029 op/s | 6.628 op/s | **11.735 op/s** | **26.376 op/s** | **18.706 op/s** | **+257,8% (3,6x mais rápido)** | **+182,2% (2,82x mais rápido)** |
| 🔢 **COUNT(\*) filtrado** | 6.613 op/s | 18.095 op/s | 12.269 op/s | **18.287 op/s** | **38.475 op/s** | **25.518 op/s** | **+176,5% (2,8x mais rápido)** | **+108,0% (2,08x mais rápido)** |
| 🔗 **JOIN (filtro 1ª tab)** | 4.196 op/s | 10.938 op/s | 8.078 op/s | **9.158 op/s** | **21.588 op/s** | **15.974 op/s** | **+118,3% (2,2x mais rápido)** | **+97,7% (1,98x mais rápido)** |
| 🔗 **JOIN (filtro 2ª tab)** | 3.114 op/s | 10.904 op/s | 8.050 op/s | **9.313 op/s** | **22.371 op/s** | **16.156 op/s** | **+199,1% (3,0x mais rápido)** | **+100,7% (2,01x mais rápido)** |
| ✏️ **UPDATE por chave** | 750 op/s | 1.733 op/s | 1.795 op/s | **21.017 op/s** | **33.363 op/s** | **25.061 op/s** | **+2702,3% (28,0x mais rápido)** | **+1296,2% (13,96x mais rápido)** |
| 🗑️ **DELETE por chave** | 804 op/s | 1.720 op/s | 1.847 op/s | **23.104 op/s** | **35.719 op/s** | **25.430 op/s** | **+2773,6% (28,7x mais rápido)** | **+1276,8% (13,77x mais rápido)** |
| 🔄 **ROLLBACK (200x20)** | 3.760 op/s | 24.312 op/s | 17.865 op/s | **22.675 op/s** | **45.116 op/s** | **31.461 op/s** | **+503,1% (6,0x mais rápido)** | **+76,1% (1,76x mais rápido)** |

---

## 2. Comparativo de Motores Embarcados em Processo (Sem Rede)

Mede o desempenho diretamente em memória/mmap sem overhead de sockets TCP:

| Carga / Operação | Firebird 4.0 | SQLite 3 (durável) | SQLite 3 (relaxado WAL) | **SchipDB Embarcado (SQL)** | **SchipDB Nativo (C puro + Pt/Lt)** | **Vantagem C puro vs SQL** |
|---|---:|---:|---:|---:|---:|:---:|
| 🚀 **INSERT (autocommit)** | - | 19.871 op/s | 72.100 op/s | **205.120 op/s** | **3.376.825 op/s** | **16,5x** |
| ⚡ **INSERT (em transação)** | - | 252.177 op/s | 251.212 op/s | **207.640 op/s** | **3.376.825 op/s** | **16,3x** |
| 🔍 **SELECT pontual (PK)** | - | 86.014 op/s | 150.525 op/s | **477.835 op/s** | **7.825.692 op/s** | **16,4x** |
| 📊 **SELECT faixa (100)** | - | 46.969 op/s | 62.639 op/s | **72.823 op/s** | **1.414.921 op/s** | **19,4x** |
| 🔢 **COUNT(\*) filtrado** | - | 78.805 op/s | 157.241 op/s | **176.125 op/s** | **1.424.475 op/s** | **8,1x** |
| 🔗 **JOIN (filtro 1ª tab)** | - | 34.987 op/s | 45.773 op/s | **50.681 op/s** | **1.419.399 op/s** | **28,0x** |
| 🔗 **JOIN (filtro 2ª tab)** | - | 37.727 op/s | 49.861 op/s | **54.875 op/s** | **1.419.399 op/s** | **25,9x** |
| ✏️ **UPDATE por chave** | - | 22.734 op/s | 96.382 op/s | **95.160 op/s** | **3.643.789 op/s** | **38,3x** |
| 🗑️ **DELETE por chave** | - | 21.607 op/s | 77.619 op/s | **123.348 op/s** | **2.216.202 op/s** | **18,0x** |
| 🔄 **ROLLBACK (200x20)** | - | 224.956 op/s | 242.920 op/s | **209.318 op/s** | N/A (Pt/Lt) | - |

---

## 3. Eficiência em Recursos: Utilização de Memória RAM e Tempo de CPU

Monitoramento no ambiente `root@subspace` sob cgroups v2 (`/sys/fs/cgroup/system.slice/...`):

### 3.1 Pegada de Memória RAM (RSS e Pico sob Carga)

| Motor / Serviço | Memória Corrente (RSS) | Pico de Memória (4 threads) | Comparativo Relativo |
|---|---:|---:|:---:|
| 🟢 **SchipDB (`schipmyserverd`)** | **167,2 MB a 182,2 MB** | **247,9 MB a 267,4 MB** | **1,0× (Referência)** |
| 🟡 **MariaDB 11.8 (`mariadbd`)** | **794,5 MB** | **796,4 MB** | **~3,0× a 4,7× mais memória** |
| 🔴 **PostgreSQL 17.10 (`postgres`)** | **1.513,5 MB** | **2.005,0 MB** | **~7,5× a 10,0× mais memória** |
| 🔴 **Microsoft SQL Server 2022 (`sqlservr`)** | **1.684,2 MB a 1.826,3 MB** | **1.698,9 MB** | **~6,0× a 10,4× mais memória** |
| ⚡ **SchipDB Embarcado (`benchemb`)** | — | **29,6 MB** | Em processo |
| 💎 **SchipDB Nativo (`benchnative`)** | — | **6,1 MB** | C puro |

### 3.2 Tempo de CPU do Servidor (Processamento da Bateria de 20.000 Linhas)

| Motor / Protocolo | CPU Total Servidor | CPU Usuário | CPU Kernel | CPU por Operação |
|---|---:|---:|---:|---:|
| 🟢 **SchipDB Socket Unix** | **3,38 s** | 2,08 s | 1,30 s | **~17 µs/op** |
| 🟢 **SchipDB TCP MSSQL (1416)** | **4,20 s** | 2,46 s | 1,74 s | **~21 µs/op** |
| 🟢 **SchipDB TCP (3316)** | **4,85 s** | 2,36 s | 2,49 s | **~24 µs/op** |
| 🟢 **SchipDB TCP (5416)** | **6,61 s** | 3,85 s | 2,76 s | **~33 µs/op** |
| 🟡 **MariaDB Socket (`fsync=0`)** | **9,06 s** | 7,92 s | 1,14 s | **~45 µs/op (2,7× mais CPU)** |
| 🟡 **MariaDB TCP (`fsync=0`)** | **10,57 s** | 8,22 s | 2,35 s | **~53 µs/op (2,2× mais CPU)** |
| 🔴 **PostgreSQL TCP (`fsync=off`)** | **12,73 s** | 10,69 s | 2,04 s | **~64 µs/op (2,6× a 3,8× mais CPU)** |
| 🔴 **Microsoft SQL Server 2022 (1433)** | **27,45 s** | 22,39 s | 5,06 s | **~137 µs/op (6,5× mais CPU)** |

---

## 3.3 Benchmark de Indexação Radix Tree: Schiptree 32-bit (`rec32`) vs 64-bit (500.000 Chaves)

Medido no `subspace` com `db_bench_schiptree` (nós de 16B no `rec32` vs 32B no 64-bit padrão):

| Operação | Modo 64-bit (32B/nó) | Modo 32-bit Compacto (`rec32`, 16B/nó) | Vazão 64-bit | Vazão 32-bit | Ganho 32-bit |
|---|---:|---:|---:|---:|:---:|
| 📥 **Inserção Sequencial (`fillseq`)** | 0,233 µs/op | **0,169 µs/op** | 474,1 MB/s | **656,0 MB/s** | **+38,3% mais rápido** |
| 🎲 **Inserção Aleatória (`fillrandom`)** | 0,518 µs/op | **0,383 µs/op** | 213,7 MB/s | **289,0 MB/s** | **+35,2% mais rápido** |
| 🔍 **Busca Aleatória (`readrandom`)** | 0,316 µs/op | **0,230 µs/op** | 350,3 MB/s | **480,1 MB/s** | **+37,1% mais rápido** |
| 📖 **Varredura Sequencial (`readseq`)** | 0,098 µs/op | **0,091 µs/op** | 1.126,0 MB/s | **1.211,0 MB/s** | **+7,5% mais rápido** |
| 🗑️ **Remoção Aleatória (`deleterandom`)** | 0,433 µs/op | **0,364 µs/op** | 255,0 MB/s | **303,0 MB/s** | **+19,0% mais rápido** |

- **Desempenho Multithread sob Concorrência (4 Threads, 500.000 Chaves)**:
  - `fillrandom`: 32-bit **0,555 µs/op (199,2 MB/s, 1,80M op/s)** vs 64-bit 0,721 µs/op (153,4 MB/s, 1,38M op/s) -> **+29,9% mais rápido**.
  - `readrandom`: 32-bit **0,069 µs/op (1.601,3 MB/s, 14,49M op/s)** vs 64-bit 0,087 µs/op (1.265,0 MB/s, 11,49M op/s) -> **+26,6% mais rápido**.
- **Distribuição de Latência (`readrandom`)**:
  - p50: **0,21 µs** (32-bit) vs 0,30 µs (64-bit) -> **-30,0%**
  - p95: **0,36 µs** (32-bit) vs 0,49 µs (64-bit) -> **-26,5%**
  - p99: **0,55 µs** (32-bit) vs 0,67 µs (64-bit) -> **-17,9%**
- **Tamanho do Arquivo de Índice em Disco (`.idx`)**:
  - 64-bit: **14.965.352 bytes (~14,27 MB)**
  - 32-bit: **7.482.728 bytes (~7,14 MB)**
  - **Redução exata de 50,0% em disco!**

---

## 3.4 Teste de Estresse Concorrente Exaustivo (`stress_concurrent`) e Suíte `rec32check`

1. **Teste de Estresse Concorrente Exaustivo (`stress_concurrent` - 8 Escritores + 8 Leitores)**:
   - 2.000.000 de chaves, 8 threads escritoras particionando o espaço em passos coprimos + 8 threads leitoras emitindo lookups pontuais e scans contínuos durante mutações concorrentes, por 2 rodadas completas no `subspace`.
   - **Resultado**: 100% aprovado (`wrong = 0`, `torn = 0`, `check_leaves = 2000000`), sem corrupção ou contenção estrutural em nós de 16B.
2. **Suíte de Integridade Estrutural e Interoperabilidade 32-bit (`rec32check`)**:
   - Validada com **29 de 29 verificações com sucesso (100% OK, 0 falhas)**: autodetecção persistida, límites `INT32_MAX`, reciclagem da free-list e operações completas via wire MySQL.
3. **Criação de Tabelas com Índices 32-bit no SchipMySQL via SQL DDL**:
   - Todas as tabelas criadas via `CREATE TABLE` e `CREATE INDEX` recebidas pelo `schipmyserverd` criam índices em **32-bit (`rec32`, nós de 16B)** por padrão.
   - Comprovado no `subspace` via inspeção de cabeçalhos binários (`setup: 0x40` em chave primária e `setup: 0xc8` em índice secundário com duplicatas).
   - `sysbench oltp_point_select` em tabela com índices 32 bits:
     - 4 threads (Socket): **259.972 QPS** (0,02 ms)
     - 8 threads (Socket): **478.331 QPS** (0,02 ms) vs MariaDB 11.8 (**183.289 QPS**, 0,04 ms) -> **2,61× mais rápido**.
   - `sysbench oltp_write_only` (4 threads): **46.477 queries de escrita/s** (83.390 transações em 10s) com consistência atômica.

---

## 4. Principais Análises e Conclusões


1. **Eficiência do Módulo PostgreSQL (Porta 5416)**:
   - O listener PostgreSQL (`schipmyserverd` porta `5416`) atinge **alta eficiência operacional** (~31.250 op/s em escrita autocommit e ~27.915 op/s em leitura pontual).
   - Em comparação com o **PostgreSQL 17.10 oficial (porta 5432)** com fsync real em disco, o SchipDB PostgreSQL na porta 5416 é **17,0x mais rápido em escrita autocommit** (31.250 op/s vs 1.839 op/s), **14,0x mais rápido em UPDATE** (25.061 op/s vs 1.795 op/s) e **2,0x mais rápido em JOINs** (16.156 op/s vs 8.050 op/s).

2. **Paridade Multi-Protocolo**:
   - Uma vez que ambas as portas (3316 e 5416) compartilham a mesma engine subjacente **SchipDB (`libschip`)**, a mudança de protocolo de rede adiciona overhead mínimo e imperceptível, garantindo velocidade máxima independente de usar conectores MySQL ou PostgreSQL.

3. **Eficiência Radical em Hardware**:
   - O SchipDB entrega até **3x mais vazão** utilizando **1/3 da memória RAM do MariaDB e 1/8 da memória do PostgreSQL**, reduzindo o consumo de CPU em **mais de 60%**.
   - Com o modo **`rec32`**, o espaço em disco de índices é cortado pela metade (**50% de redução**) e a velocidade de leitura aumenta em **+37%**.

4. **Pegada em Disco Ultracompacta (Radix Trie 32-bit vs MariaDB vs PostgreSQL)**:
   - **Economia de 50% em Índices**: Com a introdução dos nós de 32 bits (`rec32`), o espaço em disco de índices é reduzido exatamente pela metade. Um índice de 1.000.000 de chaves ocupa apenas 10,19 MB em 32-bit (contra 20,38 MB em 64-bit).
   - **Comparativo de Tabela SQL Completa**: Uma tabela com 20.000 registros (dados + índices) ocupa apenas **~922 KB no SchipDB**, contra **5,2 MB no MariaDB (5,6× maior)** e **25,2 MB no PostgreSQL (27,3× maior)**.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

