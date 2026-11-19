> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Schipmyserver 0.5.24

Servidor, libschip e SDK: `0.5.24+schip1`. ABI pública 3 e mapas de travas
v2 preservados. Pacotes validados e implantados no schip e no subspace, com backup frio,
+configuração preservada, replicação e Zabbix conferidos. Os pacotes desta
+publicação são idênticos aos implantados.

## Colunas calculadas

Suporte a `GENERATED ALWAYS AS`, `VIRTUAL`, `STORED` e `PERSISTENT`, incluindo
CREATE/ALTER, renomeação de dependências, índices, metadados e restauração
de dumps. SQL e programas C recalculam os valores nas escritas. Gatilhos,
rollback, savepoints, redo e Fleet conservam os valores e índices.
O schema original de `stp_bridge` do Observium participa da regressão.

As expressões são determinísticas e locais à linha. Valores virtuais são
calculados nas leituras e nas chaves, sem cauda `.var` persistente. O catálogo
versionado `.generated` deve acompanhar o restante do banco em backups e
cópias. Consulte [a documentação do recurso](colunas-calculadas.md).

## CHECK TABLE e recuperação

Corrigidos os timeouts 1205 após queda durante as fases `swap` e `catalog`
da reconstrução. A consulta de transações ativas recolhe os donos mortos
sob o mutex do gerenciador, sem retirar reservas de processos vivos ou
suspensos. O caminho sem transações continua com a leitura atômica.
A auditoria de índices calcula os valores virtuais antes de conferir as
chaves. Consulte [o diagnóstico e as regressões](check-table-recuperacao.md).

## Atualização

Use o [guia de atualização com backup frio](atualizacao-0.5.24.md).
Atualize servidor, biblioteca e SDK da mesma coorte. Os executáveis estáticos
que acessarem tabelas calculadas precisam incorporar o avaliador novo.
Atualize todos os membros Fleet antes de introduzir essas tabelas.

Durabilidade permanece ativa no procedimento de validação. Group commit e
as 13 opções experimentais permanecem desligados na configuração distribuída.
A atualização preserva a configuração do administrador; não habilita Fleet
automaticamente nem troca bancos, portas ou credenciais.

As otimizações em desenvolvimento de importação em lote, sincronização de
sequências e alocação Fleet pela free-list não integram esta coorte.
