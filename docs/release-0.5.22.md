> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# 0.5.22 — concorrencia dos quatro sincronizadores de historico

Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.

Versao preparada para revisao, sem implantacao nem publicacao no repositorio
APT. Servidor, libschip e SDK: `0.5.22+schip1`. Bibliotecas base/tree e
importador permanecem os oficiais ja qualificados. As alteracoes de importacao
em lote ainda nao qualificadas ficam fora desta entrega.

## Correcao

Consultas por chaves unicas numericas completas, com igualdades e no maximo
um IN literal, verificam as reservas das chaves consultadas. Transacoes de
itens ou horas independentes deixam de esperar a tabela inteira. A prova
inclui chaves ausentes, excluidas e antigas/novas de UPDATE. Conflitos reais
continuam esperando ou retornando erro; planos nao cobertos conservam o
tratamento anterior. O estado de tentativa recusada e limpo ao iniciar uma
nova requisicao, sem limpar durante a repeticao do mesmo comando.

O mapa compartilhado passou de 65.536 para 1.048.576 posicoes, com elevacao
de travas a partir de 786.432. Cada item inserido pode reservar linha e chave;
os lotes dos quatro sincronizadores excediam o limite anterior, causando
elevacao para trava de tabela e deadlocks entre lotes independentes. O mapa
ocupa aproximadamente 16 MiB por banco aberto/instancia, compartilhado entre
seus processos, contra aproximadamente 1 MiB antes.

## Compatibilidade e atualizacao obrigatoriamente offline

A API C ganhou `Tdb_chave_alheia`; a ABI publica permanece 3. Os arquivos
persistentes de tabelas/indices nao precisam ser convertidos. O arquivo
efemero `sets/table.locks` passa ao formato interno 2. Nao misturar motores
antigos e novos usando a mesma raiz. O novo motor recusa mapas incompatíveis
sem os truncar ou reinicializar.

O pacote do servidor depende da mesma versao exata da libschip. O runtime
inclui o auto-modulo Fleet v4, qualificado com o novo motor. Seu protocolo
e codigo permanecem os oficiais anteriores; o conjunto precisa ser atualizado
e reiniciado de forma coordenada. Consumidores C dinamicos devem ser parados
e reiniciados. Consumidores que embutem libschip estaticamente precisam ser
recompilados/relinkados com o SDK novo antes de voltar a acessar essas raizes.

O preinst da libschip recusa consumidores ativos e mapas v1 encontrados nas
raizes gerenciadas: `/var/lib/schipmyserver*`, `SCHIP_DBROOT` nos arquivos
`/etc/schipmyserver*.conf` e raizes adicionais registradas, uma por linha,
em `/etc/schip/lock-map-roots`. Configuracoes fora desses locais exigem
inventario explicito. A verificacao nao identifica um executavel antigo
estaticamente ligado que esteja parado; impedir sua partida e responsabilidade
do procedimento de atualizacao. Nao ha bypass automatico desse requisito.

Procedimento a planejar na implantacao, ainda nao executado:

1. Inventariar todas as instancias SQL, agentes Fleet e consumidores C,
   incluindo aplicacoes com biblioteca estatica. Planejar a indisponibilidade
   e o quorum; duas replicas no mesmo host nao equivalem a hosts independentes.
2. Inibir partidas/reinicios automaticos e encerrar todos os consumidores de
   forma limpa. Preservar backup frio de todas as raizes e os pacotes antigos.
   O postinst do servidor chama systemctl diretamente: policy-rc.d sozinho
   nao e suficiente para impedir a partida; validar a inibicao nas unidades
   reais, incluindo unidades customizadas em /etc.
3. Extrair o runtime novo com `dpkg-deb -x` em um diretorio temporario, sem
   instala-lo. Usar seu `/usr/lib/schip/lock-map-upgrade.py` para inspecionar
   todas as raizes explicitamente. Sem `--apply` a ferramenta apenas planeja.
4. Com todas as partidas ainda inibidas, executar a retirada offline dos mapas
   v1, com backup fora das raizes e diretorio pai existente. Exemplo de
   argumentos: `--root /var/lib/schipmyserver --root /var/lib/schipmyserver-fleet2
   --backup /var/backups/schip/locks-0.5.22 --apply`. Informar as raizes reais,
   nao copiar o exemplo sem inventario. Os backups e seu manifesto sao
   sincronizados e verificados por SHA256 antes da retirada dos mapas.
5. Instalar servidor, runtime e SDK coerentes; relinkar os consumidores
   estaticos. Validar dependencias e configuracao antes de liberar partidas.
   Manter Fleet/durabilidade conforme o ambiente e experimentais desligados.
6. Reiniciar de forma coordenada e conferir escrita C/SQL, replicacao,
   retencao e Zabbix antes de encerrar a manutencao. Em rollback, parar todos
   novamente e restaurar o conjunto coerente de pacotes/mapas/backup; nunca
   colocar um motor antigo sobre um mapa v2 em uso.

A ferramenta recusa consumidores ativos, formatos desconhecidos, caminhos
simbolicos e backup dentro da raiz. Ela nao para servicos, nao instala
pacotes e nao impede por si so novos processos de partirem durante a
operacao. A inibicao administrativa e precondicao, inclusive durante sua
segunda verificacao de processos. Nenhum arquivo de dados e alterado por ela.

## Qualificacao e limites

As regressoes obrigatorias do binario empacotado incluem leituras por chave
composta em MySQL/PostgreSQL, chaves ausentes/excluidas/alteradas, conflitos
reais, quatro transacoes independentes com 90.000 insercoes duraveis, recusa
nao destrutiva de mapas antigos, isolamento entre bancos, repeticao de
leituras PostgreSQL, Fleet em varios dialetos, DDL/retencao e clientes C
nativos/automaticos com recuperacao apos queda.

As suites SQL/PostgreSQL e a ferramenta offline sao verificadas separadamente.
O manifesto da entrega e os logs contem os resultados da qualificacao e os
hashes dos pacotes. O servico mantem as 13 opcoes experimentais explicitamente
removidas do ambiente e group commit desligado na configuracao distribuida.

O ensaio de 24h permanece sem aprovacao. Os testes no host de producao foram
interrompidos pelas protecoes de I/O do Galera; o usuario decidiu adiar essa
fase e manter ZFS ate haver armazenamento independente. Esta versao funcional
nao certifica capacidade, conexoes ou todo o SQL/regras das empresas. Nenhum
servidor de producao foi atualizado nesta preparacao.
