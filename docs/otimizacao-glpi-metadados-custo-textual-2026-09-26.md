> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# GLPI: metadados qualificados, custo textual e integridade de UPDATE

Continuação: a [quinta etapa](otimizacao-glpi-leitura-textual-2026-09-26.md)
reduz alocações na leitura de prefixos e o custo da contagem. Os números
deste documento representam o audit8.

26/09/2026. Continuação da [etapa de igualdade textual](otimizacao-glpi-texto-fluxo-2026-09-26.md). Pacote de laboratório: **0.5.8~glpiaudit8**. Evidências (referência interna).

## Correção de armazenamento

O problema mais importante desta etapa não era de parser. `Tvarlen_write` reutilizava um bloco externo durante UPDATE antes de terminar a comparação entre o registro antigo e o novo. Ambos os cabeçalhos apontavam para conteúdo já alterado. Com índice textual, isso podia deixar a árvore inconsistente e devolver zero linhas para um valor existente. Sem índice, VARCHAR compacto podia mudar mantendo o mesmo cabeçalho e reportar `affected_rows=0`.

O controle com o pacote audit6 reproduziu exatamente: após trocar os valores, a busca textual encontrou **0**, enquanto a busca pela PK encontrou **1**. O pacote corrigido encontra **1** nos dois caminhos. A regressão também verifica UNIQUE, índice composto, formatos compacto/normal, rollback e CHECK TABLE.

Agora conteúdo externo realmente alterado ganha um novo bloco. A imagem antiga permanece válida para índices, comparação de registros, OLD dos gatilhos e rollback. Conteúdo idêntico é comparado em blocos de 1 KiB e conserva o cabeçalho: não aumenta o heap e não conta alteração fictícia. Isso também preserva OLD/NEW em uma trigger de auditoria, confirmado pelo protocolo MySQL.

**Custo:** atualizações de conteúdo externo diferente passam a acumular blocos antigos. Esta etapa não implementa nova política automática de recuperação de espaço nem executa compactação. Também não reconstrói automaticamente índices que já tenham sido afetados por versões anteriores. No laboratório, CHECK TABLE de `glpi_tickets` e `glpi_tickettasks` deu OK antes e depois; não se afirma uma auditoria de todas as tabelas.

## Parser e metadados

`SHOW CREATE TABLE banco.tabela` resolve explicitamente a base, incluindo identificadores entre aspas/backticks e comentários entre tokens. Identificadores truncados, aspas incompletas e lixo após o nome são rejeitados. O acesso verifica privilégios da base/tabela e conflito com transação de outra conexão. A base selecionada e a transação original são preservadas, inclusive em erro e quando ainda não houve USE.

Há 30 verificações pelo protocolo. No GLPI real, a saída qualificada coincide com a não qualificada e DATABASE() continua `glpi`.

Durante a construção da fixture apareceu outra limitação preexistente: INSERT em corpo de trigger sem lista de colunas é aceito na criação, mas falha na execução com `INSERT da trigger invalido`. A fixture usa lista explícita. Essa gramática ainda precisa ser tratada; não foi corrigida por esta etapa.

## Escolha de índice

A amostragem agora considera igualdade VARCHAR pelo **prefixo físico do índice**, não só pelo valor lógico completo. Usa até 64 posições distribuídas, mínimo de 16 registros vivos e tabelas com ao menos 256 slots. Considera NULL/chave zero e mantém o filtro completo do WHERE. Pesos heurísticos de leitura: nativo 1, texto inline 2, texto externo 3. Isso não constitui um otimizador completo baseado em custo.

Uma chave textual pouco seletiva pode perder para outro índice ou para varredura. A opção por varredura só é habilitada sem ORDER BY e sem LIMIT, pois esses custos ainda não são modelados. Igualdade UNIQUE simples mantém o atalho anterior. A comparação textual continua binária; não implementa collation Unicode.

## Medições no laboratório

Mesmo host e dados, conexões abertas, leitura integral dos resultados; medianas de parede e CPU dos processos do servidor via /proc. Parede tem ruído e os ticks de CPU têm resolução limitada. Valores em ms por consulta:

| Caso | audit6 parede | audit8 parede | audit8 CPU | MariaDB parede na rodada final |
|---|---:|---:|---:|---:|
| Texto ausente | 0,238 | 0,243 | 0,191 | 0,285 |
| COUNT de texto presente | 4,217 | 2,959 | 2,917 | 0,296 |
| Texto presente com ORDER BY | 4,324 | 4,282 | 4,211 | 0,308 |
| Texto ausente antes do flag | 0,243 | 0,251 | 0,200 | 0,334 |
| Flag antes do texto ausente | 2,728 | 0,253 | 0,200 | 0,334 |

As cinco consultas coincidem integralmente com MariaDB. Inverter os predicados deixa de escolher `is_deleted` em vez de `name`: aproximadamente **10,8 vezes** menos tempo no caso afetado. COUNT de texto presente passa a varrer e melhora cerca de **30%**, mas ainda é aproximadamente **10 vezes mais lento** que MariaDB. Com ORDER BY o plano permanece indexado e o gargalo continua. A rapidez do armazenamento no kernel não elimina trabalho adicional de prefixos, leituras externas, filtros e ordenação na camada SQL; estes resultados não medem isoladamente a engine no kernel.

No conjunto amplo, 12 cenários comparáveis coincidem. `group_state` permanece excluído por divergência dos dados de `glpi_crontasklogs`. O corpus adicional mantém oito SELECTs iguais, a divergência conhecida de ordenação/collation e dois EXPLAINs de formatos diferentes; ambos escolhem `status`, independentemente da ordem dos predicados.

## Verificação e instalação

- Fontes finais: regressões específicas **193/0**, SQL **851/0**, transações **43/0**, triggers **29/0**.
- ASan/UBSan/LeakSanitizer: **193/0 funcionais**, mas o log contém dois avisos de escrita desalinhada em `dbvar.c`, linhas 629 e 989. A declaração inicial de ausência de diagnósticos estava incorreta; a revisão da quinta etapa identificou os avisos e corrigiu esses pontos. `dbsql.c` e `dbvar.c` estavam instrumentados, demais bibliotecas normais.
- Pacote audit8 instalado em contêiner descartável: armazenamento externo **14/0** e metadados **30/0**, incluindo heap estável em UPDATE idêntico, OLD/NEW e rollback.
- Na versão intermediária audit7: autorização **243/0**, dialeto **506/506**, PostgreSQL **333/0** mais uma divergência declarada. Esses números não representam repetição integral no audit8; a última alteração ampliou a preservação de conteúdo externo.
- audit8 instalado e ativo em `10.100.2.53`; heap `glpi_tickets.name.var` permanece **19.478.244 bytes** após os benchmarks. Contêiner removido. Serviço principal do Subspace continua **0.5.7**. Produção `10.100.2.171` não foi alterada.
- SHA-256 do pacote: `d7ab1a48756aa894eb31d6deb2de990226ff83c4bb61699561aed48d2f5e54af`.

Não houve mudança de ABI pública das estruturas da biblioteca. Próximos pontos mensuráveis: seletividade de prefixos com ORDER BY/LIMIT, leitura de texto presente, collation, custo de JOIN/agregação e recuperação de espaço após UPDATE. Os testes novos estão em `test/qualified_meta.py`, `test/text_storage_wire.py` e `test/groupstress.c`.
