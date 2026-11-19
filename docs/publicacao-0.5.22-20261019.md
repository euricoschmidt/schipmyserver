# Publicacao oficial da 0.5.22

Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.

Publicada em 19/10/2026, horario de Sao Paulo, no repositorio APT oficial
`https://deb.schip.com.br`, Debian 13/trixie amd64.
Servidor, runtime libschip e SDK:
`0.5.22+schip1.r20261020004901`. O sufixo de revisao usa UTC.

Snapshot: `20261020004901-0522`. Os outros 19 pacotes do catalogo conservaram
suas versoes. As bibliotecas base/tree e seus SDKs acompanham as versoes
oficiais qualificadas `0.5.15+schip1.r20261018000000` e
`1.0.0+schip1.r20261018000100`. O servidor depende da revisao exata da
libschip; a ABI publica permanece 3 e o protocolo Fleet permanece 4.

Os binarios e arquivos de desenvolvimento publicados sao identicos aos da
entrega qualificada e implantada no schip/subspace. Somente metadados de
versao/dependencia dos tres pacotes 0.5.22 receberam a revisao APT. Guardas
de instalacao, scripts e defaults experimentais foram preservados.

Guia publico:
[Backup frio e migracao offline](https://deb.schip.com.br/schipmyserver/0.5.22/UPGRADE.md).
Ele cobre inventario, consumidores C dinamicos/estaticos, raizes adicionais,
quorum, bloqueio de partidas, backup frio conferido, retirada dos mapas v1,
instalacao coerente, retorno e rollback. A ferramenta tambem acompanha o
runtime e esta disponivel junto ao guia; o procedimento extrai a ferramenta
do pacote baixado pelo APT, antes de instalar o motor novo.

Os guias APT/README e a pagina inicial destacam essa atualizacao obrigatoria.
Os links foram registrados na configuracao do publicador para permanecerem
nas proximas publicacoes.

Validacao da publicacao:

- 12 testes da infraestrutura APT/servicos passaram.
- Teste da ferramenta offline passou, incluindo consumidores ativos,
  formatos desconhecidos, backup verificado e preservacao de mapas v2/dados.
- Assinatura conferida com a mesma chave oficial:
  `E5D6D296F1DC1DC41FC854060BD84F82256E033E`.
- Resolucao APT de instalacao nova, SDK e aplicativos preservados passou
  com estado isolado, sem instalar pacotes no host de trabalho/producao.
- Downloads HTTPS dos sete pacotes, indice e guia/ferramenta conferidos por
  SHA256 contra o snapshot assinado/preparado. Versoes remotas conferidas.

Evidencias em `build/releases/0.5.22-functional-20261019/`:
`publication.json`, `publication-apt-check.json` e
`publication-https-check.json`. O bundle original e o manifesto de
qualificacao anteriores permanecem imutaveis; os recibos separados registram
a implantacao e a publicacao posteriores.

Esta operacao publicou arquivos e ativou o snapshot HTTP; nao instalou
pacotes nem reiniciou os bancos de producao. A qualificacao de 24 horas
continua sem aprovacao, conforme o guia da entrega.
