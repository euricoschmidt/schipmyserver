> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# GLPI: custo da leitura textual e contagem sequencial

26/09/2026. Continuação da [quarta etapa](otimizacao-glpi-metadados-custo-textual-2026-09-26.md). Pacote final **0.5.8~glpiaudit12**, instalado e ativo somente no laboratório `10.100.2.53`. Evidências e alterações desta etapa (referência interna).

## O que o perfil mostrou

No audit8, a busca textual presente com ORDER BY gastou 12,33% das amostras de CPU do servidor em `Tkey_gather`, 9,63% em `Tschiptree_find_raw`, 8,25% em calloc e 6,08% em free. O montador da chave externa criava um Tbuf e copiava o texto inteiro para cada comparação de um prefixo curto. Os percentuais foram filtrados por `schipmyserverd` e normalizados dentro desse conjunto; não incluem o tempo ocioso dos outros núcleos.

O COUNT sem acesso seletivo também percorria a árvore primária, apesar de não depender da ordem. Seu perfil mostrou custos de navegação, carregamento de registros, avaliação do WHERE, leitura externa e verificação de cancelamento. Não se alterou a frequência de verificação de prazo, KILL ou desconexão.

No perfil final da busca ordenada, calloc/free deixaram de aparecer acima do
limiar de 1%. Montagem de chave (17,02%) e navegação da árvore (13,67%) passaram
a representar parcelas maiores do trabalho restante. Percentuais relativos
não significam aumento de tempo absoluto: a consulta ficou mais rápida.

## Alterações

1. `Tkey_varlen_gather` usa um buffer local limitado e lê somente os bytes necessários para a chave, até o teto físico de 1 KiB. O terminador fica no buffer auxiliar, fora da chave. Mantém zero-padding, prefixo inline e o fallback anterior para tamanhos maiores. Não há nova alocação por candidato nesse caminho.
2. Na comparação binária já existente de texto externo com literal, EQ/NE pode decidir pela diferença de comprimento antes de ler o heap. O atalho não se aplica a comparações entre colunas nem a operadores de ordem; preserva NULL e negação. Não altera a política de collation.
3. SELECT de uma única tabela com somente COUNT(*), sem agrupamento e sem índice selecionado, percorre os registros fisicamente em vez da PK. Continua usando a leitura normal do registro, a exclusão de slots apagados, o WHERE e os pontos de cancelamento. Raw/Binary conservam o caminho anterior. Não se mudou a ordem de consultas que devolvem linhas, nem o executor de JOIN ou de DML.

Não houve mudança de ABI, tamanho/formato das chaves, reconstrução de índices ou compactação de dados. A preservação de blocos externos introduzida no audit8 continua em vigor.

Na revisão integral dos logs, o UBSan revelou dois avisos anteriores às
otimizações: escrita de Tint em `Tvar_write` e inicialização de Type_time em
endereços não alinhados de registros compactos. A contagem funcional 201/0
não bastava para declarar a execução limpa. O audit12 substitui essas duas
escritas por memcpy, conservando os mesmos bytes. A nova execução com
`UBSAN_OPTIONS=halt_on_error=1` e detecção de vazamentos terminou 201/0, sem
diagnósticos. Foi retificada também a afirmação incorreta no relatório audit8.

## Ganho medido

Mesmos dados e host, conexões abertas, resultado integral e CPU via /proc de todos os processos do servidor. Parede tem ruído; CPU usa ticks de resolução limitada e pode incorporar atividade concorrente. Medianas em ms:

| Consulta | audit8 | audit11, rodada 1 | audit11, repetição | MariaDB, repetição |
|---|---:|---:|---:|---:|
| Texto ausente | 0,243 | 0,245 | 0,244 | 0,285 |
| COUNT de texto presente | 2,959 | 2,308 | 2,281 | 0,298 |
| Texto presente com ORDER BY | 4,282 | 2,958 | 2,952 | 0,307 |
| Texto ausente antes do flag | 0,251 | 0,257 | 0,259 | 0,336 |
| Flag antes do texto ausente | 0,253 | 0,253 | 0,252 | 0,333 |

Melhora de aproximadamente **23% no COUNT presente** e **31% na busca presente ordenada**. A CPU do COUNT caiu de 2,917 para 2,286 e 2,162 ms por consulta. Para a busca ordenada, as medições finais foram 2,824 e 3,111 ms; a diferença entre rodadas reforça a necessidade de não tratar ticks curtos como valores exatos.

