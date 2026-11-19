> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# 0.5.21 — estado PostgreSQL durante repetição de leitura

Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.

Uma leitura por chave pode encontrar uma linha alterada por outra transação.
O servidor descarta a resposta provisória e espera a confirmação ou o rollback
antes de executar novamente a consulta. Essa tentativa descartada podia marcar
a sessão PostgreSQL como abortada, mesmo sem entregar erro ao cliente. A
repetição recebia então `25P02` em vez do resultado confirmado.

O servidor agora restaura também o estado transacional PostgreSQL, o indicador
de erro do lote e a contagem de erros ao descartar essa tentativa. Erros reais,
inclusive prazo de espera expirado, continuam abortando transações explícitas.

No subspace, o log do frontend registrou `25P02` em consultas à tabela
`sessions` durante requisições de widgets, incluindo `widget.tophosts.view`.
Falhar na identificação do usuário pode impedir o registro das ações de seus
módulos e resultar em “Página não encontrada” dentro do widget. A relação com
o erro mostrado pelo usuário precisa ser confirmada pela navegação após a
implantação; a correlação dos logs não substitui essa confirmação.

O caso foi reproduzido com o binário oficial 0.5.20 e corrigido em ambiente
isolado. `test/pg_leitura_repetida_check.py` verifica consultas simples e
protocolo estendido, dentro e fora de transações explícitas, e preservação dos
erros reais. A regressão integra a qualificação do binário empacotado.

Bibliotecas permanecem na versão 0.5.20, com a correção da retenção e o módulo
Fleet v4 já qualificados. O importador também permanece o oficial. Não há
mudança de ABI, formato de armazenamento ou protocolo Fleet.

Implantada em 19/10/2026: schip às 16:58:41 e subspace às 17:00:27 (BRT),
com backup frio verificado de cada réplica. Fleet e durabilidade continuam
ativos, experimentais desligados. As auditorias verificaram os 24 processos
SQL/agente e os consumidores C que carregam as bibliotecas compartilhadas.

Qualificação: 16 controles do pacote passaram; a suíte PostgreSQL teve 339
verificações, zero falhas e uma divergência de semântica DDL já declarada.
Os testes MySQL de leitura concorrente e isolamento também passaram.

Na implantação, commits e rollbacks foram verificados nos três membros em
base descartável, removida ao fim. Uma transação explícita PostgreSQL nessa
base esperou uma escrita concorrente e continuou válida após o rollback do
escritor, com Fleet ativo. O histórico recente coincidiu nos três membros.
As consultas de retenção produziram os mesmos resumos nos três membros:
`history` em até 0,568 s e `history_uint` em até 0,404 s.

O housekeeper normal removeu 36.936 registros de histórico/trends em 10,212 s,
sem mudar regras. Os logs do Zabbix e frontend não registraram erros novos de
banco nos 189 segundos observados após o início do Zabbix, incluindo uma
janela estável de 180 segundos. A entrada respondeu HTTP 200 em 0,86 s.
O usuário confirmou a navegação autenticada e o widget: “Abre normalmente,
sem o aviso”. A validação desta implantação foi concluída; a confirmação não
constitui garantia de ausência de qualquer outra intermitência futura.

Backups: `/home/schip-release-backups/0.5.21-20261019T195649Z` no schip e
`/var/backups/schip-release/0.5.21-20261019T195649Z` no subspace. Recibos e
resumo em `build/releases/0.5.21-functional-20261019/deployment-20261019/`.

A 0.5.20 foi instalada, mas sua validação não foi aprovada: houve três erros
de banco no housekeeper e erros do frontend. Esses registros foram preservados
em `build/releases/0.5.20-functional-20261019/deployment-20261019/`.
