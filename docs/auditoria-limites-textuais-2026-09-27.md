> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# Auditoria de limites textuais — 27/09/2026

O pacote `0.5.8~glpiaudit39`, instalado por `.deb` no container descartável
`schip-text40` em subspace, passou em **4.998 verificações diferenciais**:
4.002 na criação, transação, rollback e DML; 996 após reinício real dos dois
servidores. Esta rodada não encontrou novo defeito da engine e não gerou
pacote audit40. Laboratório permanece audit39; produção não foi alterada.

## Cobertura

Seis tabelas, inicialmente com 320 registros cada: `utf8mb4_bin` e
`utf8mb4_unicode_ci`, combinadas com índice textual completo e prefixos de
1 e 16 caracteres. Valores nulos, vazios, espaços finais, letras acentuadas,
expansão `ß`/`ss`, caracteres ignoráveis, strings longas e duplicatas.
IDs ultrapassam 255, evitando depender da ordem numérica incidental do
sufixo físico de duplicatas.

Comparações `=`, `<`, `<=`, `>`, `>=`, ordenação nos dois sentidos com ID
como desempate, paginação, agrupamento e busca de NULL. UPDATE de chave
indexada dentro de transação, rollback, UPDATE confirmado e DELETE são
seguidos de nova comparação completa. Totais afetados pelo DML também
são comparados. Reinício verifica persistência de dados e índices.

Seis EXPLAINs da igualdade seletiva `v='z'` usam acesso `ref` pelo índice
`kv`. A ordenação composta declara `Using filesort`; não foi feita mudança
para remover essa ordenação. Não houve benchmark de CPU nesta rodada nem
conclusão de desempenho relativo ao MariaDB.

## Divergência da referência identificada

A primeira execução apresentou 88 diferenças após DML, todas na combinação
Unicode com prefixo de um caractere. O MariaDB deixou os registros com
`ß` inalterados no `UPDATE ... WHERE v='ss'`; o Schip os atualizou, conforme
a igualdade da collation e a própria varredura sem índice do MariaDB.

O teste definitivo seleciona os IDs de referência com `IGNORE INDEX(kv)`
no MariaDB e aplica seu DML por esses IDs. O Schip continua executando o
predicado textual original. Isso evita contaminar as comparações seguintes
com bancos que já divergiram por uma falha do índice da referência.

Para SELECT, o oráculo é a varredura MariaDB sem `kv`; o resultado com índice
também é registrado. Foram preservadas 82 diferenças entre as duas formas
na fase inicial e 36 após reinício. Todas as respostas Schip coincidiram
com a referência sem índice. Esses números representam consultas da matriz,
não uma contagem de defeitos independentes.

## Regressão e evidências

Teste: `test/text_boundary_review.py`; alvo `make textboundarycheck` para
servidores descartáveis já iniciados. O alvo abre outra conexão para verify;
reinício real exige usar as fases setup/verify/cleanup separadamente.
Nesta auditoria ambos os serviços foram reiniciados entre setup e verify.
Validações auxiliares: `py_compile`, expansão do alvo Makefile e diff check.
Não houve alteração C, portanto não se refez build ou sanitização.

Em auditoria-limites-textuais-2026-09-27/ (referência interna):

- `resultados.json`, `restart.json`: consultas, contagens e hashes SHA-256
  dos resultados coincidentes; respostas completas quando a referência
  indexada diverge, permitindo inspeção sem ocultar a divergência.
- `referencia-original.json`: primeiro caso divergente antes da correção
  do oráculo DML e primeira diferença entre planos da referência.
- `setup.log`, `restart.log`: vereditos.
- `planos.sql`, `planos-schip.txt`, `planos-maria.txt`: evidência de planos.

As limitações anteriores continuam: seis lacunas de recursos da matriz
ampla e diferenças de formato/estatísticas do EXPLAIN. Esta bateria não
substitui benchmarks GLPI nem amplia o suporte a esses recursos.
