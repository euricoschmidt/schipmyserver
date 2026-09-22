<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Tentativa de atualização 0.3.89 — catálogo legado

**Resolvido em 2026-09-10 (mesmo dia, sessão seguinte):** os 8 passos abaixo
foram executados em `root@subspace` (23 diretórios, 17 bancos registrados
convertidos + 3 snapshots `schipay.pre-*` copiados verbatim, nunca foram
bancos conectáveis) e em `root@observium` — produção — (banco `observium`,
132 tabelas). Ambos os hosts rodam 0.3.89. `schipay` e os 3 snapshots
tinham contador `users` não zerado no catálogo (achado novo: cópias feitas
a quente deixam esse campo sujo mesmo com o arquivo íntegro); resolvido
abrindo a base uma vez no binário antigo antes de converter — o próprio
motor zera o contador ao abrir. Bancos nunca registrados como conectáveis
(os 3 snapshots) não passam por essa recuperação porque o motor nunca os
abre; foram copiados sem converter, sem risco, pois nunca são endereçados
por SQL. Validação em portas isoladas (23316/25416) bateu exatamente com a
contagem em produção antes do corte: subspace (zabbix hosts=412,
zabbix_pg hosts=424, schipay.conta=51) e observium (devices=38, ports=1876,
132 tabelas). Diretórios originais preservados como
`/var/lib/schipmyserver.v1-<versão>-20260910` nos dois hosts para rollback.
Backup do binário anterior em `/root/schipmyserver-<versão>-backup-20260910.tar.gz`.
A barreira de instalação da seção abaixo ("Correção de distribuição
pendente") continua pendente — ver `/home/eurico/projetos/c/memory.md`.

---

Em 2026-09-10, o usuário relatou `keylen not math: 110` e
`No access to: zabbix_pg/sets/table` após instalar 0.3.89 no subspace.

Diagnóstico por leitura dos arquivos: `/var/lib/schipmyserver/zabbix_pg/sets`
tem registros table=110, field=121, index=60 bytes. A ampliação dos nomes
para 64 bytes requer table=143, field=154, index=93. O erro é incompatibilidade
de formato, não prova de corrupção. Reinstalar 0.3.89 sem conversão repetirá o erro.

Na inspeção posterior, `schipmyserverd` estava ativo e `dpkg-query` informou
0.3.87. Nenhum serviço foi interrompido e nenhum dataset alterado pelo agente.
Essa observação substitui a informação anterior de produção em 0.3.88.

A varredura dos catálogos encontrou 21 diretórios de banco com table=110,
incluindo bancos de aplicações, testes e backups históricos. É necessário
separar os bancos ativos dos arquivos históricos antes da migração.

## Procedimento necessário

1. Definir janela de parada, bancos ativos, versão anterior e espaço para cópias.
2. Parar o serviço e confirmar que não restam processos acessando os datasets.
3. Preservar configurações, pacote anterior e datasets originais. O conversor
   recusa arquivos abertos ou com estado não limpo; não apagar flags para contorná-lo.
4. Executar `scripts/schip-catalog64.py ORIGEM DESTINO_NOVO` em cada banco ativo.
   O conversor copia os arquivos, verifica hashes, amplia os três catálogos,
   trata metadados de autoincremento e gera `sets/catalog64.json`.
   Não usar mapeamento de nomes sem esquema original confiável.
5. Ajustar proprietário/permissões da cópia para o usuário do serviço; o conversor
   preserva conteúdo e metadados básicos, mas não garante a propriedade original
   quando executado por root.
6. Validar as cópias com a versão nova em raiz e portas isoladas: abertura,
   inventário/contagens, índices e consultas representativas das aplicações.
7. Somente após validação, trocar os diretórios ativos e instalar/iniciar a nova
   versão. Manter originais fora da raiz ativa para rollback coordenado com o binário.
8. Confirmar aplicações e logs. Não aplicar binário antigo aos catálogos convertidos.

O conversor de catálogo não recupera nomes previamente truncados nem converte
automaticamente campos TIME que eram armazenados como inteiros.

## Correção de distribuição — FEITA em 0.3.90 (2026-09-10)

`packaging/debian/preinst` (novo) lê o `sets/table` de cada banco em
`SCHIP_DBROOT` (config ou `/var/lib/schipmyserver`) antes do `dpkg` trocar
qualquer binário: se achar o registro legado de 110 bytes, recusa a
instalação (`exit 1`) com o caminho de cada banco afetado e a orientação de
migração, em vez de deixar o erro estourar em runtime. `SCHIP_DBROOT` sai do
mesmo `/etc/schipmyserverd.conf` que o serviço usa. Escape hatch
`SCHIPMY_ALLOW_LEGACY_CATALOG=1` para quando o catálogo já foi migrado por
outro caminho ou em caso de falso positivo. Testado com 5 cenários (catálogo
legado bloqueia, catálogo já convertido passa, dbroot vazio passa, instalação
nova passa, variável de escape passa) — ver commit que introduz o arquivo.
Publicado como `public/schipmyserver/schipmyserver_0.3.90_amd64.deb`; a
0.3.89 já entregue e instalada em subspace/observium não foi tocada.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

