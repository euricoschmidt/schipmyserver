> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Relatório Geral de Benchmarks Multi-Engine e Multi-Protocolo (`N=20.000` em `subspace`)

Este documento consolida a medição comparativa de desempenho executada diretamente no servidor **`root@subspace`** sob **$N = 20.000$ linhas** e 3 repetições (mediana), avaliando motores embarcados e servidores de banco de dados TCP, incluindo o novo módulo **SchipDB TCP PostgreSQL (Porta 5416)**.

---

## 1. Comparativo de Servidores de Banco de Dados TCP (Rede)

Mede a vazão por socket TCP em op/s sob 20.000 linhas no servidor `root@subspace`:

| Carga / Operação | MariaDB 11.8 (Porta 3306) | PostgreSQL 17.10 (Porta 5432) | **SchipDB TCP MySQL (Porta 3316)** | **SchipDB TCP PostgreSQL (Porta 5416)** | **Desempenho PG 5416 vs PG 5432 Oficial** |
|---|---:|---:|---:|---:|:---:|
| 🚀 **INSERT (autocommit)** | 1.560 op/s | 1.722 op/s | **32.394 op/s** | **31.930 op/s** | **+1.754% (18,5x mais rápido)** |
| ⚡ **INSERT (em transação)** | 28.611 op/s | 17.756 op/s | **32.460 op/s** | **31.768 op/s** | **+78,9% (1,79x mais rápido)** |
| 🔍 **SELECT pontual (PK)** | 18.841 op/s | 15.948 op/s | **29.032 op/s** | **29.209 op/s** | **+83,2% (1,83x mais rápido)** |
| 📊 **SELECT faixa (100)** | 13.167 op/s | 8.355 op/s | **21.347 op/s** | **20.340 op/s** | **+143,4% (2,43x mais rápido)** |
| 🔢 **COUNT(\*) filtrado** | 18.094 op/s | 8.523 op/s | **28.584 op/s** | **27.720 op/s** | **+225,2% (3,25x mais rápido)** |
| 🔗 **JOIN (filtro 1ª tab)** | 10.921 op/s | 6.114 op/s | **18.509 op/s** | **17.616 op/s** | **+188,1% (2,88x mais rápido)** |
| 🔗 **JOIN (filtro 2ª tab)** | 11.438 op/s | 6.180 op/s | **18.844 op/s** | **18.051 op/s** | **+192,1% (2,92x mais rápido)** |
| ✏️ **UPDATE por chave** | 1.523 op/s | 1.688 op/s | **29.745 op/s** | **29.272 op/s** | **+1.634% (17,3x mais rápido)** |
| 🗑️ **DELETE por chave** | 1.503 op/s | 1.757 op/s | **29.692 op/s** | **28.771 op/s** | **+1.537% (16,4x mais rápido)** |
| 🔄 **ROLLBACK (200x20)** | 27.123 op/s | 18.347 op/s | **32.308 op/s** | **31.318 op/s** | **+70,7% (1,71x mais rápido)** |

---

## 2. Comparativo de Motores Embarcados em Processo (Sem Rede)

Mede o desempenho diretamente em memória/mmap sem overhead de sockets TCP:

| Carga / Operação | Firebird 4.0 | SQLite 3 (durável) | SQLite 3 (relaxado WAL) | **SchipDB Embarcado (SQL)** | **SchipDB Nativo (C puro + Pt/Lt)** | **Vantagem C puro vs SQL** |
|---|---:|---:|---:|---:|---:|:---:|
| 🚀 **INSERT (autocommit)** | 236 op/s | 404 op/s | 66.791 op/s | **322.353 op/s** | **5.162.956 op/s** | **16,0x** |
| ⚡ **INSERT (em transação)** | 12.851 op/s | 238.113 op/s | 246.391 op/s | **328.036 op/s** | **5.162.956 op/s** | **15,7x** |
| 🔍 **SELECT pontual (PK)** | 6.384 op/s | 102.576 op/s | 149.612 op/s | **365.502 op/s** | **9.750.927 op/s** | **26,6x** |
| 📊 **SELECT faixa (100)** | 4.029 op/s | 52.023 op/s | 61.037 op/s | **77.418 op/s** | **1.510.108 op/s** | **19,5x** |
| 🔢 **COUNT(\*) filtrado** | 6.410 op/s | 98.587 op/s | 143.798 op/s | **210.754 op/s** | **1.516.851 op/s** | **7,2x** |
| 🔗 **JOIN (filtro 1ª tab)** | 3.051 op/s | 39.478 op/s | 45.876 op/s | **54.678 op/s** | **1.509.777 op/s** | **27,6x** |
| 🔗 **JOIN (filtro 2ª tab)** | 2.912 op/s | 42.499 op/s | 48.370 op/s | **58.199 op/s** | **1.509.777 op/s** | **25,9x** |
| ✏️ **UPDATE por chave** | 271 op/s | 410 op/s | 85.837 op/s | **207.642 op/s** | **5.379.151 op/s** | **25,9x** |
| 🗑️ **DELETE por chave** | 444 op/s | 406 op/s | 73.435 op/s | **198.405 op/s** | **3.163.137 op/s** | **15,9x** |
| 🔄 **ROLLBACK (200x20)** | 6.443 op/s | 216.424 op/s | 235.432 op/s | **313.149 op/s** | N/A (Pt/Lt) | - |

---

## 3. Principais Análises e Conclusões

1. **Eficiência do Novo Módulo PostgreSQL (Porta 5416)**:
   - O novo listener PostgreSQL (`schipmyserverd` porta `5416`) atinge **desempenho praticamente idêntico ao listener MySQL (porta 3316)** (~31.900 op/s em escrita autocommit e ~29.200 op/s em leitura pontual).
   - Em comparação com o **PostgreSQL 17.10 oficial (porta 5432)**, o SchipDB PostgreSQL na porta 5416 é **18,5x mais rápido em escrita autocommit** (31.930 op/s vs 1.722 op/s), **17,3x mais rápido em UPDATE** (29.272 op/s vs 1.688 op/s) e **2,9x mais rápido em JOINs** (18.051 op/s vs 6.180 op/s).

2. **Paridade Multi-Protocolo**:
   - Uma vez que ambas as portas (3316 e 5416) compartilham a mesma engine subjacente **SchipDB (`libschip`)**, a mudança de protocolo de rede adiciona overhead mínimo e imperceptível, garantindo velocidade máxima independente de usar conectores MySQL ou PostgreSQL.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

