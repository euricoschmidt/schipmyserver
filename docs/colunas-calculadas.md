# Colunas calculadas

O motor aceita `[GENERATED ALWAYS] AS (expressão) VIRTUAL`, `STORED` e
`PERSISTENT` em `CREATE TABLE`, `ALTER TABLE ADD COLUMN`, `MODIFY` e `CHANGE`.
Sem modificador, a coluna é virtual. O recurso é definido pelo schema e não
depende de Fleet nem de opções experimentais.

```sql
CREATE TABLE exemplo (
    id INT PRIMARY KEY,
    quantidade INT,
    dobro INT GENERATED ALWAYS AS (quantidade * 2) STORED,
    descricao VARCHAR(80) AS (CONCAT('Quantidade: ', quantidade)) VIRTUAL,
    KEY busca_dobro (dobro)
);
INSERT INTO exemplo(id, quantidade) VALUES (1, 10);
ALTER TABLE exemplo MODIFY dobro INT AS (quantidade * 3) STORED;
```

As expressões usam as funções e os tipos já suportados pelo avaliador SQL.
Precisam ser determinísticas e locais à linha: consultas, agregações,
rotinas, variáveis de sessão, relógio, aleatoriedade e estado da conexão são
recusados. Uma expressão pode depender de uma coluna calculada anterior;
autorreferências, ciclos e dependências de colunas calculadas posteriores
são recusados. Aplicam-se os limites de expressões e de colunas do motor.
`UNIX_TIMESTAMP`, `FROM_UNIXTIME` e `CONVERT_TZ` também são recusadas porque
dependem de fuso da sessão ou de dados externos ao registro.

Colunas armazenadas são recalculadas após os gatilhos `BEFORE`, antes das
validações e da manutenção de índices. Gatilhos `AFTER` veem os valores
finais; rollback e savepoints restauram a linha e seus índices. Escritas
pela API C também recalculam os campos, impedindo valores arbitrários.
SQL aceita `DEFAULT` como valor da coluna; no dialeto MySQL, `NULL` também
representa o cálculo automático, compatível com dumps do MariaDB.
No modo MySQL não estrito, outros valores explícitos são ignorados com o
aviso 1906 e o cálculo prevalece, permitindo restaurar `mariadb-dump`.
No modo estrito, a atribuição explícita é recusada.
Uma coluna calculada não pode declarar `DEFAULT`, `AUTO_INCREMENT` ou
`ON UPDATE` próprios.

Os valores virtuais são avaliados nas leituras e na extração das chaves de
índice. Caudas de texto e binário ficam em memória, sem criar o `.var` da
coluna virtual. O formato atual da linha reserva o descritor físico com os
bytes de valor zerados; isso não equivale a remover esse espaço da linha.
O uso de memória temporária respeita `SCHIP_MEMORY_LIMIT`.

`ALTER TABLE` reconstrói os valores e índices antes de publicar a troca,
usando o journal de reconstrução existente. Remover uma dependência ainda
referenciada falha. Renomear uma coluna atualiza os identificadores nas
expressões, preservando literais e nomes de funções. `MODIFY`/`CHANGE` sem
`AS` convertem a coluna em comum e preservam os valores existentes.

O catálogo versionado `<tabela>.generated` pertence ao banco e deve ser
incluído nos backups e nas cópias Fleet. `SHOW CREATE TABLE`,
`SHOW COLUMNS` e os catálogos MySQL/PostgreSQL publicam a definição.
O `COPY` PostgreSQL sem lista omite as colunas calculadas; listas explícitas
continuam disponíveis para exportar seus valores.
O roundtrip automatizado cobre `mariadb-dump` com colunas armazenadas e
virtuais e `pg_dump` 17 com colunas armazenadas. A preservação do modo
virtual por versões antigas de clientes PostgreSQL não foi homologada.

## Integração e atualização

Não houve mudança de layout das estruturas públicas C. Executáveis antigos
continuam acessando bancos comuns. Com o runtime novo, um executável sem
o avaliador novo recusa abrir uma tabela calculada. Binários totalmente
estáticos antigos precisam ser religados antes de acessar essas raízes.
Programas C que abrirem bancos com essas tabelas devem ser religados com a versão
nova de `libschipsql.a`; se não chamarem SQL diretamente, use
`-Wl,--whole-archive -lschipsql -Wl,--no-whole-archive` junto às bibliotecas
habituais. O servidor já incorpora o avaliador.

Em Fleet, atualize servidor e bibliotecas de todos os membros antes de
introduzir o schema novo. Não misture avaliadores antigos e novos em
tabelas calculadas. Esta implementação ainda precisa ser incorporada a uma
versão oficial antes de qualquer implantação.

A instalação do suporte preserva as tabelas existentes. No Observium já
reparado, `domain_hash` continua sendo uma coluna comum mantida pelos gatilhos
de contorno. Sua conversão futura exige uma manutenção própria, com backup e
remoção desses gatilhos antes de introduzir a definição calculada; esta
implementação não modifica o banco de produção.

## Regressão

`make generatedcheck` usa somente raízes e servidores locais descartáveis.
Inclui o `stp_bridge` original da migração 503 do Observium, alterações da
migração 510, valores e índices, tipos, gatilhos, concorrência entre bancos,
reinício, redo, falhas de reconstrução e corrupção de catálogo, além da API C
e dos writesets. `GENERATED=1 AUTO=1 DDL=1 SCHIPMY_SYNC_ON_COMMIT=1 sh
test/fleet_local_check.sh build/schipmyserverd 23580` acrescenta colunas
calculadas ao cluster local de três membros.
`GENERATED=1 CASO=queda SCHIPMY_SYNC_ON_COMMIT=1 sh
test/fleet_copia_check.sh build/schipmyserverd 23620` valida também a
recuperação automática por cópia, os índices virtuais e a replicação de
novas escritas após a recuperação. `make writesetcheck writesetrecidcheck`
confere os caminhos lógico e físico já existentes de replicação.
O teste C abre ainda o banco em um processo novo, antes de executar qualquer
SQL, e valida a compilação e leitura de expressões com literais nesse estado.

Referência de semântica: [colunas calculadas do MariaDB](https://mariadb.com/docs/server/reference/sql-statements/data-definition/create/generated-columns).
