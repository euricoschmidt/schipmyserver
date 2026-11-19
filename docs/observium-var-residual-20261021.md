# Crescimento residual de device_state — diagnóstico isolado

## Resultado

Foi reproduzido um mecanismo que explica o crescimento residual observado:
**acúmulo e distribuição desigual de blocos livres entre os caches privados dos
workers, agravados pelo adiamento da coleta quando há transações concorrentes**.
Reaproveitar alguns blocos não garante que o worker que está gravando consiga
usar o espaço livre reservado pelos demais.

Não houve alteração no servidor, biblioteca, dados, configuração ou serviços
da produção. As amostras anteriores foram analisadas localmente; a única nova
leitura remota contou oito processos filhos de schipmyserverd no Observium.
Não foi habilitado rastreio em produção. Não houve nova compactação nem pacote.

As 24h anteriores demonstram reuso, mas não fornecem os contadores internos de
cada worker. Assim, não é possível atribuir retrospectivamente cada byte do
crescimento de produção a um único evento. A causalidade do mecanismo foi
testada no laboratório com massa estável, controle de um worker e observação
das reservas privadas; os resultados são compatíveis com o padrão observado.

## Como o motor chega a esse resultado

Na `dbvar_reuse.inc`, o pool pertence a um `Tvar` de um processo; a alocação
procura apenas os itens `ready` desse pool. Cada bloco certificado fica com
uma posse exclusiva OFD. Isso impede a dupla alocação, mas também impede
outro worker de consumir uma reserva que permanece ociosa no primeiro.

Há dois estágios distintos:

1. Um bloco aposentado fica em quarentena. `Tvarlen_reclaim` só tenta validá-lo
   quando acumula 4 MiB de capacidades ou 512 candidatos naquele pool.
2. A validação precisa de uma barreira sem espera. `Tlk_gc_enter` exige apenas
   uma transação ativa no banco; a guarda também exclui leitores e preserva as
   imagens de undo. Se não puder entrar, o motor conserva os candidatos e pode
   acrescentar blocos ao arquivo para continuar atendendo as escritas.

Depois da validação, não existe um limite de reserva proporcional à demanda
do worker nem redistribuição dos blocos prontos para os outros processos.
O teto de 4096 entradas é do cache, não um limite de quatro MiB para o arquivo
ou para os blocos prontos. O arquivo `.var.free` é uma dica: é carregado na
criação do pool e revalidado, não funciona como alocador global compartilhado.

Por isso, um worker pode possuir muitos blocos livres e outro continuar
acrescentando dados. Os patamares de crescimento não são apenas a expansão
dos valores vivos: no caso sintético todos permanecem na mesma classe de 16 KiB.
Os reinícios autorizados também descartam as reservas voláteis e exigem nova
validação, mas o crescimento foi reproduzido sem qualquer reinício intermediário.

Fontes examinados, iguais aos qualificados da 0.5.25 para este mecanismo:
`libschip/src/dbvar_reuse.inc`, `dbvar.c`, `dbschip.c` e `dblock.c`.
Pontos principais: pools privados e OFD, `Tvarlen_reuse_take`, limiar em
`Tvarlen_reclaim`, `Tdb_var_guard` e `Tlk_gc_enter`.

## Reprodução

Servidor e runtime privados da **0.5.25+schip1**, durabilidade ativa, Fleet OFF,
group commit OFF e experimentais desligados. Binário SHA-256:
`3c74e7994d659e8df9f44d0efc0cc87faf6582c162b57359a9d42708ebb159de`.

Foram criadas 38 linhas sintéticas, com JSON de aproximadamente dez KiB e
blocos de 16 KiB, como nas amostras do Observium. São 29 dispositivos atualizados
e nove estáveis. Conexões abrem e fecham a cada ciclo, gravam IDs distintos e
conferem o valor após cada escrita. Não foram copiados os valores dos dispositivos.

