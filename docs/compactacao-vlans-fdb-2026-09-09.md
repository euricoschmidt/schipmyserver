> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Compactação de observium.vlans_fdb — 2026-09-09

Aplicada em `root@observium`, com schipmyserver 0.3.87. Após a correção do
planejador, o coletor havia eliminado milhões de registros antigos, mas os
arquivos da tabela e dos índices ainda conservavam espaço livre interno.

| Verificação | Resultado |
|---|---:|
| Registros antes/depois, durante a manutenção | 4.052 / 4.052 |
| Soma dos tamanhos dos arquivos antes | 597.834.369 bytes (570,14 MiB) |
| Soma dos tamanhos dos arquivos depois | 26.304.655 bytes (25,09 MiB) |
| Redução dos arquivos ativos | 571.529.714 bytes (95,60%) |
| Pausa final, incluindo preparação dos serviços | 16,78 segundos |
| CHECK TABLE, antes de publicar e após iniciar produção | OK |

Todas as colunas de todas as linhas foram comparadas, ordenadas por `fdb_id`,
preservando NULL e texto vazio. O SHA-256 da representação JSON antes/depois
foi `454abe6de6179c9cc2434434e14ab92edd760346d79bf6e67c3497e560e9b118`.
`SHOW CREATE TABLE` permaneceu idêntico. O arquivo de sequência foi preservado
byte a byte (`3964f30100000000`), inclusive o contador acima dos IDs atuais.
As consultas de referências externas e gatilhos não retornaram entradas.

## Procedimento aplicado

1. Ensaio sobre cópia física consistente, obtida com o servidor parado
   (pausa inicial de 4,96 segundos). Produção retomada durante o ensaio.
2. Daemon isolado em namespace de rede, acessível por socket Unix privado.
   Exportação de todas as linhas, TRUNCATE na cópia e reinserção dos mesmos
   valores, sem DROP/CREATE de tabela. Comparação integral dos registros.
3. Daemon isolado encerrado; `dbschip-admin -t vlans_fdb -o index` e `-o trim`.
   Sequência original restaurada; reabertura, comparação integral e CHECK TABLE.
4. Para aplicação, parada de cron, nginx, php8.4-fpm e schipmyserverd; cópia
   física nova e repetição do procedimento. A cópia do ensaio não foi publicada,
   pois o coletor continuou alterando dados durante o teste.
5. Preservação integral do diretório original, publicação da cópia validada,
   restauração do proprietário e reinício. COUNT, CHECK TABLE e SELECT 1
   confirmados antes de retomar os demais serviços. Todos retornaram ativos.

O procedimento foi executado por unidade transitória systemd, com restauração
dos serviços em `finally` e retorno ao diretório original em caso de falha
após a troca. A unidade terminou com status 0/SUCCESS.

## Backup e limites

**Backup físico consistente do banco inteiro**, no próprio Observium:
`/root/fdb-compact-20260909/original`. Ele é anterior à compactação e permanece
guardado. Portanto, a redução acima é dos arquivos ativos: o backup ainda
consome espaço no disco. Restaurá-lo depois da retomada descartaria as novas
gravações; qualquer recuperação exige manutenção e avaliação dessas diferenças.

Logs, JSON de verificação, exportações privadas e cópia do ensaio estão em
`/root/fdb-compact-20260909/` (diretório restrito ao root). Scripts utilizados:
`/var/tmp/fdb-snapshot.py`, `/var/tmp/fdb-rebuild.py`, `/var/tmp/fdb-apply.py`.
São scripts específicos desta manutenção, não uma rotina genérica para outras
tabelas. Exportações de dados não foram incorporadas ao repositório.

A compactação utilizou os mecanismos existentes da biblioteca; ainda pode
haver espaço interno reutilizável nos 25,09 MiB restantes. Não foi feita uma
reescrita manual do formato binário, nem alterado o código do servidor.
`trim` sozinho corta apenas espaço livre no final: no ensaio, a maior redução
veio da reconstrução dos registros e índices. Crescimento posterior devido
à coleta normal continua possível.

Relacionado: [correção do planejador IN](correcao-in-grande-2026-09-09.md).

## Reconferência após relato de tamanho inalterado

Às 10:58 BRT, os arquivos ativos continuavam em aproximadamente 25,09 MiB
(`du` arredonda para 26M); o banco ativo inteiro ocupava 150M. O diretório da
manutenção ocupava 845M: backup original 695M e cópia do ensaio 150M, além
dos pequenos logs. Esses diretórios não foram removidos.

Foi identificada uma divergência adicional de metadados: `COUNT(*)` retornou
4.052 registros, mas `information_schema.TABLES.TABLE_ROWS` informou 144.210.
Em `src/mymeta.c`, `My_is_tables` usa diretamente `f->h->count`, incluindo
posições físicas que podem estar livres. Portanto, esse campo não comprova
o número de registros vivos. DATA_LENGTH + INDEX_LENGTH já informava cerca
de 25,09 MiB. A origem do valor visto pelo usuário ainda depende de identificar
a tela ou o comando utilizado; nenhuma nova alteração em produção foi feita
nesta reconferência.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

