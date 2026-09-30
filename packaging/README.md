<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Empacotamento Debian

`make deb`, na pasta `schipmyserver`, gera
`../build/debs/schipmyserver_<versão>_<arch>.deb` e os pacotes das bibliotecas.
A versão e o ABI vêm de `../../packaging/packages.json`. O `make` na raiz
atualiza o kit público, com o conjunto completo de dependências.

Na pasta `schipmyserver`, instale usando:

```sh
./install.sh
make examples
make check
# Instruções completas em INSTALL.md.
```

Se o instalador listar processos usando os mesmos bancos, pare os serviços
correspondentes e `schipmyserverd`, faça backup dos bancos parados e repita a
instalação. Após sucesso, inicie o servidor e os serviços anteriormente ativos.
Isso permite que todos carreguem a mesma biblioteca atualizada. Não contorne a
proteção com `SCHIPMY_ALLOW_SHARED_ENGINE=1`. O sufixo `(deleted)` indica um
executável substituído ainda em execução; não é outro PID.

No kit público, o comando é `./install.sh`. As bibliotecas
são instaladas pelos próprios pacotes em `/usr/lib/schip`; headers e arquivos
estáticos pertencem aos pacotes `-dev`, com headers em `/usr/include/schip`.

## Histórico de versões anteriores

A versão 0.3.89 reúne o trabalho de compatibilidade SQL, identificadores e
TIME validado até compat.24. O pacote foi gerado para entrega; não significa
homologação completa do GLPI nem conversão automática dos bancos legados.
Consulte o [registro 0.3.89](../docs/atualizacao-0.3.89.md).

Esse é o pacote normal que atualiza `schipmyserverd.service`. Os pacotes
`schipmyserver-queue-bench_*`, `schipmyserver-pgdump-bench_*` e `schipmyserver-in-bench_*` são apenas de
validação: instalam em `/opt` e não atualizam o serviço de produção.

A versão 0.3.88 inclui o crescimento sob demanda com orçamento de memória
e foi instalada no subspace e observium em 2026-09-09, preservando as
configurações. Consulte o [registro da atualização](../docs/atualizacao-0.3.88.md).

A versão 0.3.87 corrige o planejador para IN grande e foi instalada no
observium em 2026-09-09. O artefato dessa compilação está em `build-infix/`;
veja a [validação e implantação](../docs/correcao-in-grande-2026-09-09.md).

A versão 0.3.86 reúne as otimizações de conexões e as correções de `pg_dump`.
Foi instalada no subspace e observium em 2026-09-08, preservando exatamente
as configurações anteriores. Consulte o [registro da atualização](../docs/atualizacao-0.3.86.md).

A versão 0.3.81 foi instalada e verificada em produção no subspace e observium
em 2026-09-06, preservando o arquivo de configuração. As otimizações de memória,
desduplicação de código e compatibilidade SQL foram validadas.
Resultados e limites: [auditoria compat15](../docs/references/7585e95a-compat_audit.md).

## Conteúdo instalado atualmente

O pacote instala:

- `/usr/sbin/schipmyserverd`;
- `/usr/bin/schipmycli`, symlink para o mesmo binário em modo SQL/JSON local;
- `/usr/bin/schipmyimport`, para importar um dump MySQL em um banco SchipDB novo;
- dependências dos pacotes de bibliotecas compartilhadas em `/usr/lib/schip`;
- configuração em `/etc/schipmyserverd.conf`;
- serviço `schipmyserverd.service` habilitado para systemd;
- dados em `/var/lib/schipmyserver`, pertencentes ao usuário do serviço.

A porta padrão do pacote é 3316. Após editar a configuração, execute
`systemctl restart schipmyserverd`.

Para importar um dump, pare o serviço e use o mesmo diretório de dados do
pacote. Execute o importador como `schipmyserver`: importar como `root` deixa
os arquivos sem permissão de escrita para o serviço e impede operações como
`DROP DATABASE`. O importador recusa sobrescrever um banco existente:

```bash
sudo systemctl stop schipmyserverd
sudo -u schipmyserver schipmyimport -r /var/lib/schipmyserver \
  /srv/backups/zabbix.dump zbx
sudo systemctl start schipmyserverd
```

As páginas `man schipmyimport`, `man schipmycli` e `man schipmyserverd`
documentam as opções e exemplos.

O importador aceita os comentários executáveis que `mariadb-dump` usa para
envolver triggers e restaura essas triggers no banco SchipDB.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*