| Execução | Workers | Atualizações | Tamanho final do .var | Capacidade viva |
| --- | ---: | ---: | ---: | ---: |
| Controle instrumentado | 1 | 17.400 | 4.342.824 bytes | 622.744 bytes |
| Concorrente instrumentado | 4 | 69.600 | 41.396.092 bytes | 622.744 bytes |
| Concorrente com observação dos pools | 8 | 17.400 | 50.606.148 bytes | 622.744 bytes |
| Regressão sem instrumentação | 1 | 17.400 | 4.342.824 bytes | 622.744 bytes |
| Regressão sem instrumentação | 4 | 69.600 | 40.478.364 bytes | 622.744 bytes |

Com quatro workers, a execução instrumentada ainda acrescentou 11.225.780 bytes
depois do marcador de 1200 ciclos do escritor zero. Esse marcador é progresso
de um escritor, não uma barreira que sincroniza todos; a conclusão não depende
de interpretá-lo como duração exata de todos os pollers.

No ensaio de oito workers, 380 de 492 tentativas observadas da guarda foram
recusadas. Um worker chegou a ter **1253 blocos prontos**, aproximadamente
20,53 MB de reserva privada. Outra execução com quatro workers observou até
1158 blocos prontos num único worker. Não houve alocações fora de transação
nos contadores observados. Isso afasta, neste reproducer, a hipótese de que o
SQL sempre prepararia os valores fora de transação e nunca tentaria reciclar.

O probe observa apenas o laboratório. Usa símbolos e layout privado da
biblioteca exata selecionada; não é interface pública nem ferramenta de produção.
Os contadores de escrita são amostrados e podem omitir o último lote inferior
a 256 operações por processo. O rastreio pode influenciar o escalonamento:
por isso o caso de crescimento foi repetido sem o probe.

Uma tentativa inicial do controle de um worker foi descartada por colisão de
porta com outro laboratório. Foi preservada e repetida em porta própria; o
runner passou a usar exclusivamente o socket Unix do diretório novo para
impedir conexão acidental com outro servidor.

## Testes e estado da correção

`scripts/observium_var_reproduce.py` é o runner local.
`test/var_residual_check.py` executa controle e concorrência sem probe, verifica
todos os valores finais por chave e testa ROLLBACK. Esses testes de dados passaram.

O critério novo de espaço concede **dois lotes de quatro MiB por worker**, mais
os blocos vivos e uma margem de cabeçalho. É uma meta de regressão proposta para
a correção, não uma garantia que a implementação atual já oferecia:

- Controle: 4.342.824 bytes, dentro do orçamento de 9.015.448 bytes.
- Quatro workers: 40.478.364 bytes, acima do orçamento de 34.181.272 bytes.

Portanto, **a regressão de espaço falha na 0.5.25**, com saída 1. A falha foi
preservada, não transformada em aprovação. O teste não foi acrescentado ao gate
obrigatório da versão publicada enquanto não existir uma correção aprovada.

Exemplo para repetir com artefatos privados compatíveis:

```sh
LD_LIBRARY_PATH=/caminho/sdk/lib python3 test/var_residual_check.py \
  /caminho/schipmyserverd --work /diretorio/novo/de/laboratorio
```

Não houve mudança no código C do motor. A correção precisa limitar e tornar
disponíveis as reservas excedentes entre workers, com revalidação e transferência
segura da posse; também deve tratar a falta de oportunidade de coleta sob carga.
Reduzir o limiar isoladamente não resolve a distribuição e pode multiplicar as
sincronizações de todos os arquivos do banco. Remover a barreira, o undo ou as
posses OFD comprometeria a segurança e não é uma solução aceitável.

Antes de liberar essa correção, será necessário passar a regressão de espaço e
repetir rollback/savepoints, índices, OLD/NEW de gatilhos, acessos C e SQL,
reinício/redo e compactação/Fleet. Os ensaios presentes não certificam todas
essas propriedades; preservam o motor atual e demonstram a deficiência de espaço.

Evidências e recibos: `build/observium-var-residual-20261021/`.

## Atualização de 22/10/2026

O diagnóstico acima descreve a implementação original. A correção posterior e
os resultados dos testes isolados estão em
[Redistribuição segura de blocos .var](var-allocator-redistribuicao-20261022.md).
Não houve implantação em produção.
