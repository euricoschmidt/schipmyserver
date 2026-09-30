> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# ORDER BY com aliases longos e DISTINCT com LIMIT

26/09/2026 — pacote `0.5.8~glpiaudit34`.

## Resultado e causas

Referências diretas a aliases longos em ORDER BY agora são resolvidas para a
coluna, expressão ou agregado correspondente da lista SELECT. Isso elimina
o limite registrado em `known-limit.json` na auditoria da audit33.

A comparação considera o token inteiro decodificado, inclusive backticks
escapados. Não aceita um identificador maior apenas porque seu prefixo
coincide com os 255 bytes de outro alias. Dois aliases com os mesmos primeiros
64 bytes continuam distintos. Quando o mesmo alias designa colunas diferentes,
retorna 1052, como MariaDB, em vez de escolher a primeira. Repetir o alias da
mesma coluna continua permitido.

SELECT sem FROM também aceita ORDER BY. As referências são validadas antes de
produzir a linha escalar: um nome inexistente não é simplesmente ignorado.
Os limites dos nomes físicos do catálogo permanecem iguais. Esta etapa não
modifica estruturas públicas nem o formato dos índices.

A matriz ampliada expôs ainda um defeito independente: o heap de top-N
retinha somente OFFSET+LIMIT linhas **antes** da deduplicação. Com os valores
`7,9,NULL,7`, `SELECT DISTINCT v ... ORDER BY v LIMIT 3` devolvia somente
`NULL,7`, descartando o 9. O atalho top-N agora fica desativado em DISTINCT;
a emissão já aplica deduplicação, OFFSET e LIMIT nessa ordem. A correção vale
também para aliases curtos ou sem alias.

## Verificações

- Matriz instalada final: **195 casos, zero diferenças**, incluindo nomes,
  tipos e dados de resultados. Cinco casos negativos comparam apenas a
  rejeição nas duas engines e registram os respectivos códigos de erro.
- Na comparação audit33 anterior, os 193 casos então existentes tinham
  **70 diferenças**. Os dois casos de ambiguidade foram adicionados depois;
  o resultado anterior foi preservado com seu tamanho original.
- Cobertura: ASC/DESC, NULL, LIMIT/OFFSET, segunda chave de ordenação,
  constantes, expressões na lista SELECT, agregados, DISTINCT, JOIN, UTF-8,
  aspas escapadas, prefixos coincidentes, nomes desconhecidos e ambiguidade.
- SQL: **851 verificações, zero falhas**. PostgreSQL: **333/0**, com uma
  divergência anteriormente declarada. groupstress: **298/0**.
- ASan/UBSan/LeakSanitizer: **298/0**, sem diagnósticos, instrumentando dbsql,
  dbschema, dbflat, dbvar, dbschip e dbcollation.
- Auditoria geral de 358 casos: **286 MATCH + 61 SAME_ERROR_CODE**; as
  **11 pendências** de metadados, recursos/limites de esquema e warnings
  continuam abertas. Os novos casos de ORDER/DISTINCT estão na matriz dedicada.

## Limites e desempenho

O escopo é a referência direta ao alias, como `ORDER BY alias DESC`.
Não se alega suporte completo a aliases longos dentro de expressões de
ORDER BY, GROUP BY, HAVING ou campos de tabelas derivadas.

DISTINCT com ordenação pode agora reter mais linhas para ordenar. Esse é o
custo de evitar a perda de resultados; uma futura otimização precisa aplicar
a identidade DISTINCT antes de limitar os candidatos. Não há alegação de
ganho de desempenho nesta etapa.

## Laboratório e evidências

Pacote instalado e ativo no laboratório `10.100.2.53`, com produção intacta. Backup
frio: `/var/backups/schipmyserver/glpi-before-order34-20260926`, conferido por
`diff -qr`; pacote audit33 preservado no diretório pai. Não há migração DDL
nesta atualização.

Após instalar: cinco comparações de responsáveis iguais, incluindo os 9.269
chamados; hashes integrais dos nomes de chamados/usuários iguais ao MariaDB;
CHECK TABLE OK nas quatro tabelas acompanhadas. Corpus real permanece 9/11,
com as duas divergências de EXPLAIN previamente declaradas; as cinco consultas
de benchmark continuam retornando dados iguais.

Evidências:
correcao-order-aliases-2026-09-26 (referência interna).

SHA256 do pacote:
`957f7e2401e152e1c49af9ef0fbd5a2791b7935d99b293ae32e5e868638ff005`.
