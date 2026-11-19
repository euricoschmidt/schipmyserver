# Recusas de COMMIT com vários bancos — reprodução e correção

Correção em fontes e validação local em 19/10/2026. **Não implantada.** Nenhum
acesso SSH, alteração de serviço ou instalação foi realizado na produção nesta
investigação. A 0.5.18 instalada em schip/subspace e seus pacotes permanecem iguais.

## Causa reproduzida

O agente podia aceitar uma transação local e responder ao worker antes de a
posição aplicada global alcançar essa transação. O worker confirmava localmente;
a escrita seguinte já observava esses dados, mas levava `depende` anterior ao
commit observado. A certificação encontrava a chave escrita depois de `depende`
e recusava o COMMIT como conflito. Isso podia acontecer com um único escritor
por banco. DDL em outro banco atrasava a aplicação global e ampliava a janela.

Esse mecanismo foi reproduzido com o binário exato da 0.5.18 e com uma cópia do
código corrigido em que somente a publicação do marco causal foi desativada.
A segunda comparação evita atribuir a melhora a outras diferenças dos fontes.
Não foi necessário reproduzir a carga ou os dados privados do Zabbix em produção.

| Controle isolado, quatro bancos e três nós | Recusas sem DDL | Recusas com DDL |
|---|---:|---:|
| Binário implantado da 0.5.18 | 63 | 1.696 |
| Código de teste com somente a barreira causal desativada | 73 | 1.908 |
| Corrigido, ensaio ampliado de 1.200 commits | 0 | 0 |

Cada escritor usou um banco exclusivo, dois clientes MySQL e dois PostgreSQL.
A etapa de manutenção criou e removeu seis bancos separados. Os números são
resultados desses ensaios, não limites de carga nem uma comparação de TPS.

## Correção

- O agente publica a posição aceita localmente **antes** de enviar a resposta.
- `Fleet_barreira()` impede iniciar outra transação enquanto a posição aplicada
  não alcança esse marco. A transação já aceita conserva seu fechamento normal.
- O servidor estaciona o novo comando antes de tomar as travas; mantém a segunda
  conferência após BEGIN para fechar a corrida. O agente acorda os workers após
  publicar o avanço da aplicação. A API C usa a mesma barreira existente.
- Certificação, valores de `depende`, conflitos reais, rollback e sincronização
  durável permanecem exigidos. Não há opção experimental para habilitar a correção.

Foi acrescentado um teste com dois nós escrevendo o mesmo registro: um confirma,
o concorrente é recusado e sua alteração não aparece em nenhuma réplica. Isso
protege contra uma solução que simplesmente aceitasse dependências inválidas.

## Compatibilidade e próxima entrega

O campo causal altera a memória compartilhada privada. O alinhamento pode manter
o tamanho total, portanto conferir somente `sizeof` não detecta a incompatibilidade.
O protocolo **local** passa de v3 para v4 e ambos os lados recusam a versão antiga
antes de mapear a memória. As duas direções foram testadas.

Uma futura entrega deve atualizar juntos o servidor/hospedeiro, o arquivo
`libschipfleet.a`, o módulo `libschipfleet_auto.so` e clientes ligados estaticamente
ao Fleet. Os programas C usuais que carregam o módulo automaticamente não precisam
de mudanças de fonte. Será necessário versionar a dependência do pacote para
garantir o módulo correspondente; este trabalho não publicou um novo pacote.

A ABI pública da libschip, os dados persistentes e o protocolo entre as réplicas
não foram alterados. O núcleo `libschip.so` usado nos testes é o mesmo oficial
da 0.5.17, SHA-256 `aa7f2b6f51007896fa5f034cac068065930ea032af20c35c38f7ab720a0dd5e2`.
Todo o build usou SDK e objetos em `/var/tmp/fleet-ddl-fix`, sem instalar bibliotecas.

## Regressões

- `make fleetmultibancoddlcheck`: durabilidade ativa, agrupamento desligado,
  quatro bancos, três réplicas, MySQL/PG, DDL concorrente, contadores e ledger
  conferidos em todos os nós, rollback e conflito verdadeiro.
- `fleetprotocheck`: 72 verificações, incluindo monotonicidade do marco, espera,
  preservação da barreira de doação e despertar somente após publicar a aplicação.
- Gate `releasecheck`: 14 verificações; inclui o teste multibanco e compila clientes do SDK para
  verificar o módulo automático junto ao binário SQL antes de aceitar o pacote.
- Suíte C herdada: 32 verificações. Corrigida uma expectativa já obsoleta de recusa
  de heap, também observada no controle; agora exige a escrita igual nas três réplicas.
- Clientes C independentes e compatibilidade v3/v4: 47 verificações.
- C legado com associação automática: 55 verificações, incluindo 240 commits
  simultâneos C/SQL e casos de perda de agente, DDL e reabertura.
- Controle negativo do SDK: servidor corrigido com módulo automático antigo
  falha ao associar o cliente, como esperado; esse é o caminho coberto pelo gate.
- Reinício total sob carga: 77.370 notas iguais nos três nós, saldos conservados
  e nenhuma nota confirmada ausente. Esse ensaio exercitou a correção causal antes
  da mudança adicional de versão do protocolo local; não usa clientes locais externos.

Evidências e binário de teste: `build/releases/fleet-causal-fix-20261019/`.
O binário é um artefato de validação, não uma atualização da 0.5.18 distribuída.
