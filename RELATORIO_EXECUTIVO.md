> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Documentacao proprietaria. -->

# Relatório executivo

O SchipMyServer concentra os resultados atuais de protocolo, compatibilidade,
segurança e desempenho em [`RELATORIO_CONSOLIDADO_2026-09-22.md`](docs/RELATORIO_CONSOLIDADO_2026-09-22.md).
Este arquivo é apenas o resumo para leitura executiva; as tabelas técnicas não
são duplicadas aqui.

## Situação

O daemon atende MySQL/MariaDB, PostgreSQL e Microsoft SQL Server por TDS 7.4
no mesmo processo. No `root@subspace`, a homologação usa as portas 3316, 5416 e
1416, além do socket Unix MySQL.

As suítes funcionais atuais confirmam 243 verificações de autenticação sem
falhas, 107 testes T-SQL sem falhas, 16 testes TDS sem falhas e 1.196
verificações de links de FK sem falhas.

## Desempenho e risco

As otimizações recentes removeram leituras repetidas de gerações de schema e
autenticação, reduziram trabalho temporário por linha e preservaram a
invalidação em DDL e novos handshakes. O serviço otimizado está ativo na
homologação. Benchmarks devem ser lidos com host, data, volume e durabilidade
registrados; números antigos permanecem no histórico do Git.

Para metodologia, resultados e limitações, consulte o
[`relatório consolidado`](docs/RELATORIO_CONSOLIDADO_2026-09-22.md). Para operação,
consulte [`MANUAL.md`](docs/MANUAL.md).
