> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# SchipMyServer 0.5.9

Versão final de 27/09/2026, com numeração confirmada pelo usuário durante a
implantação. Consolida as correções e otimizações validadas até
0.5.8~glpiaudit50. `make deb` gera 0.5.9 por padrão. Binários e bibliotecas
foram comparados com a audit50 e são idênticos; a alteração é na versão do
pacote. O banner de compatibilidade MySQL permanece independente dessa versão.

Pacote: `build/schipmyserver_0.5.9_amd64.deb`. Cópia publicada em
a árvore privada de desenvolvimento.
SHA-256: `4916d5ecff2edd9603d914d9df6378fec3a3a64bb316ea46f0bee50881fbcffa`.
Arquitetura amd64, glibc >= 2.39. Verificações de arquitetura/dependências
executadas no empacotamento e preflight antes das instalações.

## Conteúdo e limites

Correções de aliases/atribuição do GLPI, precisão numérica, NULL, IN,
ordenação, agregações e escolha de índices, incluindo faixas fracionárias,
limites redundantes e BETWEEN concorrente. Evidências e medidas individuais
permanecem nos relatórios das auditorias.

Base audit50: groupstress 584/0, SQL 851/0, statements 44/0, PostgreSQL
333/0 e uma divergência declarada; sanitizadores sem diagnóstico e contratos
da árvore sem falhas. Matrizes diferenciais e GLPI detalhados em
`otimizacao-between-concorrente-2026-09-27.md`.

Não implica compatibilidade SQL integral. Permanecem limitações documentadas
de agregações DISTINCT, estimativa amostral, index merge e interseção geral
de faixas.

## Procedimento de implantação

Servidores atualizados sequencialmente, com preservação da configuração,
pacote anterior e arquivo tar dos arquivos exatos instalados. Backup frio
dos bancos, verificado por conteúdo de todos os arquivos regulares,
estrutura, tipos, permissões, proprietário/grupo e destinos de links.
FIFOs são preservados e conferidos como canais especiais, sem lê-los como
arquivos regulares. Em subspace, schipay, vaiterbolo e trader-schip foram
pausados junto ao servidor SQL e retomados após a atualização.

A tentativa inicial 0.5.8 em subspace parou antes da instalação porque
`diff` não compara FIFOs. Serviços foram retomados e o verificador foi
corrigido. Observium recebeu 0.5.8 temporariamente antes da correção de
numeração para 0.5.9; evidências dessa etapa em `release-0.5.8/`.

Validação posterior: inventário de bancos/tabelas, CHECK TABLE em todas as
tabelas persistentes e seis testes SQL em banco temporário removido ao final,
incluindo precisão, NULL, JOIN e rollback. Scripts/evidências sem credenciais
em `release-0.5.9/`.

## Resultado final

| Servidor | Versão final | Bancos / tabelas verificados | Testes SQL | Serviço |
|---|---|---|---|---|
| observium | 0.5.9 | 1 / 132 | 6 aprovados | ativo, NRestarts=0 |
| subspace | 0.5.9 | 24 / 1.524 | 6 aprovados | ativo, NRestarts=0 |

CHECK TABLE sem falhas nos dois servidores; configuração preservada.
Portas 3316, 5416 e 1416 em escuta em ambos. Os três serviços auxiliares
de subspace foram confirmados ativos após a atualização.

Backups finais:

- observium: `/var/backups/schipmyserver/release-0.5.9-20260927-111400`;
  765 arquivos regulares e 6 diretórios verificados; rollback imediato 0.5.8.
  O backup original de 0.5.7 permanece em
  `/var/backups/schipmyserver/release-0.5.8-20260927-111047`.
- subspace: `/var/backups/schipmyserver/release-0.5.9-20260927-111445`;
  14.219 arquivos regulares, 77 diretórios e 1 FIFO verificados;
  rollback 0.5.7.

Cada diretório contém os dados, a configuração, o pacote de rollback e o
tar dos arquivos da instalação anterior. Não restaurar bancos sobre um
serviço em execução; uma reversão deve considerar escritas posteriores ao
backup. O laboratório GLPI 10.100.2.53 continua na audit50; esta solicitação
atualizou os dois servidores nomeados pelo usuário.
