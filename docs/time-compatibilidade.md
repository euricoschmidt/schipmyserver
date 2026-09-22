<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# TIME: conversão exata e integração SQL

A etapa compat.22 implementou a API de conversão. A integração compat.23 passa a usá-la nas novas declarações SQL TIME, na atribuição de valores e nos protocolos. Campos legados continuam com sua declaração física anterior: não há reinterpretação automática de inteiros como TIME.

## Contrato implementado

`Tsql_time_parse_value` converte texto para microssegundos em inteiro de 64 bits com sinal. `Tsql_time_format_value` produz o texto canônico. São independentes de `Ttime`, que representa um timestamp de calendário na biblioteca existente.

O modo MariaDB aceita duração negativa, precisão de 0 a 6, formatos com dois-pontos, prefixo de dias e HHMMSS compacto. A faixa é de -838:59:59.999999 a 838:59:59.999999. A redução de precisão pode truncar ou arredondar, conforme a opção do chamador. Referência: [TIME MariaDB](https://mariadb.com/docs/server/reference/data-types/date-and-time-data-types/time).

O modo PostgreSQL cobre a representação básica de `time without time zone`: horário entre 00:00:00 e 24:00:00, arredondamento de precisão e saída sem zeros fracionários insignificantes. Aceita sufixo AM/PM (`Tabela 8.16` do manual): hora 1..12 seguida de `AM`/`PM` (maiúsculo ou minúsculo), com o mesmo relógio de 12 horas do PostgreSQL real -- `12:00 AM` é meia-noite, `12:00 PM` é meio-dia, hora fora de 1..12 com o sufixo é erro (`'13:00 PM'`, `'00:00 AM'`). Só vale no modo PG; TIME do MariaDB é duração, não tem relógio de 12 horas, e ignora um sufixo assim como texto sobrando (mesmo comportamento de truncamento que já tinha). Ainda não implementa formatos com indicação de fuso (`time with time zone`) nem entrada sem separador nas horas/minutos. Referência: [tipos de data/hora PostgreSQL 17](https://www.postgresql.org/docs/17/datatype-datetime.html).

O retorno distingue entrada inválida, valor fora da faixa, sufixo truncado e nota por mais de seis dígitos fracionários. Os retornos positivos são bits de diagnóstico; entrada inválida e faixa excedida usam códigos negativos. O chamador SQL deverá converter esses resultados em erro, aviso ou nota, conforme a operação e o modo da sessão. Valor fora da faixa devolve também o limite correspondente; entrada inválida devolve zero, que **não deve ser usado como sucesso**.

No MariaDB, arredondar um valor originalmente válido acima do máximo representável na precisão escolhida conserva o máximo sem aviso. Um valor já fora da faixa antes do arredondamento produz diagnóstico de faixa. Essa distinção foi observada diretamente na referência 11.8.6 e está coberta pelos testes.

## Testes reproduzíveis

- `make timecodeccheck`: casos de fronteira e entrada inválida, proteção do buffer de saída, LONG_MIN e 7.000 conversões de ida e volta com valores gerados deterministicamente, nas sete precisões e nos dois modos.
- `test/time_codec_reference.py --codec <executável>`: compara texto e diagnóstico com CAST AS TIME do MariaDB real, nas precisões 0, 3 e 6 e com TIME_ROUND_FRACTIONAL ativado/desativado. Não cria objetos SQL.
- O comparador usa o contador de avisos do resultado atual: consultas constantes podem deixar uma lista antiga visível em SHOW WARNINGS. Compara também código 1292 e nível Note/Warning.
- O executável `timecodec` e o comparador integram o pacote isolado de regressão. Os testes reais são executados com as bibliotecas instaladas pelo `.deb`.

Resultado da etapa no pacote **compat.22**: 7.063 verificações locais e no executável instalado, sem falhas; 162 comparações com MariaDB 11.8.6, sem diferenças de texto ou diagnóstico. A mesma suíte local passou com AddressSanitizer e UndefinedBehaviorSanitizer. [Log do pacote instalado](implementacao-mariadb-2026-09-10/time-compat22.log) e [log dos sanitizadores](implementacao-mariadb-2026-09-10/time-sanitizers.log).

## Integração SQL — compat.23 e compat.24

Novos campos usam inteiro de 64 bits com sinal em microssegundos, com marcador de tipo e precisão persistidos no catálogo. Inteiros comuns conservam seu significado. MariaDB TIME admite duração; PostgreSQL TIME é horário sem fuso. Precisão padrão: 0 e 6, respectivamente. Não é uma reprodução do formato físico de nenhum dos dois servidores.

INSERT/UPDATE aplicam precisão, faixa, modo estrito e TIME_ROUND_FRACTIONAL. A regressão cobre comparações, ordenação, IN, MIN/MAX, subconsultas escalares, expressões condicionais de TIME, componentes e TIME_TO_SEC. Predicados TIME usam avaliação tipada com varredura; a seleção de faixas por índice está desativada para evitar limites convertidos com precisão errada.

SHOW CREATE e information_schema.columns informam TIME e a precisão; defaults literais são validados antes de CREATE/ADD/CHANGE/MODIFY. Defaults dinâmicos de TIME ainda não estão implementados nesses caminhos. Dump por SHOW CREATE, INSERT SELECT e nova conexão fazem parte da regressão.

MySQL publica MYSQL_TYPE_TIME e codifica parâmetros/resultados binários com sinal, dias, horas e microssegundos. PostgreSQL publica OID 1083 para campos criados como horário PostgreSQL; campos de duração MariaDB são apresentados como interval (OID 1186), inclusive na saída binária, para acomodar valores negativos e maiores que 24 horas. Entrada binária de horário PostgreSQL é coberta; entrada de interval e CREATE INTERVAL ainda não estão implementadas. Portanto, a exposição como interval não constitui suporte completo a esse tipo ou ao dump cruzado entre dialetos.

Regressão específica: `make timewirecheck`, usando PyMySQL, psql, libmariadb e libpq em bancos descartáveis. `test/time_binary.c` verifica os valores binários com bibliotecas oficiais, sem reutilizar o codec do servidor para interpretar a resposta.

Compat.24 acrescenta preservação da fração na coerção numérica (`TIME + 0`, com representação HHMMSS), SUM e rejeição explícita de TIME inválido em atribuições de triggers. A regressão específica contém 39 verificações SQL e 28 binárias. A suíte SQL geral passou 788 verificações; a suíte PostgreSQL passou 282. Não houve mudança no layout físico entre compat.23 e compat.24.

No `.deb` compat.24 instalado no subspace, passaram os 39 casos SQL e 28 binários, além de 43 casos de identificadores/integridade, 17 JSON/defaults, 13 de catálogo de triggers e 17 prepared statements existentes. A matriz com MariaDB manteve 279 MATCH e 59 SAME_ERROR_CODE em 358 casos; permanecem 20 casos em outras categorias, inclusive oito SETUP_GAP. [Log instalado](implementacao-mariadb-2026-09-10/time-compat24.log) e [resultados completos da matriz](implementacao-mariadb-2026-09-10/compat24-resultados.json).

Evidências: [regressões locais](implementacao-mariadb-2026-09-10/time-compat24-local.log), [PostgreSQL](implementacao-mariadb-2026-09-10/time-compat24-pg.log), [versões e SHA-256 do pacote instalado](implementacao-mariadb-2026-09-10/time-compat24-package.log), [instalação limpa GLPI](implementacao-mariadb-2026-09-10/glpi-compat23-install.log), [diferenças completas do esquema](implementacao-mariadb-2026-09-10/glpi-compat23-schema.log) e [reabertura com compat.24](implementacao-mariadb-2026-09-10/glpi-compat24-check.log). O pacote de produção permanece em 0.3.88.

## Continuidade 2026-09-10 (item 3 do cronograma pós-0.3.89)

AM/PM na entrada do TIME em modo PostgreSQL implementado em
`Tsql_time_parse_value` (`dbtime_sql.inc`), primeiro item da lista de
gramática de entrada pendente. `make timecodeccheck` (7.063 casos),
`sqlcheck` (788), `pgcheck` (282), `timewirecheck` (39+28) e `dumpcheck`
sem falhas após a mudança. Testado manualmente nos dois dialetos: PG
aceita e valida a faixa 1..12; MariaDB continua tratando o sufixo como
texto sobrando (truncamento com aviso, comportamento anterior). Não
publicado em nenhum host -- ver `../../memory.md` para o estado de
publicação de cada versão.

**DEFAULT CURRENT_TIME, mesma sessão:** coluna TIME aceita
`DEFAULT CURRENT_TIME`/`CURTIME()` em `CREATE TABLE`, nos dois dialetos.
`CURRENT_TIME` já existia como função de expressão (`FN_CURTIME`,
`SELECT CURRENT_TIME` já funcionava); faltava só o caminho de DEFAULT
dinâmico, que tinha uma recusa explícita para qualquer dinâmico em coluna
TIME (`sql_time_default`, motivo: nenhum dinâmico tinha sentido ali antes
deste kind existir). Kind novo `Tfile_dyn_current_time` em
`s_field`/`Tfile.dyn_defaults` (bit livre, sem mudar layout), avaliado por
`Tfile_initrec` com o mesmo mecanismo do CURRENT_TIMESTAMP (que grava a
data/hora no INSERT, não na imagem `.def` persistente, para não congelar
no CREATE). SHOW CREATE TABLE mostra `DEFAULT CURRENT_TIME` corretamente.
`sqlcheck`/`pgcheck`/`timecodeccheck`/`timewirecheck`/`dumpcheck` sem
falhas.

**ALTER TABLE ADD/MODIFY/CHANGE COLUMN, mesma sessão:** as três variáveis
booleanas (`defdynamic` no ADD inline, `defdyn` compartilhado por CHANGE e
MODIFY via `sql_schema_default_literal`/`sql_schema_persist_default_onupdate`)
passaram a `Tuchar` guardando o kind (`Tfile_dyn_current_timestamp` ou
`Tfile_dyn_current_time`) em vez de só um booleano. `CURRENT_TIMESTAMP`
continua se comportando exatamente como antes nos três caminhos (mesmo
valor numérico, mesma formatação em `Tfile_initrec` por `f.type`);
`CURRENT_TIME` agora persiste o kind certo e o ADD COLUMN passou a
preencher as linhas existentes com a hora atual (mesma lógica que já
fazia para CURRENT_TIMESTAMP). Testado nos três caminhos, nos dois
dialetos onde aplicável, com `CURRENT_TIMESTAMP` numa coluna TIME
continuando corretamente recusado. Mesmas suítes sem falhas.

**Comparação com PostgreSQL 17 real (`root@subspace`, porta 5432 oficial):**
o AM/PM acima foi conferido contra o servidor de referência, não só contra
os testes locais. Bateram exatamente: com espaço (`'2:30 PM'`), sem espaço
(`'2:30AM'`), minúsculo (`'2:30 am'`), fração combinada com o sufixo
(`'12:00:00.5 AM'` → `00:00:00.5`), e a recusa de hora fora de 1..12 com o
sufixo (`'13:00 PM'`). Divergência aceitável: `'2:30 a.m.'` (ponto entre
as letras) os dois recusam, mas com mensagens diferentes -- PostgreSQL
tenta interpretar como fuso horário desconhecido, nós dizemos "valor de
data invalido"; nenhum dos dois aceita o valor, só o texto do erro difere.
Essa é a primeira comparação sistemática desta etapa contra um PostgreSQL
real, não só a suíte local do codec.

## INTERVAL de entrada (PostgreSQL), mesma sessão

`data +/- INTERVAL 7 DAY` (sintaxe do MySQL/Observium, sem aspas) já
funcionava. Faltava a forma do PostgreSQL, com o literal inteiro entre
aspas: `NOW() - INTERVAL '1 day'`, `data + INTERVAL '1 year 2 months 3
days'`, `timestamp + INTERVAL '3 days 04:05:06'`, e o sufixo `ago` que
inverte o sinal (`INTERVAL '1 day ago'`). Implementado como operador
(`data +/- INTERVAL '...'`), reaproveitando a MESMA tradução de unidade
(`sql_dt_intervalo`) e o MESMO nó de execução (`FN_DATEADD`/`FN_DATESUB`)
que já existiam para a forma sem aspas -- o literal composto é resolvido
em meses+segundos no parse (`sql_pg_interval_parse`, dbsql.c), os dois
totais viajam como literais congelados nos argumentos extras do nó (nargs
3 em vez de 2 marca essa forma).

Conferido contra PostgreSQL 17 real (`root@subspace`): os quatro casos
acima bateram exatamente, incluindo o ajuste de "31 de janeiro + 1 mês =
28 de fevereiro" e a soma de ano+mês+dia+hora combinados.

**`DATE_ADD`/`DATE_SUB` como função, mesma sessão:** a forma de função
(`DATE_ADD(data, INTERVAL '1 day 04:05:06')`, `DATE_SUB(...)`, e os
apelidos `ADDDATE`/`SUBDATE`) também aceita o literal composto entre
aspas agora, nos dois dialetos -- mesmo mecanismo do operador, reaproveitado
porque só `FN_DATEADD`/`FN_DATESUB` consomem esse formato. A tabela de
aridade de `date_add`/`date_sub` subiu de `(2,2)` para `(2,3)`: a forma
sem aspas usa 2 argumentos (data, quantidade+unidade em `campo`), a forma
com aspas usa 3 (data, meses, segundos, já resolvidos no parse). Testado
nos dois dialetos, com ADD e SUB, sem regressão na forma sem aspas.

## Tipo de coluna INTERVAL de verdade, mesma sessão

`CREATE TABLE x (d interval)`, `INSERT`/`SELECT` de valores INTERVAL
independentes (não só como operando de soma/subtração de data) e
`information_schema.columns` reportando `interval` corretamente, nos dois
protocolos. Decisão de representação (confirmada com o usuário antes de
implementar): **3 componentes separados, como o PostgreSQL real** --
meses, dias e microssegundos (`Tinterval`, `include/dbtypes.h`, 16 bytes,
sem padding) -- e não a duração em microssegundos que o MariaDB já usa
para TIME. Meses ficam fora de dias/microssegundos porque não têm
tamanho fixo (fevereiro tem menos dias que os outros meses); dias ficam
fora de microssegundos pela mesma razão do PostgreSQL real: seriam
equivalentes SE todo dia tivesse exatamente 86400 segundos, e isso
importa para `EXTRACT`/round-trip fiel mesmo este servidor não fazendo
aritmética de fuso horário com horário de verão.

Tipo novo `Type_interval=30` (`Type_max` sobe para 31) -- **só soma o
próximo número livre**, nenhum tipo anterior foi renumerado, seguindo a
regra do próprio cabeçalho do enum agora que subspace/observium têm
catálogo real em produção. Camadas:

- **Núcleo** (`dbtime.h`/`dbtime_sql.inc`, independente do executor SQL,
  mesmo critério do codec de TIME): `Tsql_interval_parse_value`/
  `Tsql_interval_format_value` convertem texto ↔ (meses,dias,micros).
  Aceita os mesmos pares "quantidade unidade" do literal composto do
  operador `+`/`-` (ver seção acima) e o sufixo `ago`, mas com
  microssegundo **cheio** no componente `HH:MM:SS.frac` -- a truncagem
  em segundo inteiro só se aplica à aritmética de data (limitação do
  `epoch` em segundos, documentada acima), não ao armazenamento.
- **`Tvar_fromchar`/`Tvar_tochar`** (dbvar.c): ramo dedicado para
  `Type_interval`, mesmo padrão do `TVAR_SQL_TIME`.
- **DDL** (`Tsql_schema_type`, dbsql.c): `interval` só é aceito no
  dialeto PostgreSQL -- MariaDB não tem esse tipo (ali `INTERVAL` é só o
  operador de data), e fingir aceitação no dialeto MySQL simularia uma
  compatibilidade que não existe de verdade no MariaDB real.
- **Exibição** (`My_sqltype`/mymeta.c, `Pg_sqltype`/pgmeta.c): mostra
  `interval` nos dois protocolos, incluindo `information_schema.columns`
  do lado PostgreSQL (que reaproveita `My_sqltype` -- ver achado da
  rodada de FLOAT/CHAR).
- **Fio** (`srvwire.h`/`srvwire.c`, `pgwire.c`, `mywire.c`): `Srv_type_interval`
  novo no classificador neutro; PostgreSQL sempre recebe OID **1186**
  (mesmo OID que a duração do MariaDB já usava); MySQL recebe o mesmo
  código de wire que TEXT (`My_type_blob`) -- o valor chega como a
  string formatada, nunca em binário. **Sem codificação binária**: o
  interruptor que decide formato binário por coluna (`Pg_time_binary`)
  só conhece `Srv_type_time`/`Srv_type_duration`; `Srv_type_interval`
  fica de fora de propósito, então o protocolo estendido do PostgreSQL
  sempre devolve texto para esta coluna, nunca o formato binário de 16
  bytes que o `libpq` esperaria.

Conferido EXATO contra PostgreSQL 17 real (`root@subspace`) com 3 valores
compostos (ano+mês+dia+hora, `ago` com sinal já negativo, minutos puros)
inseridos e lidos de volta -- byte a byte idênticos, incluindo a
abreviação "mons" na saída. Testado também lendo a MESMA tabela pelo
protocolo MySQL (mesma engine, mesmo dado): valores idênticos,
`information_schema` mostra `interval` nos dois. sqlcheck/pgcheck/
dumpcheck/timecodeccheck/timewirecheck/dialetocheck/jdbccheck sem falhas
novas.

**Escopo ainda limitado:**

- `CAST(texto AS INTERVAL)`/`texto::interval` como expressão (fora de um
  INSERT/coluna já tipada) ainda não passa por este codec -- cai num
  caminho de CAST genérico que apenas devolve a string sem validar; não
  é suporte real e não deve ser usado como prova de que o CAST existe.
- Formatos ISO 8601 (`P1DT4H`) e qualificador de campo
  (`INTERVAL '1-2' YEAR TO MONTH`) não são aceitos, nem na entrada de
  coluna nem no operador.
- Quantidade fracionária por unidade (`'1.5 days'`) não é aceita -- só
  inteiros, nos dois usos (coluna e operador de data).
- Sem codificação binária no protocolo estendido do PostgreSQL (ver
  acima); sempre texto.
- `EXTRACT`, comparação, ordenação e aritmética INTERVAL+INTERVAL ou
  INTERVAL+TIME ainda não foram auditados para o tipo de coluna novo --
  só entrada/saída/metadado. `pg_typeof()` também não existe neste
  servidor (função ausente, não relacionada a esta mudança).

## TIME WITH TIME ZONE, mesma sessão

`CREATE TABLE x (t time with time zone)` e `time(p) with time zone`
(precisão 0..6, padrão 6) funcionam no dialeto PostgreSQL; MySQL/MariaDB
continua recusando com a mesma mensagem de antes (`TIME WITH TIME ZONE
is not supported`), porque o MariaDB real também não tem esse tipo --
igual à decisão do INTERVAL, aceitar ali fingiria uma compatibilidade que
não existe.

Diferente de `TIMESTAMP WITH/WITHOUT TIME ZONE` (que o servidor já
aceitava): ali o fuso é absorvido e descartado no DDL, porque não há
fuso por linha guardado para TIMESTAMP e o `pg_dump` já escreve os
valores no fuso da sessão. `TIME WITH TIME ZONE` não pode fazer o mesmo
-- sem uma DATA para converter para UTC, o deslocamento declarado tem
de viajar COM o valor. Tipo físico próprio `Type_timetz=31` (`Type_max`
sobe para 32, mesma regra de só somar), struct `Ttimetz`
(`include/dbtypes.h`, microssegundos + deslocamento em segundos a leste
de UTC, 16 bytes por alinhamento). Núcleo `Tsql_timetz_parse_value`/
`Tsql_timetz_format_value` (dbtime.h/dbtime_sql.inc, independente do
executor SQL) delega a parte de hora para `Tsql_time_parse_value` em
modo PostgreSQL -- aceita o mesmo AM/PM da seção acima -- e separa o
fuso lendo do fim do texto: sufixo `[+-]HH[:MM[:SS]]` ou `Z`; sem fuso
declarado assume UTC (não há `TimeZone` de sessão configurável aqui).
Saída no mesmo estilo do PostgreSQL: `-08` para deslocamento de hora
cheia, `-08:30`/`-08:30:15` só quando há minuto/segundo.

De caminho, achado e corrigido um bug na função criada para o INTERVAL
nesta mesma sessão (`My_is_columns`/`information_schema.columns`, lado
PostgreSQL): o corte de "(N)" para obter DATA_TYPE a partir de
COLUMN_TYPE cortava a partir do PRIMEIRO `(` até o fim da string --
certo para `varchar(20)`→`varchar`, errado para `time(3) with time
zone`, que perdia " with time zone" inteiro (sobrava só "time"). Agora
remove só o trecho `(N)` de onde ele estiver, preservando o que vem
depois; conferido que `time with time zone` aparece certo em
DATA_TYPE com e sem precisão declarada, batendo com PostgreSQL 17 real.

Conferido EXATO contra PostgreSQL 17 real (`root@subspace`) com
`04:05:06.789-08` em `time with time zone` e `time(3) with time zone` --
byte a byte idênticos. Lido também pelo protocolo MySQL sobre a mesma
tabela. OID do protocolo estendido do PostgreSQL fixo em **1266**
(`Srv_type_timetz` novo, mesmo padrão do INTERVAL); MySQL degrau para o
código de wire de TEXT; sem codificação binária nos dois protocolos
(mesma limitação do INTERVAL, mesmo motivo). sqlcheck/pgcheck/dumpcheck/
timecodeccheck/timewirecheck/dialetocheck/check sem falhas novas.

**Escopo ainda limitado:** sem `CAST`/entrada independente fora de
INSERT; sem `EXTRACT`/comparação/ordenação auditados para o tipo novo;
sem conversão entre `TIME WITH TIME ZONE` e `TIME`/`TIMESTAMP WITH TIME
ZONE`.

## ALTER: alargar precisão de TIME e TIME WITH TIME ZONE, mesma sessão

`ALTER TABLE ... MODIFY/CHANGE col TIME(N)` (MySQL) e `ALTER TABLE ...
ALTER COLUMN col TYPE time(N) [with time zone]` (PostgreSQL) agora
funcionam quando N é **maior ou igual** à precisão atual -- alargar
(`TIME(0)` → `TIME(6)`), não estreitar. Antes desta mudança, `ALTER`
recusava qualquer mudança de precisão em TIME (e em qualquer outro tipo
que dependesse de `Tdb_migrate_convert_native` para decidir se copia o
valor cru ou exige conversão): a checagem via `Types[].numeric` exige
`.dec` idêntico para aceitar cópia direta, e o `.dec` de TIME é o
marcador de dialeto+precisão (32..54), não uma escala real.

**Por que só alargar:** o valor gravado de TIME é sempre microssegundo
inteiro de 64 bits, e a precisão declarada só decide quantos dígitos
fracionários são aceitos/mostrados -- o byte a byte já gravado continua
válido ao alargar (linhas antigas simplesmente não usam os dígitos
extra). Estreitar (`TIME(6)`→`TIME(0)`) exigiria arredondar valores já
gravados -- perda de dado real -- e continua recusado com a mesma
mensagem de antes (`MODIFY exige conversao de tipo ainda nao
suportada`).

**Bug real encontrado e corrigido no caminho:** `Tvar_move` (dbvar.c),
usado por TODO o motor de migração de esquema para copiar o valor de
uma linha existente durante um `ALTER`, tinha um ramo genérico que trata
`.dec` como CASAS DECIMAIS de escala sempre que `Types[tipo].numeric` é
verdadeiro -- verdadeiro para `Type_long`, o tipo físico de TIME. Uma
tentativa real de alargar `TIME(0)` para `TIME(3)` **zerava a linha
existente** (`10:20:30` virava `00:00:00.000`): o marcador de TIME
(32..54) era interpretado como uma escala absurda e o valor saía
descartado no meio do caminho. Corrigido com um atalho que copia o
microssegundo cru direto quando os dois lados são TIME (`TVAR_SQL_TIME`,
mesmo dialeto) ou os dois são `TIME WITH TIME ZONE`, antes de chegar no
ramo numérico genérico. Esse bug era LATENTE antes desta sessão -- nenhum
caminho existente antes do ALTER de precisão chamava `Tvar_move` entre
dois campos TIME com `.dec` diferente.

Testado nos dois dialetos, `MODIFY`/`CHANGE`/`ALTER COLUMN TYPE`, com
`TIME` e `TIME WITH TIME ZONE`, confirmando que o valor da linha
existente sobrevive ao alargamento e que estreitar continua
corretamente recusado. sqlcheck/pgcheck/dumpcheck/timecodeccheck/
timewirecheck/dialetocheck/check/jdbccheck sem falhas novas.

**Escopo ainda limitado:** estreitar precisão continua fora (exigiria
arredondar dado já gravado, uma transformação de valor, não uma cópia
crua); mudar entre `TIME`/`TIME WITH TIME ZONE`, ou entre `INTERVAL` e
qualquer outro tipo, ainda não passa por `Tdb_migrate_convert_native` --
só a evolução de precisão dentro do MESMO tipo físico foi tratada.

## Dump cruzado: dois bugs reais encontrados no INTERVAL, mesma sessão

Testado com `pg_dump`/`psql`/`mysqldump` reais (não só a suíte local)
contra uma tabela com `TIME(3)`, `TIME(2) WITH TIME ZONE` e `INTERVAL`.
`pg_dump` (esquema + `--data-only` + ida e volta completa num banco
novo) e `COPY ... TO/FROM stdin` funcionam e preservam os três tipos. No
processo, dois bugs reais no INTERVAL, nenhum deles no TIME/TIMETZ:

1. **"mons" não era aceito.** O PostgreSQL real escreve o componente de
   mês do INTERVAL abreviado ("1 year 2 **mons** 3 days"), nunca por
   extenso -- é o que `pg_dump`/`COPY TO` devolvem. `sqlinterval_unit`
   (a tradução de unidade do literal composto, dbtime_sql.inc) só
   reconhecia "month"/"months" por prefixo, e prefixo de 5 letras não
   casa com "mons" (diverge na 4ª letra). Um dump do PRÓPRIO servidor
   não voltava a entrar nele mesmo. Corrigido reescrevendo a tabela de
   unidades com todos os sinônimos que o PostgreSQL real aceita
   (conferidos um a um contra ele: `mon`/`mons`, `yr`/`yrs`/`y`,
   `hr`/`hrs`/`h`, `min`/`mins`/`m`, `sec`/`secs`/`s`, `w`, `d`,
   `quarter(s)`, `millisecond(s)`/`ms`, `microsecond(s)`/`us`) -- por
   comparação exata, não mais por prefixo.

2. **Literal inválido gravava ZERO em silêncio, sem erro.** O
   `INSERT`/`UPDATE` de valor por texto sempre chamou
   `Tvar_fromchar` sem checar o retorno para os tipos novos: só
   `TIME`/`DATE`/`DATETIME` tinham uma rede de segurança própria
   (comentário no código já registrava esse defeito para eles antes,
   corrigido em rodada anterior). `INTERVAL`/`TIMETZ` caíam no mesmo
   buraco que TIME/DATE tinham -- e foi exatamente o bug 1 que revelou
   isto: `'1 year 2 mons 3 days'` (unidade não reconhecida) inseria
   `00:00:00` sem aviso nenhum, `INSERT 0 1` de sucesso. Corrigido
   checando o retorno de `Tvar_fromchar` para os dois tipos e recusando
   a linha (mesma convenção 1292 que TIME/DATE já usam).

Achado batendo os dois numa MESMA correção: o bug 2 escondia o bug 1 --
sem a checagem de retorno, um "mons" não reconhecido nunca dava sinal de
vida, só dado errado silencioso. `mysqldump` de uma tabela com
`INTERVAL`/`TIME WITH TIME ZONE` gera `CREATE TABLE` com esses nomes de
tipo (não existem no MariaDB real) -- restaurar essa saída via
protocolo MySQL falha limpo com a mesma mensagem de recusa do DDL
(`TIME WITH TIME ZONE is not supported`), comportamento esperado dado
que esses tipos são deliberadamente só do dialeto PostgreSQL, não uma
regressão.

sqlcheck/pgcheck/dumpcheck/timecodeccheck/timewirecheck/dialetocheck
sem falhas novas.

## Uso mais amplo de INTERVAL/TIMETZ: `WHERE`/`NULL`/`ORDER BY` conferidos, comparação entre unidades ainda não

Testado além de entrada/saída simples: `WHERE col IS NULL`/`IS NOT
NULL`, `WHERE col = 'literal'`, e `ORDER BY` de INTERVAL e TIMETZ --
todos corretos, inclusive `NULL` nos dois tipos.

**Gap real encontrado, não corrigido nesta sessão:** comparação entre
`INTERVAL`s que misturam unidades diferentes segue o texto formatado
(equivalente a `strcmp`), não o valor "justificado" que o PostgreSQL
real usa para decidir ordem/igualdade. Exemplos medidos contra
PostgreSQL 17 real:

- `'1 day'::interval = '24:00:00'::interval` -- PostgreSQL real: `t`
  (justifica 1 dia como 24 horas para comparar). Este servidor: `f`
  (compara o texto "1 day" contra "24:00:00", que é literalmente
  diferente).
- `ORDER BY` de `-1 day, 1 day, 1 month, 3 days` -- PostgreSQL real:
  `-1 day, 1 day, 3 days, 1 month` (justifica 1 mês como ~30 dias, que
  é maior que 3 dias). Este servidor: `-1 day, 1 day, 1 month, 3 days`
  (ordem alfabética do texto: "-1 day" < "1 day" < "1 mon" < "3 days").

**Por que não é um ajuste pequeno:** `sql_val_cmp` (dbsql.c), o
comparador central usado por `WHERE`/`ORDER BY`/`MIN`/`MAX`/`DISTINCT`,
já tem um caso especial para TIME (`SQLV_TIME`, um marcador de valor
PRÓPRIO que carrega o inteiro de microssegundos, não texto) -- é
exatamente esse padrão que INTERVAL precisaria repetir para comparar
certo, mas `SQLV_TIME` sozinho aparece em mais de uma dezena de pontos
do avaliador (cast, formatação, `MIN`/`MAX`, coerção, `GROUP BY`...).
Fazer o mesmo para INTERVAL é uma mudança de arquitetura no avaliador de
expressões, não uma correção pontual como as desta sessão -- hoje uma
coluna INTERVAL, ao entrar numa comparação, já chega como TEXTO
formatado (`Tvar_tochar`), então o comparador nunca vê os três
componentes separados.

**O que segue correto mesmo sem essa comparação "justificada":**
igualdade/ordenação DENTRO da mesma combinação de unidades (dois
`INTERVAL` só em dias, ou só em `HH:MM:SS`) bate exatamente, porque o
texto formatado nesses casos já é diretamente comparável. Divergência só
aparece cruzando MESES com DIAS/horas, ou formas equivalentes escritas
diferente (`'1 day'` vs `'24:00:00'`).

## Comparação "justificada" de INTERVAL implementada, e um segundo bug estrutural corrigido no caminho

Implementado o valor "justificado" que o PostgreSQL real usa para
`=`/`<`/`>`/`ORDER BY` de INTERVAL (mês vira ~30 dias, dia vira 24 horas,
só para efeito de comparação -- não muda o valor armazenado nem o
exibido). Conferido EXATO contra PostgreSQL 17 real depois da correção:
`'1 day'::interval = '24:00:00'::interval` e a ordem
`-1 day, 1 day, 3 days, 1 month` batem agora.

**Três camadas precisaram do mesmo tratamento, cada uma com sua própria
representação de valor -- e foi só testando `WHERE`/`ORDER BY` de
verdade que as três apareceram:**

1. `sql_val_cmp`/`Tsql_val` (avaliador de expressões, dbsql.c): tag nova
   `SQLV_INTERVAL`, populada em `sql_val_de_col` a partir de `Tinterval`,
   comparada via `sql_val_as_dec` com o valor justificado (mesmo caminho
   que `SQLV_TIME` já usava).
2. **Bug estrutural real em `Tvar_compare`** (dbvar.c) -- o comparador
   usado pelo atalho de `WHERE`, não pela árvore de expressões: o
   `memcmp` genérico usa `v->f.size` como largura em bytes, mas
   INTERVAL/TIMETZ deixam `.size` no valor BASE (1, convenção que
   `Type_double` e outros tipos "numéricos" já usavam) e a largura real
   mora em `Types[tipo].size` (16). Um `memcmp` de 1 byte só comparava o
   primeiro byte de `Tinterval.months`/`Ttimetz.micros` -- **qualquer
   `INTERVAL` com meses=0 "empatava" com qualquer outro de meses=0**,
   dias e microssegundos completamente ignorados. Sintoma medido:
   `WHERE iv = '24:00:00'` devolvia 4 de 5 linhas da tabela de teste,
   incluindo `'3 days'` e `'-1 day'`, que não têm nada a ver. Só
   aparecia em `WHERE`/`ORDER BY` -- o `SELECT`/`INSERT` direto (que não
   passa por este comparador) sempre esteve certo, e foi por isso que
   passou despercebido até agora.
3. **Terceiro caminho, para `ORDER BY`**: a classificação
   `sql_sort_num[k]` (dbsql.c) usa `v->numeric` da tabela de tipos para
   decidir se a coluna ordena pelo `.i`/`.u` direto ou pelo texto
   formatado -- e INTERVAL/TIMETZ são `numeric=False` de propósito (ver
   item 2 acima e o comentário em `Tvar_move` de uma correção anterior
   desta sessão). Sem entrar na exceção, `ORDER BY` de INTERVAL caía no
   texto formatado (`SQL_SORT_TXT`), a mesma ordem alfabética errada já
   documentada antes desta correção.

`Type_timetz` recebeu o mesmo tratamento em `Tvar_compare` (comparação
correta, sem depender mais do `.size` errado), mas **não** tenta
reproduzir a semântica "por UTC" do PostgreSQL real: medido contra ele,
a comparação de TIMETZ lá é notoriamente inconsistente mesmo dentro do
próprio PostgreSQL (`'10:00:00+00'::timetz = '11:00:00+01'::timetz`,
mesmo instante UTC, dá `f` no PostgreSQL real) -- é um dos motivos do
tipo ser desencorajado até na documentação oficial. Este servidor
compara hora local primeiro e deslocamento como desempate: ordem total
e consistente, só não bit a bit igual ao PostgreSQL nesse tipo
específico.

sqlcheck/pgcheck/dumpcheck/timecodeccheck/timewirecheck/dialetocheck/
check/jdbccheck sem falhas novas. O bug 2 (estrutural, em código
compartilhado por qualquer tipo não-numérico de tamanho fixo) não tinha
como afetar tipos existentes: todos os que passam por aquele `memcmp`
hoje já declaram `.size` em bytes reais.

**`MIN`/`MAX` de INTERVAL/TIMETZ, corrigido.** A causa NÃO era o
acumulador numérico (`Tsql_agg.amin`/`amax`) como a investigação
inicial suspeitou -- é o acumulador de TEXTO que MIN/MAX já usa para
TIME (`sql_agg_txt_minmax`/`mintxt`/`maxtxt`, dbsql.c), com o mesmo
motivo: "o valor observável tem de sair FORMATADO, não como forma
interna compacta". Esse acumulador guarda a STRING vencedora (preserva
o valor original de verdade, ao contrário de um escalar comparável só),
mas comparava por `strcmp` -- exatamente o mesmo defeito documentado
acima para `WHERE`/`ORDER BY`, só que num QUARTO lugar do código.
`TVAR_SQL_TIME` já tinha uma exceção (usa `Tsql_time_parse_value` em
vez de `strcmp`); Type_interval e Type_timetz ganharam a mesma exceção,
com o valor "justificado" (INTERVAL) e "hora local primeiro, fuso como
desempate" (TIMETZ) -- os MESMOS critérios já usados em `Tvar_compare`.
Conferido: `MAX` de `{1 day, 3 days, 1 month}` agora dá `1 mon`, batendo
com PostgreSQL real, com e sem `GROUP BY`.

sqlcheck/pgcheck/dumpcheck/timecodeccheck/timewirecheck/dialetocheck/
check/jdbccheck sem falhas novas.

## 6º bug real: spam de log em produção, achado no deploy do 0.3.92

Logo depois do deploy real em `root@subspace`, o log do serviço mostrou:

```
dbvar.c(909): Tvar_flg_inputsize Type_interval iv type=30 size=64: not found
dbvar.c(909): Tvar_flg_inputsize Type_timetz tz type=31 size=40: not found
```

`Tvar_size()` (dbvar.c) tem um `switch(type)` para calcular a largura
de EXIBIÇÃO de cada tipo (`Tvar_flg_inputsize`); tipos não listados
caem no `default` e **logam uma linha por chamada** -- o mesmo defeito
que `Type_times`/`Type_double` já tinham antes de ganhar seus próprios
`case` (comentário no código já registrava isso: "um blob de dump
gerava uma linha de log por registro"). `Type_interval`/`Type_timetz`
nunca ganharam o `case` -- toda consulta que toca essas colunas gerava
uma linha de log. Não corrompia dado nem dava resultado errado (por
isso as suítes não pegaram), mas encheria o log de produção em uso
real. Corrigido com um `case` vazio, mirando exatamente o padrão que
`Type_times`/`Type_double` já usavam. Achado só depois de instalar de
verdade em produção e olhar o log -- as suítes automatizadas não
observam o journal do serviço. (O `64/40` citado aqui na origem do
achado NÃO estava certo -- ver a seção seguinte.)

sqlcheck/pgcheck/dumpcheck/timecodeccheck/timewirecheck/dialetocheck
sem falhas novas.

Continua pendente, sem trabalho iniciado nesta sessão: o resto da
gramática de entrada do PostgreSQL fora do AM/PM (o restante ainda não
foi comparado com a referência real).

## 7º e 8º bugs reais: `inputsize` de INTERVAL curto por 3 bytes, e duas faixas sem checagem

Pergunta direta do usuário depois do deploy do 0.3.93: "mas o comprimento
dos tipos são 40 e 64 bytes mesmo?" -- motivo para reverificar em vez de
aceitar os valores que já estavam na tabela.

Medido com um programa C que replica exatamente `Tsql_interval_format_value`
(não uma estimativa): com `months=INT32_MIN`, `days=INT32_MIN`,
`micros=INT64_MIN` simultâneos, a saída é

```
-178956970 years -8 mons -2147483648 days -2562047788:00:54.775808
```

66 caracteres, **67 bytes com o terminador** -- 3 a mais que o
`Types[Type_interval].inputsize=64` então em uso. `Tvar_tochar` também
tinha esse `64` duplicado como literal na chamada de
`Tsql_interval_format_value`, sem ler da tabela. Corrigido: `inputsize`
subiu para 72 (67 medido + folga), e `Tvar_tochar` passou a ler
`Types[Type_interval].inputsize`/`Types[Type_timetz].inputsize` em vez do
literal duplicado (DRY). Para TIMETZ o valor medido é 24+1=25 bytes
(`"24:00:00.000000-15:59:59"`), dentro do `inputsize=40` já existente --
esse ficou confirmado correto, não mudou.

Só que o pior caso do INTERVAL descrito acima (todos os três campos no
limite simultaneamente) **não é alcançável por este parser** -- e
descobrir isso revelou dois defeitos reais adicionais:

- `sqlinterval_unit()` (dbtime_sql.inc) multiplicava a quantidade digitada
  pela constante da unidade (`q*12` para anos, `q*3600000000L` para horas
  etc.) sem checar overflow de `Tint`/`Tlong` -- um valor patológico como
  `'99999999999 years'` estourava em silêncio (comportamento indefinido em
  C). Corrigido com `__builtin_mul_overflow`/limites explícitos de
  `INT32_MIN..INT32_MAX`, recusando (mesmo contrato de unidade
  desconhecida) em vez de devolver lixo -- confirmado contra PostgreSQL
  real que faz o mesmo ("valor do campo interval fora do intervalo").
  `Tsql_interval_parse_value()` também ganhou checagem na SOMA entre
  termos (`-178956970 years -8 mons ...` agora é corretamente RECUSADO
  por overflow de meses, do mesmo jeito que o PostgreSQL real recusa a
  mesma combinação).
- `Tsql_timetz_parse_value()` (dbtime_sql.inc) calculava o deslocamento de
  fuso (`tz=sign*(zh*3600+zm*60+zs)`) sem validar a faixa. PostgreSQL real
  tem limite exato ±15:59:59 (confirmado por teste: `+15:59:59` aceito,
  `+16:00:00` recusado). Corrigido com a mesma checagem, na mesma ordem
  (checar `zh>15` ANTES de multiplicar, pra não estourar `Tlong` com um
  `zh` patológico vindo de `strtol` sem limite).

Verificado depois da correção, via `psql` real contra um servidor local
recompilado: `-2562047788:00:54.775807` aceito (limite exato de
`INT64_MAX` microssegundos), `-2562047788:00:54.775808` recusado --
IDÊNTICO ao comportamento medido no PostgreSQL 17 real do subspace (o
`.775808` também é sintaxe inválida lá, mesma mensagem de limite). Fuso
`+16:00:00` recusado, `+15:59:59` aceito, igual ao PG real. `'2 mons'`
(abreviação do próprio PG) continua aceito e reimprime `2 mons`. Log do
serviço sem nenhuma linha nova depois dessas inserções.

sqlcheck (788/788), dialetocheck (502/506, as mesmas 4 divergências
pré-existentes e não relacionadas), timecodeccheck (7063/7063) sem
falhas novas. `make check` não rodou nesta rodada -- aponta para o
dbroot local de produção (`/var/lib/schipmyserver`, sem permissão como
usuário não-root), problema de ambiente não relacionado a este código.

## Tipo novo: `Type_timestamp` -- TIMESTAMP/DATETIME com fração real + TIMESTAMPTZ

Pedido do usuário: enumerar os tipos temporais existentes revelou que
`Type_time`/`Type_times` (DATETIME/TIMESTAMP) não têm fração de segundo
nem fuso -- `TIMESTAMP(6)`/`WITH TIME ZONE` eram aceitos no DDL e
**descartados**. Usuário pediu compatibilidade máxima com o DDL
especificado, com solução de baixo consumo/rápida, e confirmou dois
pontos de escopo: (1) o tipo novo é o alvo de **todo** `DATETIME`/
`TIMESTAMP` criado a partir de agora, mesmo sem precisão declarada --
colunas já existentes em produção continuam `Type_time`/`Type_times`,
intocadas; (2) TIMESTAMPTZ entra na mesma rodada, sabendo que não há
fuso de sessão real (`SET TIME ZONE` é *no-op*) -- entrada honra offset
explícito no literal, saída é sempre UTC.

**Representação**: `int64` microssegundos desde o epoch Unix (UTC), 8
bytes, sem struct nova -- `Type_timestamp` (enum 32, aditivo, nunca
renumerando os anteriores). Precisão (0-6) e "é TIMESTAMPTZ" viajam em
`f.dec` (marcador base 16, `TVAR_TIMESTAMP_TZ`/`TVAR_TIMESTAMP_PRECISION`
em `dbvar.h`) porque `s_field.index` está com os 16 bits totalmente
ocupados -- não havia bit livre como o `Fl` que FLOAT usou.
`numeric=False` de propósito (protege contra o atalho genérico "dois
numeric comparam como Tlong cru" comparar por acidente um
`Type_timestamp` com um `Type_time` antigo -- escalas incompatíveis),
mas com ramos dedicados em `Tvar_compare`/`Tvar_move` que custam o mesmo
que um compare numérico puro (`a>b`/`a<b` de um `int64`).

**Dois bugs latentes reais encontrados e corrigidos ANTES de existirem
em produção** (achados por um agente de planejamento que leu o código
de verdade, não só por teste manual):

1. `Tkey_signof` (dbschip.c) só concede o flip de sinal de índice
   (`Tkey_sign_int`) a tipos com `numeric<0` -- como `Type_timestamp` é
   `numeric=False` de propósito, um índice sobre a coluna faria TODO
   valor negativo (datas antes de 1970) ordenar DEPOIS de todo valor
   positivo. Corrigido com um `case` próprio, mesmo padrão que
   `Type_double` já usa. Confirmado com teste real: índice sobre coluna
   `timestamp`, linhas em 1900/1969/2024, `WHERE ts > '1950-01-01'` via
   índice devolve a ordem certa.
2. `Tvar_compare` tem um atalho `memcmp` genérico que dispara
   exatamente no caso mais comum (duas colunas `Type_timestamp` com o
   mesmo `.dec`) -- `memcmp` byte a byte não ordena um `int64` com
   sinal. Ramo dedicado antes do atalho, mesmo padrão de
   `Type_interval`/`Type_timetz`.

Também corrigido, achado pelo mesmo agente: os **três** lugares que
aplicam `CURRENT_TIMESTAMP`/`ON UPDATE CURRENT_TIMESTAMP`
(`Tfile_initrec` em dbschip.c; backfill de `ALTER...ADD COLUMN
...DEFAULT`; `ON UPDATE` em UPDATE, os dois em dbsql.c) usavam
`localtime_r`+`strftime`+parse assumindo texto local -- para
`Type_timestamp` (definido como UTC) isso corromperia o valor pelo
fuso do SO do servidor. Corrigido escrevendo o `int64` UTC direto
(`time(NULL)*1000000L`), sem round-trip de texto -- também mais rápido.
Confirmado com o processo do servidor rodando `TZ=America/Sao_Paulo`
(UTC-3): `CURRENT_TIMESTAMP` grava o instante certo (bate com `date
-u`), não a hora local deslocada.

**Regressão de compatibilidade evitada, decidida com o usuário antes de
codar**: com a regra "todo DATETIME novo usa o tipo novo", um `ALTER
TABLE ... MODIFY/CHANGE COLUMN` que só reafirma `DATETIME` pelado (sem
precisão/tz -- idioma comum de `mysqldump`/Django/Laravel para só mudar
`NOT NULL`/`DEFAULT`) sobre uma coluna já `Type_time` tentaria migrar
para o tipo novo -- migração de dado antigo é recusada de propósito
nesta rodada. Usuário confirmou preservar o tipo legado nesse caso
(dialeto MySQL, `.dec==0` -- precisão "pelada" default já é 0, igual ao
que o tipo antigo oferece; no PG a precisão default é 6, então a
recusa normal continua valendo lá, de propósito). Confirmado com
teste real: binário antigo cria `DATETIME` legado, binário novo sobre
o mesmo catálogo aceita `MODIFY ts datetime NOT NULL` (pelado,
preserva) e recusa `MODIFY ts datetime(3) NOT NULL` (pede migração,
"MODIFY exige conversao de tipo ainda nao suportada").

`TIMESTAMP` ↔ `TIMESTAMPTZ` (mesmo layout físico exato) e alargamento
de precisão (0→6) permitidos nativamente em `Tdb_migrate_convert_native`
(dbschema.c), sem reescrever a tabela -- confirmado com o usuário.

**Arredondamento, não truncamento** (achado testando contra PostgreSQL
17 real, subspace): `'...30.999999'::timestamp(3)` vira `...31` (o
segundo carrega) no PG real; a primeira versão do codec só truncava.
Corrigido arredondando o `int64` inteiro (não só a fração) ao quantum
da precisão declarada -- o carry se propaga sozinho por segundo/minuto/
hora/dia, é só aritmética de inteiro. Formatação também passou a
aparar zeros à direita da fração e a omitir o ponto quando a fração
arredonda para zero, igual ao PG real (`.1`, não `.100`; nada, não
`.000`). Confirmado byte a byte contra o PG real nos quatro casos
(`.999999`→carrega, `.100000`→`.1`, `.000000`→nada, `.123456`→`.123`).

Wire MySQL: `Srv_type_timestamptz` novo (distinto de `Srv_type_datetime`,
que `Type_timestamp` sem tz reaproveita) porque o sufixo `+00` do texto
formatado (sempre UTC, sempre exatos 3 bytes) não pode vazar para um
cliente MariaDB, que não espera offset num `DATETIME`. Corrigido
removendo o sufixo no wrapper `My_wire_result_row`/`_bin` (mywire.c),
ajustando só o COMPRIMENTO escrito, sem copiar o texto. Confirmado:
`SELECT ... tstz` via `mysql` client mostra sem sufixo; via `psql`
mostra `+00`.

Wire PostgreSQL: OID 1184 novo (`Pg_oid_timestamptz`); `#define`s
novos também para 1186 (`Pg_oid_interval`) e 1266 (`Pg_oid_timetz`),
que viviam como literais soltos. Mapa `pg_type[]` em pgmeta.c ganhou
`timetz` (gap pré-existente, nem o TIMETZ desta sessão anterior tinha
entrada) e `timestamptz`.

Apelidos de uma palavra (`timestamptz`, `timetz`) reconhecidos no DDL,
normalizados para o nome canônico antes do resto do parser -- sem
isso `col timestamptz` batia em "tipo SQL não suportado". Guard de
dialeto MySQL adicionado nos dois pontos (apelido de uma palavra E
forma longa `WITH TIME ZONE`), consistente com o que já existia para
INTERVAL/`TIME WITH TIME ZONE` -- MariaDB não tem nenhum dos dois.

Escopo deliberadamente deferido, documentado, não implementado: funções
de data (`DATE_ADD`/`EXTRACT`/`DATE_FORMAT`/`DATEDIFF`/`CAST(...AS
TIMESTAMP)`) continuam em `struct tm`/segundo inteiro e truncam a
fração a zero ao tocar o tipo novo -- mesma limitação já documentada
para INTERVAL. `CAST(x AS TIMESTAMP/DATETIME)` continua apontando para
`Type_times` (não migra), por consistência com essa mesma limitação --
confirmado que a inconsistência (CAST preservar fração enquanto
DATE_ADD a descarta) seria pior que manter os dois truncados.

sqlcheck (788/788), pgcheck (282/282), dialetocheck (502/506, mesmas 4
divergências pré-existentes), timecodeccheck (7063/7063), dumpcheck
sem falhas novas. Testado manualmente: fração/tz/pré-1970 via psql e
mysql client reais, índice sobre a coluna, MIN/MAX/ORDER BY através da
fronteira de 1970, MODIFY/CHANGE preservando tipo legado, fuso de
processo não-UTC, tudo confirmado byte a byte contra PostgreSQL 17
real via SSH (subspace) nos pontos de fronteira.

## TIMESTAMP do MySQL e `time_zone` de sessão

Até aqui DATETIME e TIMESTAMP eram o mesmo tipo e o catálogo mostrava sempre
`datetime`; `SET time_zone` era aceito e ignorado. Isso quebrava a migração por
mysqldump nos dois sentidos (o dump escreve TIMESTAMP em UTC depois de
`SET TIME_ZONE='+00:00'`) e o suporte a fusos do GLPI, que exige
`CONVERT_TZ` e colunas `timestamp`.

- **Marca na coluna**: bit 8 de `f.dec` em `Type_timestamp`
  (`TVAR_TIMESTAMP_MYSQL`, dbvar.h), posto só pelo DDL do dialeto MySQL para
  `TIMESTAMP`. O valor gravado é o instante UTC; a leitura e a escrita por texto
  (`Tvar_tochar`/`Tvar_fromchar`) convertem pelo fuso da sessão. Sem a marca,
  o tipo é DATETIME (hora de parede). O `timestamp` do PostgreSQL continua sem
  marca: é *without time zone*.
- **Fusos** (`dbtz.c`): leitor próprio de TZif (`/usr/share/zoneinfo`; SYSTEM é
  `/etc/localtime` ou `TZ`), cache de 32 zonas, busca binária nas transições e
  regra POSIX do rodapé depois da última. Não mexe no `TZ` do processo (logs).
  Conferido contra a glibc em ~2,6 milhões de instantes (`make timezonecheck`).
- **Sessão**: `SET time_zone` aceita `SYSTEM`, `'+HH:MM'` (-13:59..+14:00) e
  nomes IANA; zona desconhecida é o erro 1298. `@@time_zone` e
  `@@system_time_zone` refletem o real. O servidor aplica o fuso na engine em
  `Srv_engine_hooks`, antes de cada instrução.
- **Expressões**: a coluna TIMESTAMP entra na expressão já em hora local da
  sessão e sem a marca, como o MySQL a compara com literal, com DATETIME e nas
  funções. `NOW()`, `CURDATE()`, `CURTIME()`, `UNIX_TIMESTAMP()` e
  `FROM_UNIXTIME()` usam o fuso da sessão; `CONVERT_TZ()` é nova (zona
  desconhecida dá NULL).
- **Defaults** (`Tvar_set_now`, único para INSERT, ALTER ADD e ON UPDATE):
  TIMESTAMP recebe o instante; DATETIME passou a receber a hora local da sessão,
  como no MySQL -- antes gravava a hora UTC.
- **ALTER**: DATETIME↔TIMESTAMP deixou de ser cópia crua; o valor é convertido
  pelo fuso da sessão (`Tdb_migrate_copy_temporal`). O tipo legado
  `Type_time`/`Type_times` pode migrar para TIMESTAMP (via texto ISO; data zero
  vira NULL onde a coluna aceita). `MODIFY col DATETIME` sobre legado continua
  preservando o legado.
- **Catálogo e fio**: `information_schema` e `SHOW CREATE TABLE` mostram
  `timestamp`; `DATETIME_PRECISION` preenchido; o fio MySQL usa
  `MYSQL_TYPE_TIMESTAMP`.

Colunas existentes não mudam de comportamento até receberem `ALTER ...
TIMESTAMP`. Conversão de bases antigas: Observium tem as colunas TIMESTAMP em
`Type_time` legado, com hora local -- `ALTER` na sessão SYSTEM. O GLPI gravava
em UTC (PHP sem `date.timezone`) -- `ALTER` com `SET time_zone='+00:00'`.

## Trabalho restante

1. Ampliar funções temporais, coerções entre tipos e a cobertura de triggers e rotinas que atribuem TIME.
2. Cobrir integralmente ALTER/conversões, defaults dinâmicos, evolução da precisão e aceleração por índices.
3. Completar interval e dump cruzado entre dialetos, além da representação de duração já exposta.
4. Testar contra PostgreSQL real, completar sua gramática de entrada e testar dump/restauração e evolução do esquema.
5. Preparar a conversão dos campos legados a partir de declaração confiável do esquema. Um campo inteiro antigo não identifica sozinho se foi declarado TIME; valores já perdidos por conversões anteriores podem exigir restauração de fonte original.
6. Homologar operações do GLPI que usam horários. A instalação limpa de teste desta etapa terminou com 442 tabelas; a conferência caiu de 36 para 34 tabelas divergentes e não apontou diferenças de TIME. Continuam diferenças de FLOAT, CHAR e representação de JSON; o verificador ainda retorna código 2.

Esta etapa não substitui a matriz SQL de compat.18 nem a homologação do aplicativo. Os testes PostgreSQL do codec são locais; não houve comparação com um servidor PostgreSQL de referência nesta etapa.

Uma limitação adicional observada com libpq: a execução de várias instruções em uma única mensagem SQL simples precisa de auditoria própria. O teste temporal binário envia cada instrução separadamente; não valida esse recurso.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

