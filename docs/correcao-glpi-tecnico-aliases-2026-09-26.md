> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!-- Copyright (c) 1988 Eurico Schmidt. Proprietario e confidencial. -->

# GLPI: técnico atribuído confundido com solicitante

26/09/2026. Investigação da diferença apontada pelo usuário, usando
`tonne.linhares` como referência. Evidências (referência interna).

## Diagnóstico reproduzido

Na captura de produção (`10.100.2.171`), MariaDB do laboratório e Schip do
laboratório, os **23.669 vínculos** de `glpi_tickets_users` coincidiram
integralmente nos campos id, tickets_id, users_id, type e alternative_email.
Os **349 usuários** também coincidiram nos campos id, name, realname,
firstname, is_active e is_deleted. As 9.269 linhas de tickets têm duas
diferenças em date_mod, que não explicam a troca dos atores.

`tonne.linhares` é usuário 206 e aparece como solicitante (type=1), sem
vínculo de técnico (type=2) nessa captura. Exemplo: chamado **7375**, técnico
**ricardo.magela**, usuário 200. A busca isolada do vínculo e do nome do
técnico retornava corretamente em ambos os servidores.

O erro surgia quando a consulta encadeava os dois papéis:

```sql
SELECT t.id, r.name AS requester, a.name AS assigned
FROM glpi_tickets t
LEFT JOIN glpi_tickets_users rt
  ON rt.tickets_id=t.id AND rt.type=1
LEFT JOIN glpi_users r ON r.id=rt.users_id
LEFT JOIN glpi_tickets_users atp
  ON atp.tickets_id=t.id AND atp.type=2
LEFT JOIN glpi_users a ON a.id=atp.users_id
WHERE t.id=7375;
```

MariaDB devolvia ricardo.magela como técnico nas quatro linhas de
solicitantes. Schip devolvia cada solicitante também na coluna do técnico,
incluindo tonne.linhares. A variante com GROUP_CONCAT DISTINCT dos IDs,
como a geração de campos de usuários do SQLProvider do GLPI, apresentou
**6.615 chamados divergentes entre 9.269** antes da correção. Trata-se de
consulta reproduzida a partir do padrão do GLPI, não de uma captura visual
da página do usuário.

## Causa e alteração

`sql_self_prepare` abre imagens e cursores independentes para referências
repetidas da mesma tabela. Reapontava projeções e condições, mas atualizava
somente o campo de busca do próprio JOIN clonado. O JOIN seguinte ainda
usava um ponteiro para a imagem original de `glpi_tickets_users`.

Assim, `a.id=atp.users_id` fazia a sonda usando `rt.users_id`: a árvore
recebia o ID do solicitante e retornava corretamente esse usuário, embora
a consulta pedisse o técnico. É uma falha na preparação da chave pelo
executor de JOIN, não evidência de índice físico trocando IDs ou de
atribuição gravada incorretamente.

A correção reaponta ambos os lados das sondas de **todos os JOINs que
dependem do alias clonado**, usando os qualificadores já normalizados pelo
resolvedor. Não altera vínculos, nomes, estruturas persistidas nem ABI.

## Verificação

- Fixture mínima: **218 verificações, oito falhas antes; 218/0 depois**.
  Cobre as duas orientações do ON, duas ocorrências da tabela de vínculos
  e de usuários, solicitantes múltiplos, técnico ausente, chamado sem atores,
  filtro pelo técnico, ordenação e GROUP_CONCAT.
- SQL **851/0**; dialeto **506/506**; PostgreSQL **333/0**, com uma divergência
  previamente declarada.
- ASan/UBSan/LeakSanitizer **218/0**, sem diagnósticos e com
  `UBSAN_OPTIONS=halt_on_error=1`; dbsql, dbflat e dbvar instrumentados,
  demais bibliotecas normais.
- Pacote **0.5.8~glpiaudit13** instalado em contêiner isolado: teste pelo
  protocolo MySQL **8/0**, incluindo agregação dos IDs usados pela listagem.
- SHA-256: `597a5f3533ea277844604f53c3e81cf69873a6ae5b28746790cde340abd31dcb`.

Depois da instalação no laboratório, as cinco consultas diagnósticas
coincidiram com MariaDB. A agregação dos atores nos **9.269 chamados** passou
de **6.615 divergências para zero**; os hashes completos coincidem no arquivo
`depois.json`. O exemplo 7375 passou a retornar ricardo.magela como técnico
em todas as quatro linhas de solicitantes. Não foi necessário reindexar,
reimportar dados ou alterar o GLPI. O contêiner de validação foi removido.

CHECK TABLE de glpi_tickets_users e glpi_users retornou OK. O conjunto amplo
manteve os 12 cenários comparáveis iguais; o corpus manteve oito SELECTs
iguais e somente as divergências anteriores de collation/formato de EXPLAIN.
O caso group_state continua excluído por diferença de dados entre bases.

A produção foi consultada para comparação; seu software e seus dados não
foram alterados. As evidências persistidas contêm contagens, hashes e a
fixture sintética; não copiam o cadastro completo de usuários da produção.
