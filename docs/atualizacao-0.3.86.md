<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Atualização 0.3.86 — 2026-09-08

As tentativas com `schipmyserver-queue-bench_0.3.85+queue3_amd64.deb`
instalavam somente o servidor isolado em `/opt`. O pacote normal é
`schipmyserver_0.3.86_amd64.deb`; ele atualiza o serviço de produção e inclui
as otimizações de conexões e as correções de exportação PostgreSQL.

| Host | Pacote instalado | PID verificado | Serviço | MySQL SELECT 1 |
|---|---|---:|---|---|
| subspace | schipmyserver 0.3.86 | 597183 | ativo | passou |
| observium | schipmyserver 0.3.86 | 1597381 | ativo | passou |

O hash do executável em execução (`/proc/PID/exe`) coincide com o instalado
nos dois hosts:
`5ea0756b0b14d81234249f2acfbebb1d85bdec58bf3b9d8d25dc0f8d3c6f1aa3`.
O teste PostgreSQL no banco `zabbix` do subspace também passou. No observium,
a tentativa PostgreSQL como root foi recusada pela autenticação; esse acesso
não foi validado nem teve suas credenciais alteradas.

As configurações foram preservadas byte a byte. `dpkg -V` apontou somente
essa diferença esperada em relação ao arquivo padrão novo; nenhum executável
ou biblioteca divergiu do pacote. Os diretórios de backup, acessíveis somente
a root, guardam os arquivos anteriores do pacote e a configuração:

- subspace: `/root/schipmyserver-before-0.3.86.O9nipm`;
- observium: `/root/schipmyserver-before-0.3.86.z7P4Eu`.

O arquivo correto está em `/tmp/schipmyserver_0.3.86_amd64.deb` nos dois hosts
e em `build/schipmyserver_0.3.86_amd64.deb` no projeto.
Antes da instalação, a regressão de conexões/TLS/respostas de 64 MiB passou
com o executável e as bibliotecas exatos desse pacote.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

