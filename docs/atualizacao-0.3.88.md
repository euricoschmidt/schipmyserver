<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Atualização 0.3.88 — 2026-09-09

Pacote gerado após compilação limpa com `make clean` e `make -j4 deb`:
`build/schipmyserver_0.3.88_amd64.deb`. Cópia publicada no repositório local
`../public/schipmyserver/schipmyserver_0.3.88_amd64.deb`.

SHA-256:
`2e1ccfc0be80b5396ee694ff4cc9c9c284d03ab112a504407ab4a4a93414a5bf`

Esta versão incorpora as [estruturas dinâmicas com orçamento de memória](limites-dinamicos-2026-09-09.md).
O padrão de `SCHIP_MEMORY_LIMIT` é 64 MiB por orçamento controlado, não um
teto global de RAM do servidor.

## Instalação

O mesmo pacote foi instalado primeiro no subspace e depois no observium,
substituindo a versão 0.3.87. O serviço foi parado antes da substituição
dos binários/bibliotecas e reiniciado pelo instalador do pacote.

| Servidor | Versão instalada | Serviço | Verificação |
| --- | --- | --- | --- |
| subspace | 0.3.88 | active/running | Handshakes MySQL/PostgreSQL e `SELECT 1` autenticado via MySQL |
| observium | 0.3.88 | active/running | Handshakes MySQL/PostgreSQL e `SELECT 1` autenticado via MySQL |

O SHA-256 foi conferido nos dois destinos. `dpkg-query` confirmou
`install ok installed`; os serviços apresentaram `NRestarts=0` após a instalação.

`/etc/schipmyserverd.conf` foi preservado byte a byte, confirmado com `cmp`.
Backups da configuração, em diretórios acessíveis apenas ao root:

- subspace: `/var/backups/schipmyserver-0388.g88ddL/schipmyserverd.conf`.
- observium: `/var/backups/schipmyserver-0388.QjTb03/schipmyserverd.conf`.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

