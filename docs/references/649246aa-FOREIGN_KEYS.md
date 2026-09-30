<!-- Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.
Documentacao proprietaria e confidencial. -->

# Foreign Keys com Pt/Lt estendido

O catalogo `sets/fkey` (`s_fkey`) continua sendo a fonte das constraints SQL.
As FKs de **uma coluna**, cujo destino possui **indice unico de uma coluna
inteira**, podem manter listas externas `.lkn`. Indices prefixados, chaves
compostas e destinos sem esse indice continuam no caminho SQL preexistente.
`s_index` continua descrevendo os indices; nao se converte chave de negocio
em recid no registro SQL.

Cada FK tem seu proprio descritor `Tfklink`. O mestre guarda head/tail por
recid fisico; o filho guarda somente next/prev. O pai e resolvido pelo indice
antes da alteracao e seu recid permanece na memoria da operacao. Isso permite
mais de uma FK entre as mesmas tabelas, nomes de constraint repetidos em
tabelas diferentes e autorreferencias. Uma FK SQL NULL fica fora da lista;
zero e um valor de chave valido.

## Ativacao e arquivos

CREATE TABLE e ALTER TABLE ADD FOREIGN KEY constroem as listas elegiveis
quando a verificacao de FKs esta ligada. DROP FOREIGN KEY/DROP CONSTRAINT
reconstroem os arquivos com a nova quantidade de slots. DROP TABLE remove os links que
envolvem a tabela; TRUNCATE os reconstroi. DDL reabre os descritores para nao
reter ponteiros para campos/indices substituidos. O restore reconstroi as
listas depois de carregar os registros.

Os arquivos usam o formato aditivo v3, sem alterar o registro flat nem os
flags Pt/Lt classicos:

```
<arquivo-tabela>.fk.s.lkn
<arquivo-tabela>.fk.m.lkn
```

Cada tabela tem no maximo dois arquivos e dois descritores, independentemente
da quantidade de FKs. O lado filho tem um slot por FK de saida; o lado pai,
um por FK recebida. Cada slot ocupa 16 bytes nos dois lados. O registro tem
largura fixa: `reclen = 16 * numero_de_slots`, e o endereco de um slot e
`cabecalho + (recid - 1) * reclen + slot * 16`. Autorreferencias usam os dois lados.

O cabecalho guarda versao, reclen, identidade das relacoes e geracao de cada
slot. Nao existe arquivo `.ready`. A geracao so e ativada quando os dados
dos dois lados estao completos; geracoes diferentes usam o caminho SQL.
Antes de publicar os novos arquivos, o rebuild invalida os mapas anteriores.
Arquivos temporarios sao sincronizados e renomeados; ao final, o diretorio
tambem e sincronizado. Uma interrupcao nao ativa pares parcialmente publicados.

Os sidecars v2 `.fk2_*` nao sao usados por esta versao. `fk-build` reconstroi
os vinculos pelo catalogo/indices e remove os `.lkn` e `.ready` v2 depois da
publicacao. Execute a migracao com todos os consumidores recompilados e os
processos da versao antiga parados. Os `.fk_<nome>.lkn` experimentais anteriores
a v2 tambem nao sao ativados.

Importacoes com `FOREIGN_KEY_CHECKS=0` continuam permitidas. Se uma escrita
nao encontra o pai, a lista e desativada de forma persistente. Depois de
carregar/corrigir os pais, execute `fk-build` para restabelecer a aceleracao.
O mesmo cuidado vale quando a API nativa altera/remove um pai sem executar
as acoes referenciais SQL: listas que ficaram inconsistentes sao desativadas.

## Reconstrucao

```sh
dbschip-admin -d meu_banco -o fk-build
dbschip-admin -d meu_banco -t minha_tabela -o fk-build
```

A selecao por tabela inclui **entrada e saida**: constraints em que ela e
pai ou filha. Repetir a reconstrucao nao duplica elos. O comando informa o
numero de constraints reconstruidas e retorna status 1 em falha. A API
equivalente e `Tdb_fkeys_linkbuild(db, tabela)`: NULL seleciona todas;
o retorno e a quantidade ou ERRO. Escritas pendentes numa transacao impedem
o rebuild, pois o journal ainda pode referenciar os handles antigos.

O rebuild serializa o DDL, trava os mapas e publica uma nova geracao de
esquema. Outros processos atualizam os handles antes de usa-los novamente.
Como os arquivos sao compartilhados, a publicacao tambem preserva e regrava
os slots ja ativos das outras relacoes; o contador informa as selecionadas.
DROP compacta a largura sem ativar constraints pendentes. ADD com checks
desligados reserva o slot, mas conserva a relacao no caminho SQL anterior.

## Execucao e integridade

INSERT resolve a chave de negocio no indice do pai e liga o recid do filho.
UPDATE desvincula do pai anterior e liga ao novo; DELETE retira o filho.
As alteracoes de ponteiros participam do journal de transacao e savepoint.
ON UPDATE CASCADE conserva o recid do pai mesmo antes de a chave nova ser
publicada no indice.

RESTRICT consulta o head em tempo constante. CASCADE e SET NULL percorrem
os filhos ligados, preservando triggers, validacao de escrita e rollback.
A travessia custa O(numero de filhos); a mutacao dos respectivos indices
continua pagando o custo normal do motor. JOIN usa a lista somente quando
**as duas colunas** da igualdade correspondem a FK, incluindo aliases e
autorreferencias. Uma igualdade com outra coluna do pai usa o acesso SQL
normal.

## Verificacao

```sh
make fkeycheck
make fkeystresscheck                 # um milhao de filhos
FK_STRESS_ROWS=10000 make fkeystresscheck
```

Os testes conferem next/prev/head/tail, recid e chave de cada pai, NULL/zero,
multiplas constraints, RESTRICT/CASCADE/SET NULL, alteracao de chave,
autorreferencias e ciclos, savepoint/rollback, triggers, DDL, reconstrucoes
repetidas, reabertura e um processo com mapeamentos anteriores ao rebuild.
Tambem verificam largura fixa de 16 bytes por slot, compartilhamento de
descritores, crescimento/reducao do reclen, migracao v2 e geracoes distintas
nos dois lados de uma publicacao interrompida.
O teste de carga mede CPU de insercao, reconstrucao e JOIN, sem alterar bancos
existentes. Todos os testes usam bancos temporarios.

## Dataset C e implantação verificada

`dbschip-admin -d banco -o dataset` gera `/tmp/db<banco>.h` e `.c`. O schema
exporta `s_index`, `s_fkey` e `Tfdata.fk`, sem posições dos slots nem caminhos
dos sidecars. `Tdb_new()` grava o catálogo e constrói os vínculos elegíveis.
O teste exportar/compilar/criar/reabrir de 21/09/2026 passou em 24 verificações,
com 10 FKs ativas, índices únicos/compostos e execução de JOIN/cascatas.

O formato v3 foi instalado no pacote schipmyserver 0.5.5 em Observium e
Subspace. No Subspace, 1223 vínculos ocupam 933 arquivos (antes, 3669): Redcap
395, Zabbix 277, Zabbix_pg 277 e cmp_zabbix 274. Não restaram sidecars v2 nem
`.ready` nos bancos migrados. Observium não possui FKs declaradas.

As três FKs de `cmp_zabbix.problem` continuam no caminho SQL anterior devido
à referência órfã de `c_problem_1`; nenhum dado foi excluído para contornar a
pendência. O protocolo não altera o layout: MySQL, PostgreSQL e MSSQL/TDS usam
os mesmos vínculos. Os testes executados não são garantia de ausência de bugs.
