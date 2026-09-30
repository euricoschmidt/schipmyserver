> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietary documentation. -->

# Executive report

The current protocol, compatibility, security, and performance evidence is
maintained in [`RELATORIO_CONSOLIDADO_2026-09-22.md`](docs/RELATORIO_CONSOLIDADO_2026-09-22.md).
This English file is intentionally a short executive summary; detailed tables
are kept in one canonical document to prevent conflicting copies.

SchipMyServer serves MySQL/MariaDB, PostgreSQL, and Microsoft SQL Server through
TDS 7.4 in one daemon. Homologation on `root@subspace` uses ports 3316, 5416,
and 1416, plus the MySQL Unix socket.

The current validation set reports 243 authentication checks with zero failures,
107 T-SQL conformance checks with zero failures, 16 basic TDS checks with zero
failures, and 1,196 FK-link checks with zero failures.

Recent work removed repeated schema and authentication generation reads,
reduced per-row temporary work, and retained invalidation after DDL and at new
handshakes. Read benchmark numbers together with their host, date, row count,
repetition count, and durability settings. Historical numbers remain available
through Git history.

See the [consolidated report](docs/RELATORIO_CONSOLIDADO_2026-09-22.md) for the
method, results, limitations, and links to the detailed MySQL, PostgreSQL, and
MSSQL documents.
