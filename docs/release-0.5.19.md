> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# 0.5.19 — dependência causal do Fleet e módulo local v4

Implantada em 19/10/2026, primeiro no schip e depois no subspace, com backups
frios verificados. COMMIT, rollback e replicação passaram nos três membros;
o usuário confirmou navegação normal no Zabbix. Os 200 segundos iniciais de
coleta não registraram erros de banco nem consultas lentas. A lentidão de
retenção observada na versão anterior à troca permanece sem causa definitiva.
Detalhes e limites: [relatório da implantação](implantacao-0.5.19-20261019.md).

O agente publica o marco de cada aceite local antes da resposta. Novas transações
aguardam a posição aplicada alcançar esse marco sem tomar as travas necessárias
ao aplicador. Isso evita uma recusa de COMMIT causada por uma dependência anterior
ao próprio commit local já observado. DDL em outro banco ampliava essa janela.
Certificação, durabilidade e recusa dos conflitos reais continuam exigidas.

O protocolo local passa a v4: servidor, `libschipfleet.a`, módulo automático
`libschipfleet_auto.so` e hospedeiro `schipfleetd` são entregues correspondentes.
O pacote do servidor exige libschip 0.5.19; a biblioteca recusa servidor anterior.
A negociação local recusa versões incompatíveis antes de mapear memória.
Programas C usuais continuam sem mudança de fonte e carregam o módulo atualizado
após reinício coordenado. Clientes com Fleet estático precisam ser religados.

O núcleo `libschip.so`, bibliotecas base/tree, importador e arquivos da engine
no SDK foram preservados da versão oficial anterior. O SDK novo substitui somente
o arquivo estático do Fleet e seu header, além dos metadados de versão. Não se
incorporam as mudanças de importação em lote ainda sob qualificação separada.

Os sete pacotes passaram na conferência de sobreposição e dependências ELF.
O binário exato em estágio passou no gate com 14 verificações, incluindo escrita
MySQL/PG em quatro bancos, DDL concorrente em bancos separados, dados e rollback
nas três réplicas, conflito real e clientes C pelo módulo automático do SDK.
O hospedeiro `schipfleetd` reconstruído também foi testado isoladamente.

Na implantação, Fleet e `SCHIPMY_SYNC_ON_COMMIT=1` permanecem ativos;
`SCHIPMY_GROUP_COMMIT=off` e as 13 variáveis experimentais permanecem ausentes.
Os backups incluem dados frios verificados, binário anterior, bibliotecas,
configurações, unidades systemd e inventário dos pacotes.

Kit: `build/releases/0.5.19-functional-20261019/`.
Diagnóstico e controles negativos: [correção causal](fleet-causal-commit-20261019.md).
