# CHECK TABLE após recuperação de uma queda

As quedas injetadas em `swap:abort` e `catalog:abort` durante o `ALTER TABLE`
deixavam uma transação órfã no mapa compartilhado de travas. A recuperação
restaurava o schema e os dados, mas o contador `ativos` ainda incluía o worker
morto. O servidor estaciona comandos como `CHECK TABLE` enquanto esse contador
é diferente de zero. Como a consulta ao contador não recolhia donos mortos,
a própria espera impedia a chegada ao caminho de `BEGIN` que faria a limpeza.
O resultado era um erro 1205 mesmo sem uma transação viva concorrente.

`Tdb_lock_ativos()` agora verifica os donos quando encontra entradas ativas,
sob o mutex compartilhado do gerenciador, e recolhe somente processos cuja
morte foi confirmada. O recolhimento existente libera reservas, atualiza o
contador e avança a época usada pelos esperadores. Consultas simultâneas são
serializadas nessa limpeza. Processos vivos ou suspensos conservam suas
travas; `EPERM` na prova de vida não é tratado como morte. O caminho com zero
transações conserva a leitura atômica, sem varredura ou mutex adicional.
O formato do mapa de travas e a ABI pública foram preservados.

A auditoria também passou a materializar os valores virtuais depois da
leitura física e antes de conferir suas chaves. Isso impede que o descritor
zerado no disco seja confundido com uma entrada de índice incorreta.

## Regressões isoladas

- `make checkrecoverycheck`: processos mortos, vivos e suspensos; duas
  consultas simultâneas recolhendo o mesmo morto; preservação de reservas de
  outro dono; liberação do último dono morto sem novo `BEGIN`; quatro CHECKs
  esperando uma escrita real; liberação por COMMIT e ROLLBACK; timeout 1205
  legítimo; outro banco disponível; índices calculados; ambos os pontos de
  queda da reconstrução, com durabilidade ativa e limite de espera de 3 s.
- `make generatedcheck`: inclui agora a leitura de metadados e `CHECK TABLE`
  depois das falhas de reconstrução de colunas calculadas, além da comparação
  exata do catálogo restaurado.
- `make schemaworkerscheck transforeigncheck`: invalidação do schema entre
  processos e espera por posse estrangeira. O primeiro materializa a
  transação com DML; o segundo seleciona explicitamente o modo de BEGIN
  imediato. Um BEGIN adiado, sozinho, não representa uma reserva ativa.
- `GENERATED=1 AUTO=1 DDL=1 SCHIPMY_SYNC_ON_COMMIT=1 sh
  test/fleet_local_check.sh build/schipmyserverd 23580`: três réplicas locais,
  escritas concorrentes, DDL e convergência de colunas calculadas.

As validações usam bancos descartáveis. Esta correção ainda está nos fontes;
nenhum servidor de produção foi atualizado para validá-la.
