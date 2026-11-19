> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# 0.5.20 — retenção sobre arquivos com lacunas

Implantada em 19/10/2026 primeiro no schip e depois no subspace, com backups.
A validação não foi aprovada: apareceram três erros PostgreSQL no ciclo de
retenção e erros de consulta de sessão no frontend. A correção do estado de
transação durante repetição de leitura foi qualificada e implantada no servidor
0.5.21; a libschip 0.5.20 foi preservada. Ver `release-0.5.21.md` e os recibos
em `build/releases/0.5.20-functional-20261019/deployment-20261019/`.

O núcleo libschip descarta recid inválido em Flat/Indexed antes de consultar a
lista de livres. Isso elimina a busca repetida por slots zerados fora da lista,
que tornava as leituras de retenção e outras varreduras quadráticas. Binary,
Blob e Raw mantêm suas verificações. ABI pública 3, formatos persistidos e
protocolo local Fleet v4 são preservados.

A biblioteca é ligada a partir dos objetos do SDK oficial anterior, substituindo
somente a definição de `Tkey_nextrec` pelo código revisado e seus auxiliares
privados inalterados. A definição antiga fica fraca, preservando as referências
internas do reindexador; a definição corrigida forte é combinada no mesmo objeto
do arquivo estático. O build confere os exports, preserva os demais objetos e testa
o resultado tanto estático quanto dinâmico, incluindo entrada indireta por outra
API do motor. Assim não se incorporam os trabalhos
de importação em lote em qualificação separada na árvore de desenvolvimento.

Servidor e libschip passam a `0.5.20+schip1`. O módulo automático, arquivo estático
Fleet, hospedeiro, bibliotecas base/tree, SQL e importador são os oficiais da
0.5.19, sem mudanças. SDK e runtime contêm a mesma correção da leitura. Programas
C existentes com biblioteca dinâmica recebem a correção após reinício;
executáveis com ligação estática precisam ser religados.

Validação exata dos pacotes: 15 verificações de release, 851 verificações SQL,
teste de lacunas por SDK estático e dinâmico, ausência de conflitos entre os sete
pacotes e dependências ELF resolvidas. Na cópia real, COUNT(*) levou 0,38s e a
retenção de history 0,75s, com contagem e mínimos conferidos por leitura
independente dos arquivos. A versão anterior excedia 20s no mesmo ensaio.

Implantação exige backups frios verificados, um membro por vez, Fleet e
durabilidade ativos, group commit desligado e experimentais ausentes. Além dos
commits/rollbacks replicados, o encerramento exige consultas de retenção nas
réplicas e pelo PostgreSQL do Zabbix, serviços ativos e janela real sem erros
de banco. Um ciclo do housekeeper será conferido com as regras atuais de retenção.

Kit: `build/releases/0.5.20-functional-20261019/`.
Diagnóstico: [retenção do histórico](retencao-history-20261019.md).
