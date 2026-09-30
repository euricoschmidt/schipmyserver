> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# REDCap: JOIN ORDER BY LIMIT excedia o orçamento — 0.5.9-1

## Incidente e causa

No Control Center do REDCap 17.1.0 em subspace, a consulta de atividade dos
crons falhava com MySQL errno 1037 em `mysqli_stmt::store_result()`. A falha
foi reproduzida tanto pelo protocolo textual quanto pelo PHP mysqli com os
dois parâmetros informados pelo usuário. Não era exclusiva do cliente PHP.

A consulta junta 57 crons ao histórico (251.853 registros no diagnóstico),
ordena por h.ch_id DESC e pede LIMIT 1 dentro de uma tabela derivada. O
executor de JOIN guardava todas as linhas candidatas, com estruturas de
chaves de ordenação largas, antes de aplicar LIMIT. A alocação atingia o
orçamento SQL. O executor de SELECT sem JOIN já tinha heap limitado; o
caminho de JOIN não tinha essa proteção. Os testes anteriores não cobriam
esse volume de JOIN ordenado com LIMIT pequeno.

## Correção

`libschip/src/dbsql.c`: JOIN com ORDER BY de colunas diretas e LIMIT positivo
agora conserva um heap máximo de LIMIT+OFFSET linhas. A raiz é a pior linha
conservada; cada candidata melhor substitui essa raiz. Ao final, apenas as
linhas conservadas são ordenadas e suas imagens/aliases são restauradas.
LIMIT 0 encerra após emitir os metadados, sem acumular linhas.

DISTINCT e ORDER BY com expressões conservam o caminho de ordenação completa:
DISTINCT deve deduplicar antes de limitar, e expressões podem alterar o
tipo/estado do comparador durante a leitura. Não há alteração da ABI pública,
do formato persistente, do código do REDCap ou do limite global de memória.
O JOIN ainda percorre candidatos; esta correção limita a memória da ordenação,
não implementa acesso antecipado pelo índice de ORDER BY em todo JOIN.

## Verificação

`test/join_topn_review.py` e `make jointopncheck`: 45 casos contra MariaDB
com fixture de 6.000 históricos, limite SQL de 32 MiB, JOIN/LEFT JOIN,
NULL, BIGINT UNSIGNED alto, texto, ordem composta, OFFSET, LIMIT 0, aliases,
auto-join, DISTINCT/expressões de controle e consulta com a forma do REDCap.
Pacote 0.5.9 instalado no container: 32 falhas de resultado/execução.
Pacote 0.5.9-1 instalado: zero divergências de valores.

Uma diferença de representação foi registrada explicitamente: o literal 1
na projeção externa da derivada chega como string no protocolo. Reproduzida
na 0.5.9 em produção com `SELECT 1 FROM (SELECT 1 AS v) x WHERE v=1`;
é anterior à correção e não causa o erro de memória. A matriz não a oculta:
registra `representation_differences=1` separadamente da comparação de valores.
Regressão de planos/aliases: 167 casos iguais, inclusive metadados.

Teste nativo novo com 4.096 linhas e orçamento de 1 MiB cobre JOIN LIMIT 1,
LEFT JOIN com OFFSET, a derivada e LIMIT 0. Groupstress 609/0; SQL 851/0;
statements 44/0; PostgreSQL 333/0 e uma divergência já declarada.
ASan/UBSan/LSan: 609/0, contratos da árvore sem falhas, nenhum diagnóstico.
dbsql reinstrumentado, demais seis módulos instrumentados reutilizados.

## Instalação e resultado real

Revisão `0.5.9-1` instalada somente em subspace. Observium permanece 0.5.9.
Pacote `build/schipmyserver_0.5.9-1_amd64.deb`; SHA-256
`335aa77e0a21638f90761f688790a7cfae5276a60ba30d70618bf15933439e99`.

Backup frio verificado em
`/var/backups/schipmyserver/release-0.5.9-1-20260927-113303`, incluindo dados,
configuração e rollback 0.5.9. schipay/vaiterbolo/trader-schip pausados durante
o backup e retomados. Configuração preservada byte a byte.

Após instalar: PHP mysqli prepare/bind/execute/store_result retornou uma
linha sem erro (0,092 s de parede, diagnóstico pontual, não benchmark).
Consulta interna e externa também executaram; histórico com 252.088 linhas
na conferência posterior, tendo continuado a receber registros dos crons.
CHECK TABLE: 24 bancos, 1.524 tabelas, zero falhas; seis probes adicionais
de SQL/rollback aprovados. O teste reproduz diretamente a chamada que
falhava; não houve autenticação na interface web do Control Center.

Evidências em `correcao-redcap-join-topn-2026-09-27/`. Container e imagem
descartáveis removidos após coleta. Preparação do container exigiu rede do
host durante download de pacotes; os testes rodaram na rede isolada Docker.
