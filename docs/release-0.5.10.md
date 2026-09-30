> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# SchipMyServer 0.5.10

Release de 27/09/2026, gerada e instalada em **observium e subspace** por
solicitação do usuário. `make deb` passa a gerar 0.5.10 por padrão.

Pacote: `build/schipmyserver_0.5.10_amd64.deb`; cópia também publicada em
a árvore privada de desenvolvimento.
SHA-256: `d654607af6b5dbd3315e95d357a0bc1b6a1cbd528a0440f0924ea19b0bebc8d6`.

## Conteúdo

Binários, bibliotecas e demais arquivos de `usr/` idênticos aos do pacote
experimental 0.5.9-3~perf10. Não foram introduzidas mudanças de engine durante
o fechamento da release. Os banners de compatibilidade dos protocolos são
independentes da versão Debian.

- Revisões 0.5.9-1/-2: heap limitado para JOIN/ORDER BY/LIMIT e retirada de
  aviso desnecessário de slots apagados.
- JOIN ordenado elegível dirigido pelo índice, incluindo inteiros anuláveis
  em índices não únicos, respeitando NULL, direção e LIMIT/OFFSET.
- Pool limitado de cursores independentes de aliases; restauração dos
  vínculos de self-join e ampliação segura do cache textual de planos.
- Chave inteira direta para GROUP BY, evitando formatação textual por linha.

Sem alteração de ABI pública nem de formato persistente nesta etapa.
Validação do conteúdo experimental: 1.324 verificações regulares e 644 com
sanitizers, além de matrizes de CPU e bateria clássica contra MariaDB e PG.
O objetivo de 2× em todos os casos **não foi atingido**. Resultados, método
e limitações: [parecer de desempenho](performance-2x-2026-09-27.md).

## Implantação e verificação

Compilação e empacotamento locais; somente pacotes e scripts de implantação/
verificação foram enviados. Nenhum fonte das engines foi enviado aos hosts.
Instalação sequencial, observium primeiro, seguida de subspace.

| Host | Versão anterior | Atual | Bancos | CHECK TABLE | Testes SQL |
|---|---|---|---:|---:|---:|
| observium | 0.5.9 | 0.5.10 | 1 | 132 OK | 9 OK |
| subspace | 0.5.9-2 | 0.5.10 | 24 | 1.524 OK | 9 OK |

Nomes e quantidades de tabelas iguais antes/depois. Testes SQL pela porta
MySQL/socket abrangem faixas fracionárias, NULL, cache, JOIN, ordenação,
agrupamento e rollback, em banco temporário removido ao terminar.
Serviços ativos, NRestarts=0; portas 3316/5416/1416 em escuta. Hash do
executável carregado igual ao local:
`80dd3f1fd5f2108dfb874a34184edae864aa6c90c37d11a9a096ab19deefeed4`.

Configurações preservadas byte a byte. No subspace, schipay, vaiterbolo e
trader-schip foram parados para a cópia fria e retomados após a instalação.
Não houve alteração das bibliotecas globais usadas pelos aplicativos nativos.
O laboratório GLPI não fazia parte dos dois destinos desta implantação.

## Backups e reversão

- Observium: `/var/backups/schipmyserver/release-0.5.10-20260927-164939`;
  pacote de reversão 0.5.9.
- Subspace: `/var/backups/schipmyserver/release-0.5.10-20260927-165009`;
  pacote de reversão 0.5.9-2.

Cada backup contém dados frios comparados com a origem, configuração,
pacote anterior e tar dos arquivos instalados. O verificador compara bytes
de arquivos regulares e metadados/tipos, sem tentar ler o FIFO do trader.
Backups anteriores foram preservados. Nenhuma reversão foi necessária.

## Pendência conhecida

Permanece o defeito preexistente no preparo automático `-c` dos clientes de
benchmark que declara `recid`: CREATE MySQL recusado e encerramento do daemon
na sequência PG. Reproduzido também em 0.5.9-2; não corrigido nesta release.
A reprodução e a exclusão desses resultados inválidos estão no parecer.

Scripts, logs de build/instalação/estado, inventários antes/depois e SHA-256:
evidências da release (referência interna). Nenhum commit/push foi feito.
