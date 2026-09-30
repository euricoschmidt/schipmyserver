> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# SchipMyServer 0.5.14

Release de 29/09/2026. Instalada pelo usuário em **lab, subspace e observium**
(00:19 a 00:27). Pacote `schipmyserver_0.5.14_amd64.deb` (autocontido: as libs
vão dentro), SHA-256 iniciado por `f7414b9a18c6c692`; bibliotecas dos outros
produtos em `libschip_0.5.14` e `libschip-base_0.5.14` (ABI 3).

Validação antes da instalação: suítes locais sem regressão; diferencial contra
MariaDB real no subspace (10 suítes, 0 diferença de dado); diferencial do GLPI
no lab (3.563 consultas idênticas à 0.5.13); backup frio e `CHECK TABLE` nas três
máquinas (132, 597 e 1.524 tabelas OK). Backups em
`/var/backups/schipmyserver/release-0.5.13-*` e `release-0.5.14-*`.

## O que a 0.5.14 corrige

| Área | Antes | Agora |
|---|---|---|
| **Leitura suja** | leitura já em andamento via o não confirmado de outra transação (medido: 26% das somas erradas, inclusive valor de `ROLLBACK`) | o escritor espera as leituras em curso na tabela antes de alterá-la |
| **Espera por transação alheia** | reconferida a cada 5 ms e disputada com o comando novo; leituras 3.842/s → 40/s, p99 1,4 s | `eventfd` por worker + fila por senha compartilhada (leituras 2.790/s, p99 3,7 ms) |
| **Leitura só espera tabela alterada** | toda leitura esperava qualquer transação do banco | espera só se tocar tabela que a transação já alterou (leitura de outra tabela 400/s → 7.401/s) |
| **`JOIN` sem índice** | laço aninhado (3,7 s para 5.000 × 20.000) | *hash join* (0 ms), mesma ordem de saída |
| **`VARCHAR` indexado** | `JOIN` devolvia 1 par de 8; `a.t = b.t` acima de 64 bytes nunca casava | sonda por texto; resultado igual ao sem índice |
| **`IN (SELECT ...)`** | tratava coluna sem qualificador como de fora; rodava por linha (11,7 s) | resolve a subconsulta uma vez (4 ms) |
| **`GET_LOCK` e família** | sempre devolvia 1 | trava real entre workers, reentrante, solta na queda da conexão |
| **NUL em `VARCHAR`/`TEXT`** | `INSERT`/`UPDATE` cortava no 1º `0x00` sem erro | grava inteiro; `HEX(coluna)` mostra todos os bytes |
| **`UPDATE` em chave única** | 1064 "failed to update row" | 1062, como o `INSERT` |
| **`ORDER BY` com faixa** | saía invertido; `MIN`/`MAX` de texto longo truncava | corrigidos |

Variáveis de ambiente novas: `SCHIPMY_LEITURA_TABELA=0` volta à espera antiga
(toda leitura espera a transação do banco), sem reinstalar. `SCHIPMY_LOCK_WAIT`
continua valendo (50 s; 1205 ao vencer).

## Decisões que ficaram para depois

Ver as notas da [0.5.15](release-0.5.15.md).

## Testes novos

`texto_indice_check.sh`, `lock_check.sh`, `nul_texto_check.sh`,
`fila_transacao_check.sh`, `leitura_suja_check.sh`, `leitura_tabela_check.sh`,
`semijoin_check.sh`, Cada um falha
na 0.5.13.
