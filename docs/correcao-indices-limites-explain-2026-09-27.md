> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Índices: limites descendentes, PRIMARY KEY e EXPLAIN

27/09/2026 — pacote `0.5.8~glpiaudit39`.

## Correções

**Perda de linhas na borda de um índice com duplicatas.** Em uma tabela com
64 registros, distribuídos por oito valores de chave, `WHERE k<=1` retornava
9 registros em vez de 16. A busca descendente começava em uma ocorrência do
valor limite, em vez da extremidade do grupo de chaves iguais. Isso também
afetava igualdade com ordenação descendente e as linhas alcançadas por
UPDATE/DELETE.

`Tschiptree_position_once` agora usa uma busca de limite para ambas as
direções. O sufixo extremo da chave composta é mantido durante a busca:
zero na direção crescente e todos os bits ligados na decrescente. A busca
pontual comum continua com seu contrato de devolver uma ocorrência; a
reancoragem depois de uma mutação continua usando chave e recid exatos.
Não foi alterada a codificação persistida nem prometida uma ordem numérica
dos recids entre duplicatas.

**PRIMARY KEY implicitamente NOT NULL.** Na criação de chaves nativas com
até quatro campos, a flag NOT NULL não era registrada sem uma declaração
explícita. O planejador, corretamente conservador com índices UNIQUE que
podem omitir NULL, recusava esse acesso e usava varredura. Todas as colunas
da PRIMARY KEY agora recebem NOT NULL antes da validação de DEFAULT NULL.
A rejeição de inserções NULL foi verificada em modo estrito. UNIQUE comum
permanece anulável; a política legada de coerção no modo não estrito não
foi modificada. Metadados de tabelas antigas não são migrados automaticamente.

**Cardinalidade de EXPLAIN.** `rows` usava sempre o número físico de posições
da tabela. Agora uma igualdade em chave única completa tem limite de uma
linha; igualdade e faixas usam o mesmo mecanismo de amostragem do planejador.
A etapa de estimativa lê no máximo 64 posições físicas, além da amostragem
que a escolha do plano já poderia executar. Tabelas pequenas são cobertas
inteiramente. Exclusões entram no cálculo e nenhum resultado é armazenado
para reutilização após DML. A estimativa descreve entradas visitadas pelo
acesso, antes dos filtros residuais. Para acessos não cobertos ou evidência
insuficiente, permanece o limite superior físico.

Nenhuma consulta passa a varrer a tabela inteira para calcular EXPLAIN.
As estimativas são próprias da engine e podem diferir das do MariaDB. O
formato tabular continua com oito colunas; esta rodada não implementa todos
os atributos do EXPLAIN do MariaDB.

## Verificação

- Biblioteca de índices: reprodução direta passou de **24 falhas para zero**,
  com três larguras de raiz, recids de 32/64 bits, duas formas de chave e
  exclusão durante o cursor. A suíte nativa completa, incluindo concorrência,
  passou.
- Pacotes instalados em contêiner descartável: **146 casos de limites e
  restrições, 20 falhas no audit38 → zero no audit39**. As rejeições de
  restrição comparam o comportamento de rejeitar, registrando os códigos
  recebidos sem exigir mensagens idênticas.
- EXPLAIN: **28 casos, 24 falhas → zero**, comparando estimativas com limites
  conhecidos e resultados com MariaDB. Oito casos de escolha de plano passaram.
- Consultas preparadas: 44/0; SQL: 851/0; PostgreSQL: 333/0, com uma divergência
  previamente declarada. Agrupamentos/regressões: 481/0.
- ASan/UBSan/LSan: 481/0 e contratos da árvore sem falhas, com **sete módulos
  instrumentados**, incluindo `schiptree.c`; sem diagnósticos de memória,
  comportamento indefinido ou vazamentos.

O microteste de leitura crescente repetiu cinco pares com 1,6 milhão de
resultados por execução e checksum idêntico. Medianas de CPU do processo:
30,36 ms antes e 29,77 ms depois. Esse recorte não indica regressão aparente,
mas a diferença pequena não comprova ganho de desempenho geral. A seção
text da biblioteca compartilhada manteve 26.742 bytes; text+data+bss,
27.614 bytes. O caminho descendente antigo não é referência válida de
desempenho para uma comparação que exija resultados completos.

## Ajuste da auditoria de ordenação

O caso `window_union_limit` tinha LIMIT/OFFSET sem ORDER BY global. A nova
possibilidade de usar o índice mudou a ordem de leitura permitida por essa
consulta. O teste agora declara `ORDER BY r` antes do LIMIT; o ORDER BY
dentro de OVER não ordena o resultado global do UNION. A evidência da
consulta original foi preservada separadamente. Quatro consultas adicionais
verificam a associação de ROW_NUMBER com o id e a paginação ordenada; todas
coincidiram com MariaDB. A auditoria final de 358 casos, com essa correção
de determinismo, teve 291 MATCH, 61 SAME_ERROR_CODE e seis SETUP_GAP.

## Identificadores Unicode e estado

Os dois casos Unicode permanecem pendentes. O catálogo físico usa
`SCHIP_NAME_BYTES=64`; 33 caracteres `é` já ocupam 66 bytes. Aceitar o nome
apenas no lexer excederia estruturas persistidas. É necessária uma migração
de formato com tratamento dos catálogos e metadados dependentes. Esta rodada
não altera esse limite nem migra o banco por esse motivo.

`0.5.8~glpiaudit39` instalado e ativo no laboratório `10.100.2.53`.
Produção `10.100.2.171` não alterada. Backup frio conferido byte a byte em
`/var/backups/schipmyserver/glpi-before-index39-20260927`, com pacote audit38
preservado no diretório de backups. O contêiner descartável foi removido.

GLPI: cinco comparações de atores coincidem, incluindo 9.269 linhas agregadas
de chamados. Os hashes dos nomes de chamados e usuários continuam iguais
ao MariaDB. CHECK TABLE retornou OK nas quatro tabelas verificadas. As cinco
consultas do benchmark funcional devolveram os mesmos dados.

Nos dois EXPLAIN do corpus, o índice continua sendo `status`, independente
da ordem textual dos filtros. `rows` passou de **9.269 para 145** na SchipDB;
o MariaDB anuncia 271. A amostra capturou uma ocorrência entre 64 posições,
portanto 145 é estimativa, não contagem exata. O corpus permanece 9/11 na
comparação estrita, porque as estatísticas e o formato dos dois EXPLAIN
continuam diferentes. Não se registra essa diferença como perda de dados.

SHA-256 do pacote:
`961ab35f1d1da452b6d3e4521abf58988a7d6d4eb9e7918be37745a7e1ff20aa`.

Evidências: diretório da rodada (referência interna).