O pacote intermediário audit9 continha somente a remoção das alocações de montagem da chave. A busca ordenada ficou em 3,158 e 3,205 ms; COUNT permaneceu em 2,974 e 3,010 ms. Isso separa o ganho da montagem de chaves do ganho posterior no caminho de contagem. Os efeitos individuais do atalho de comprimento e da varredura física não foram medidos separadamente no laboratório.

Depois das correções de alinhamento, o **audit12** confirmou: texto ausente
0,241 ms, COUNT presente **2,300 ms**, busca presente ordenada **2,992 ms**,
e ambos os filtros mistos 0,250 ms. Os cinco resultados coincidiram com
MariaDB. As reduções dessa rodada final contra audit8 são aproximadamente
**22% e 30%**, respectivamente; MariaDB mediu 0,295 e 0,308 ms. O conjunto
amplo e o corpus também foram repetidos no audit12, com as mesmas igualdades
e divergências descritas abaixo.

As cinco consultas coincidiram com MariaDB nas rodadas finais. O conjunto amplo mantém **12 cenários comparáveis iguais**. `group_state` continua excluído por bases distintas em `glpi_crontasklogs`. O corpus adicional mantém oito SELECTs iguais, a diferença conhecida de collation na ordenação e dois EXPLAINs cujo formato/estimativa difere; ambos continuam escolhendo `status` nas duas ordens de predicados.

## Gargalo restante comprovado

A tabela usa COMPACT_VARCHAR=1. Em `Tkey` não único, o código usa 16 bytes de prefixo quando não há bytes inline, embora SHOW CREATE TABLE apresente `KEY(name)`. Para o nome utilizado no benchmark, uma consulta de contagem dos mesmos 16 bytes binários no MariaDB encontrou **4.781 candidatos para um único valor completo**. A evidência guarda apenas contagens, sem o conteúdo dos chamados.

Assim, a busca indexada ordenada continua percorrendo um bloco grande de prefixos e confirmando o WHERE completo. No COUNT, o planejador prefere a varredura. O MariaDB permanece cerca de **7,7 vezes mais rápido no COUNT** e **9,6 vezes na busca ordenada** da repetição. Esta etapa reduz trabalho da camada SQL; não mede isoladamente a velocidade da engine no kernel nem demonstra superioridade geral de um servidor.

A próxima alteração estrutural deve estudar prefixos físicos mais seletivos, com custo de memória, construção e escrita medido. Alterar apenas o tamanho da chave no código, sem uma estratégia explícita de compatibilidade e reconstrução dos índices existentes, não é uma migração segura. Continuam pendentes também custo de ORDER BY/LIMIT, collation e a gramática de INSERT sem colunas em corpo de trigger registrada na etapa anterior.

## Verificação

- **201 testes específicos, zero falhas**: inclui textos de 1 KiB com diferença no último byte, prefixos/compostos/UNIQUE, formato normal/compacto, NULL, EQ/NE/NOT, DML, rollback, slots apagados/reutilizados e comparação da contagem física contra COUNT(*)+0 pelo executor geral.
- SQL **851/0**, transações **43/0**, dialeto **506/506**, PostgreSQL **333/0**, com uma divergência já declarada.
- ASan/UBSan/LeakSanitizer **201/0**, sem diagnósticos, com `dbsql.c`, `dbflat.c` e `dbvar.c` instrumentados; demais bibliotecas normais.
- Pacotes audit11 e audit12 instalados no contêiner isolado: texto externo **14/0**, metadados qualificados **30/0** em ambos, inclusive após as duas correções de alinhamento. Contêineres removidos após validação.
- CHECK TABLE de `glpi_tickets` e `glpi_tickettasks`: OK. Heap `glpi_tickets.name.var`: **19.478.244 bytes**, inalterado.
- Serviço principal do Subspace continua **0.5.7**; produção `10.100.2.171` não foi alterada.
- SHA-256 audit12: `68dd99258341a93920c5ef44a663ebe9eb584669cb9c167f70b11abd748d96d9`.

Os PHPs de benchmark usam as mesmas consultas e metodologia das etapas anteriores. As credenciais permanecem no laboratório e não foram copiadas para as evidências. Os patches anexos isolam esta etapa das alterações anteriores ainda presentes no workspace.
