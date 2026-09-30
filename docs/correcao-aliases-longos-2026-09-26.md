> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Aliases longos e integridade UTF-8 dos cabeçalhos

26/09/2026 — `0.5.8~glpiaudit33`.

## Correções

O lexer aplicava o limite de 64 bytes dos identificadores armazenados também
aos aliases de resultado. Agora o parser reconhece esse caso somente na
posição de alias da lista SELECT. A validação de nomes de tabelas, campos e
referências continua ativa. Não houve aumento do limite físico dos nomes do
catálogo.

O buffer de alias em `Tsql_col` passa a comportar 255 bytes úteis. O corte do
cabeçalho respeita a fronteira UTF-8, reproduzindo o comportamento medido no
MariaDB 10.11: 256/257 caracteres ASCII viram 255 bytes de nome; 200 caracteres
`é` viram 127 caracteres, ou 254 bytes.

Outro buffer, usado pelos cabeçalhos de agregações, tinha apenas 48 bytes.
Ele cortava aliases válidos e podia enviar UTF-8 incompleto ao cliente. O
teste anterior reproduziu `UnicodeDecodeError` na leitura dos metadados,
seguido de perda de sincronismo na conexão. Esse buffer também foi ampliado.

`Tsql_col` é uma estrutura pública: foram feitos clean e recompilação completa
da biblioteca e do servidor. O pacote deve ser instalado como unidade; não
misturar bibliotecas desta versão com executáveis compilados com o header
anterior. O formato persistido dos dados/índices não mudou nesta etapa.

## Validação

- `test/alias_review.py`, executável por `make aliascheck`: **116 casos**,
  passando de **95 diferenças para zero** entre os pacotes instalados audit32
  e audit33. Inclui constantes, campos, expressões, agregações, aliases
  implícitos, strings, backticks escapados, UTF-8 e limites de comprimento.
- 114 comparações são estritas em dados, nomes/tipos do protocolo ou código
  de erro. Duas verificam somente que ambas as engines rejeitam nomes
  inválidos, pois seus códigos de erro já diferiam; o JSON declara
  `comparison: both_reject` e preserva os códigos.
- SQL: **851/0**. PostgreSQL: **333/0**, com uma divergência anteriormente
  declarada. groupstress: **288/0**, incluindo seis casos novos de cabeçalhos
  pelo callback nativo.
- ASan, UBSan com interrupção imediata e LeakSanitizer: **288/0**, sem
  diagnósticos, instrumentando dbsql, dbschema, dbflat, dbvar, dbschip e
  dbcollation.
- Auditoria geral: **358 casos**, agora **286 MATCH + 61 SAME_ERROR_CODE**.
  As três ocorrências REJECTS_VALID (`alias_65`, `alias_256`, `alias_257`)
  passaram a MATCH.

## Limites ainda abertos

Há **11 pendências** na auditoria geral: quatro de metadados, seis de recursos
ou limites de esquema e uma de warnings. Seus detalhes permanecem no JSON da
auditoria, sem classificar erros iguais como consultas suportadas.

Além disso, `ORDER BY` referenciando um alias acima de 64 bytes ainda recebe
1064, enquanto MariaDB aceita a consulta. A correção atual é do **rótulo de
saída**, não de todas as posições que podem referenciar aliases. Há reprodução
separada em `known-limit.json`; não se alega suporte completo a aliases longos
em ORDER/GROUP ou tabelas derivadas.

Esta alteração não fundamenta uma afirmação de ganho de desempenho da engine.

## Instalação e evidências

Laboratório: `10.100.2.53`; produção não alterada. Backup frio anterior:
`/var/backups/schipmyserver/glpi-before-alias33-20260926`, com pacote audit32
preservado no mesmo diretório pai. A cópia foi conferida por `diff -qr` antes
da instalação. Nenhuma migração de coluna é necessária para esta etapa.

Após instalar, o serviço ficou ativo; as cinco comparações de responsáveis
continuaram iguais, incluindo os 9.269 chamados. Os hashes dos nomes de
chamados e usuários coincidiram integralmente com MariaDB. CHECK TABLE retornou
OK nas quatro tabelas acompanhadas. O corpus permaneceu 9/11 (os dois EXPLAIN
já documentados) e as cinco consultas de benchmark retornaram dados iguais.

Evidências sintéticas e resumos de validação do GLPI:
correcao-aliases-longos-2026-09-26 (referência interna).

SHA256 do pacote audit33:
`c1a1d4e209b751f84e0c176ba13e3f6aa1863046d3a5ab04ad15f6b5595a46dc`.
