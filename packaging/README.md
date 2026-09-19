<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Empacotamento Debian

`make deb DEB_VERSION=0.1.8` gera `build/schipmyserver_0.1.8_<arch>.deb`.

O pacote instala:

- `/usr/sbin/schipmyserverd`;
- `/usr/bin/schipmycli`, symlink para o mesmo binário em modo SQL/JSON local;
- bibliotecas Schip privadas em `/usr/lib/schipmyserver`;
- configuração em `/etc/schipmyserverd.conf`;
- serviço `schipmyserverd.service` habilitado para systemd;
- dados em `/var/lib/schipmyserver`, pertencentes ao usuário do serviço.

A porta padrão do pacote é 3316. Após editar a configuração, execute
`systemctl restart schipmyserverd`.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

