> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.
Documentacao proprietaria e confidencial. -->

# Fleet: compatibilidade ampliada, 0.5.17

Estado: implantado em 18/10/2026, primeiro no schip e depois no subspace.
Fleet ativo nos 24 bancos, com 1.529 tabelas em cada replica. A origem foi uma
copia fria do subspace, conferida integralmente por SHA-256 nas duas replicas
do schip antes da abertura das gravacoes. As opcoes experimentais continuam
desligadas e `SCHIPMY_SYNC_ON_COMMIT=1` liga a durabilidade normal.

| No | Host | Raiz | Rede Fleet |
|---|---|---|---|
| 0 | subspace | `/var/lib/schipmyserver` | `10.16.0.36:11640` |
| 1 | schip | `/var/lib/schipmyserver` | `10.16.0.35:11641` |
| 2 | schip | `/var/lib/schipmyserver-fleet2` | `10.16.0.35:11642` |

O Zabbix permanece no subspace, na porta PostgreSQL 5416. As portas originais
dos dois servidores foram preservadas. A segunda instancia do schip e
`schipmyserver-fleet2.service`, habilitada no boot, com portas SQL locais
3317/5417/1417. TLS usa certificados fixados por hash e identidade comum da
semente; as chaves da CA ficam fora do runtime, em backup privado no subspace.
Os certificados de membro emitidos nesta implantacao valem 365 dias.

Tabelas sem chave unica passam a replicar por preimagem completa, incluindo
texto variavel e duplicatas. `SCHIPMY_FLEET_IDENTIDADE=recid` preserva recids
e os deltas exatos das listas Pt/Lt e FK, incluindo ordem e campos matriciais.
As cascatas executam na origem; o receptor aplica os efeitos uma vez com undo
e redo normais. Raw/Binary continuam recusados.

Validacao da implantacao: nove suites do pacote exato em cada host; 851
verificacoes SQL e 43 transacionais locais sem falhas; 19 casos de transacao
Fleet; `CHECK TABLE` nas 1.529 tabelas de cada membro. Escritas SQL partiram
dos tres membros, incluindo heap, duplicatas, texto longo e FK em cascata.
Um C legado executado como schipay confirmou uma reescrita da mesma imagem
no banco real, sem alterar programas existentes. O reinicio limpo da replica 2
preservou os dados. Uma amostra nova do Zabbix, apos retomar o servico, foi
encontrada com os mesmos valores nas duas replicas do schip. A queda abrupta
do lider e recuperacao por copia foram testadas em cluster isolado de tres nos.

Backups frios da ativacao, conferidos antes da semente:

- subspace: `/var/backups/schip-release/fleet-activation-20261018T210601Z`;
- schip: `/var/backups/schip-release/fleet-activation-20261018T210429Z`.

Pacotes de rollback 0.5.16 e recibos ficam no kit privado
`/opt/schip-release/0.5.17-functional-20261018` de cada host. Depois da retomada
das aplicacoes, nao restaure esses snapshots sobre novas gravacoes: pare os
escritores e preserve primeiro uma copia atual do subspace. A recuperacao
apos perda abrupta de ambas as replicas do schip exige intervencao assistida;
um unico sobrevivente nao forma a maioria necessaria para doar por SST.

O modo exige uma copia fria comum e `fleet.identidade`, regular, sem escrita
de grupo/outros: 44 bytes little-endian (`8s,I,32s`), magia `FLTREC1\0`, numero
de membros e UUID hexadecimal de 32 caracteres. Nunca gere marcas iguais
sobre bancos diferentes. Os membros compartilham UUID e numero; TLS recusa
outra semente antes do consenso. Uma raiz marcada recusa modo logico.
`SHOW STATUS LIKE 'fleet%'` expoe `fleet_identidade`.

O protocolo local passou a versao 3: servidor e libschip devem ser atualizados
juntos. A ABI publica permanece 3. `Tdb_open` associa consumidores C dinamicos
automaticamente. Para outro usuario, configure `SCHIPMY_FLEET_LOCAL_UIDS`
(UIDs numericos separados por virgula), associe o consumidor ao grupo SQL e
garanta escrita desse grupo nos dados, indices e arquivos de coordenacao.
Use `UMask=0002` nos escritores. A lista nao concede acesso aos arquivos.
O agente aceita sempre o proprio UID e root; sem lista, o endpoint e privado.
Programas estaticos precisam ser recompilados. Escritas diretas por mmap ou
Tflat que contornam as transacoes Tdb nao sao abrangidas.

Tres replicas exigem duas para gravar e permitem retorno automatico por copia
apos a queda de uma. Duas replicas exigem ambas; apos queda abrupta precisam
de recuperacao assistida. Tres replicas em dois hosts toleram uma replica,
mas nao a perda do host que hospeda duas.

Auditoria em copia isolada: 1.529 tabelas, nenhuma recusada; antes eram 27 sem
chave e 19 com Pt/Lt. Os testes incluem C legado, SQL, matrizes, duplicatas,
NULL/UNIQUE, cascatas, troca de chaves, rollback tardio, TLS da semente e
permissoes entre usuarios. Isso nao substitui homologacao das aplicacoes.

O nucleo preserva indices existentes se a abertura falhar por falta de
descritores, memoria, espaco ou permissao; nao tenta reconstrui-los nesses
casos. `make indexfdcheck` injeta EMFILE e confere hashes e leitura posterior.
