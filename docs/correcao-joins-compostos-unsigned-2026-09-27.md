> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# JOINs compostos e agregados sem sinal — 27/09/2026

Correções de resultados SQL instaladas no laboratório no pacote `0.5.8~glpiaudit41`.
Sem alteração de ABI pública ou formato persistente. Evidências na pasta
correcao-joins-compostos-unsigned-2026-09-27/ (referência interna).

## Defeitos reproduzidos e correções

1. **JOIN por prefixo de UNIQUE composto incompleto.** O seletor preferia
   índices completos, mas devolvia um incompleto quando não havia alternativa.
   O JOIN aceitava essa resposta e perdia registros cujo segundo componente
   era NULL. Na fixture, 217 pares viraram 196; na contagem com chave externa
   repetida, 1.849 viraram 1.677. `sql_find_key` agora só oferece uma alternativa
   para igualdade quando os componentes seguintes são NOT NULL. A primeira
   parte pode ser anulável: o executor rejeita uma sonda NULL antes da busca.
   O índice alternativo completo continua preferido. WHERE e ORDER BY mantêm
   suas próprias verificações de cobertura integral.

2. **Cache de uma única correspondência para chave composta.** UNIQUE(a,b)
   não implica unicidade de a. O cache de JOIN reutilizava apenas um recid
   para a próxima sonda pelo mesmo a. Uma consulta retornou 91 pares em vez
   de 2.116. O cache de um recid agora exige chave única de uma só coluna;
   o índice composto continua utilizável, percorrendo todas as correspondências.

3. **MIN/MAX sem sinal.** O acumulador de coluna comparava BIGINT UNSIGNED
   como Tlong. Valores acima de 2^63−1 se tornavam negativos. Em expressões,
   a conversão intermediária também podia produzir um decimal negativo sob
   metadado inteiro, levando o cliente Python a rejeitar o pacote numérico.
   Colunas unsigned comparam e emitem sem sinal; MIN/MAX numéricos em árvore
   preservam valor, tipo e escala. O estado adicional é privado do executor,
   com um byte por slot de agregado em árvore, além do alinhamento do bloco.
   O buffer fixo privado também cobre o caminho de agrupamento em fluxo.
   SUM/AVG não foram ampliados para aritmética unsigned de 128 bits.

4. **COUNT(*) com agregado oculto.** A otimização de contagem evitava
   alimentar MAX usado apenas no HAVING. Agora o atalho exige ausência de
   agregados em árvore. `COUNT(*) ... HAVING MAX(b)>9223372036854775807`
   passou a preservar a linha correta.

5. **Acesso desalinhado em registros compactos.** UBSan reproduziu gravação
   unsigned, leitura de expressão e formatação de BIGINT UNSIGNED em offset
   não alinhado. As operações correspondentes passaram a copiar os bytes
   para/de armazenamento alinhado, sem reinterpretar o formato persistente.

## Regressões

`test/compound_boundary_review.py` e alvo `make compoundboundarycheck`:
cinco layouts de índice, 320 registros por tabela, NULL em diferentes partes,
inteiros negativos e unsigned altos, limites inclusivos/exclusivos, paginação
com desempate por ID, DML, rollback, JOIN/LEFT JOIN, sondas repetidas e
agregados usados em SELECT/HAVING/ORDER BY. A fase verify permite testar
persistência após reinício real; o alvo Makefile somente reconecta.

A comparação antes/depois, sobre os mesmos dados persistidos, passou de
**12 divergências em 1.165 casos para zero**. O decodificador do teste
registra payloads inteiros malformados sem abortar o pacote no meio; assim
uma falha de valor não provoca falsos erros de conexão nos casos seguintes.

O `.deb` final, instalado no container descartável `schip-compound41` em
subspace, passou em **4.685 casos completos e 1.165 após reinício real**
dos servidores Schip e MariaDB, sem divergências. Planos guardados em
`final.json`: índice `kab` nas variantes completas, `ka` como alternativa
ao UNIQUE incompleto e ALL quando não existe índice que cubra as linhas.

Suítes locais finais: statements 44/0, SQL 851/0, PostgreSQL 333/0 com uma
divergência já declarada, groupstress 500/0. ASan/UBSan/LSan: groupstress
500/0 e contratos da árvore sem falhas ou diagnósticos de execução.
Sete módulos instrumentados; a última iteração recompilou dbvar e reutilizou
os demais objetos instrumentados das mesmas versões de fonte.

A matriz ampla, executada no pacote candidato antes do último ajuste de
alinhamento, manteve 291 MATCH, 61 SAME_ERROR_CODE e seis SETUP_GAP:
identificadores Unicode longos, DECIMAL(65), coluna gerada e views.
Não há alegação de ganho geral de desempenho: os casos de JOIN com perda
de linhas não servem como baseline válido de velocidade.

SHA-256 do pacote final:
`35d248c3fed1dea1c93450d6a9f163d9a306949981feecfbcf0c82ea9e0a6b4b`.

## Laboratório GLPI

Instalado em 10.100.2.53, serviço ativo, após backup frio e comparação
byte a byte: `/var/backups/schipmyserver/glpi-before-compound41-20260927`.
Pacote audit39 preservado para rollback. Produção não foi modificada.

Verificação posterior: atribuições 5/5, incluindo as 9.269 linhas da consulta
completa; corpus 9/11, com diferenças somente nos dois EXPLAIN já conhecidos;
cinco consultas funcionais do benchmark com resultados iguais. Hashes de
conteúdo de chamados e usuários coincidem com MariaDB e permanecem iguais
aos anteriores. CHECK TABLE retornou OK para glpi_tickets, glpi_tickettasks,
glpi_tickets_users e glpi_users. Evidências sanitizadas em `glpi-summary.json`
e logs glpi41. Os resultados brutos temporários foram removidos do laboratório.
