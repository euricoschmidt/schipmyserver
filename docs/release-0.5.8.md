> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# SchipMyServer 0.5.8 — etapa intermediária substituída por 0.5.9

O usuário corrigiu a numeração durante a implantação: a versão final deve
ser 0.5.9. Observium recebeu e validou esta 0.5.8 temporariamente. Subspace
permaneceu em 0.5.7: diff recusou comparar um FIFO preservado no backup,
antes da instalação, e os serviços foram retomados. O procedimento 0.5.9
compara bytes dos arquivos regulares e tipos/metadados dos FIFOs.
Veja `release-0.5.9.md` para o resultado final. O registro abaixo preserva
a preparação e as evidências desta etapa intermediária.

Pacote intermediário gerado em 27/09/2026, consolidando as correções e otimizações
validadas até 0.5.8~glpiaudit50. O padrão de `make deb` foi corrigido para 0.5.9.
Os binários, bibliotecas e arquivos de configuração distribuídos são
idênticos aos da audit50; a versão do pacote Debian deixa de ser pré-release.
O banner de compatibilidade do protocolo MySQL permanece independente da
versão do pacote.

Pacote: `build/schipmyserver_0.5.8_amd64.deb`, também publicado em
a árvore privada de desenvolvimento.
SHA-256: `17694b06e511024406d4679d249ff7f4e926ea695f85c2067a968820143945ce`.
Arquitetura amd64; dependência glibc >= 2.39. Verificação de arquitetura e
dependências executada pelo empacotamento.

## Conteúdo e validação

Consolida correções de aliases/atribuição do GLPI, precisão e semântica
numérica, NULL, IN, ordenação, agregações e seleção de índices. As auditorias
individuais em docs preservam reproduções, limitações e medidas de CPU.
As últimas rodadas tratam limites fracionários, limites redundantes e
BETWEEN concorrente no mesmo índice.

A audit50 passou em groupstress 584/0, SQL 851/0, statements 44/0 e
PostgreSQL 333/0, mantendo uma divergência anteriormente declarada.
Sanitizadores sem diagnóstico e contratos da árvore sem falhas. Matrizes
diferenciais e validação GLPI constam de
`otimizacao-between-concorrente-2026-09-27.md` e suas evidências.

Release final não significa compatibilidade SQL integral: permanecem as
limitações documentadas, incluindo ausência de index merge/interseção geral
de faixas, limites da estimativa amostral e agregações DISTINCT ainda não
suportadas em alguns casos.

## Atualização dos servidores

Atualização autorizada de 0.5.7 para 0.5.8 em root@observium e root@subspace,
um servidor por vez. O procedimento preserva configuração, pacote 0.5.7,
arquivos exatos da instalação anterior e cópia fria dos bancos, comparada
arquivo a arquivo. Em subspace, schipay, vaiterbolo e trader-schip também
são pausados durante o backup por acessarem diretamente esses arquivos.

Verificação posterior: conexão SQL, inventário de tabelas, CHECK TABLE em
todas as tabelas persistentes e seis testes em banco temporário removido
ao final (comparação fracionária, BETWEEN, NULL, JOIN e rollback).
Evidências e scripts sem credenciais em `release-0.5.8/`.
