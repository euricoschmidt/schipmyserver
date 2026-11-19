> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Schipmyserver 0.5.26+schip1

Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.

## Reaproveitamento de blocos entre workers

Corrige a concentração de blocos livres de arquivos `.var` nas reservas
privadas dos workers. O alocador limita a reserva pronta de cada handle a
4 MiB de capacidade, permitindo um bloco maior quando necessário, e publica
o excedente para redistribuição. Workers que já estavam abertos podem
incorporar essas sugestões quando precisam de espaço.

As sugestões não autorizam sobrescrita: continuam obrigatórias a exclusão
entre processos, a verificação de referências vivas e buffers, a proteção
de rollback e a barreira de durabilidade. A transferência ocorre nas mesmas
fronteiras seguras de transação. Não há nova opção experimental.

O limite é de reserva privada, não uma quota para o tamanho do arquivo.
Dados vivos, concorrência, tamanhos dos blocos e transações em andamento
podem exigir crescimento. A correção não trunca arquivos automaticamente
nem dispensa o procedimento offline de compactação quando necessário.

## Regressões e compatibilidade

A qualificação obrigatória inclui o perfil sintético do Observium com
1, 4 e 8 workers, conferência dos valores e rollback, além de transferência
entre workers já abertos, blocos maiores que 4 MiB, índices, gatilhos,
savepoints, falhas de I/O, recuperação por redo e compactação com Fleet.
Inclui também a regressão de primeira leitura da retenção. Essa regressão
não estabelece a causa do pico histórico de 13,3 segundos em produção.

A coorte parte dos fontes congelados da 0.5.25 e recompila apenas `dbvar.o`
na biblioteca principal. Mantém as correções de colunas calculadas,
CHECK TABLE e REPLACE com múltiplas linhas. ABI pública 3, formatos dos
dados e mapas de travas v2 permanecem iguais. Otimizações pendentes de
importação, sequências e alocação Fleet não integram esta versão.

## Atualização

Siga as [instruções de backup frio e atualização](atualizacao-0.5.26.md).
Atualize servidor, biblioteca e SDK em conjunto. Preserve a configuração
do administrador e valide antes de retomar os consumidores. Fleet não é
habilitado automaticamente. Group commit e as 13 opções experimentais
permanecem desligados nos padrões distribuídos; a qualificação usa
durabilidade ativa.

## Qualificação e publicação

Sete pacotes qualificados, publicados sem recompilação: 44 etapas
obrigatórias, 851 verificações SQL, 339 PostgreSQL (uma divergência
previamente declarada), AddressSanitizer e 13 testes do coordenador de
atualização. A regressão de espaço conferiu 104.400 atualizações com
1, 4 e 8 workers; seis rodadas concorrentes conferiram outras 72.000
gravações. O alocador original da 0.5.25 falhou no controle negativo de
transferência entre handles já abertos; a nova coorte passou.

O ensaio com dpkg isolado validou backup frio, mapas v1/v2, preservação da
configuração, recusa de retomada por falha de saúde e nova configuração após
a correção. A atualização do Observium preservou 38 dispositivos e 1.989
interfaces. O ciclo natural coletou os 29 dispositivos alcançáveis;
oito indisponíveis já estavam nessa condição. Sete bridges, sete instâncias
e 236 portas STP foram conferidos, sem novos erros SQL no ciclo validado.
Fleet e experimentais permaneceram desligados e os switches não foram alterados.

A observação de 24 horas do `.var` após a atualização está em andamento;
seus resultados finais não são pressupostos nesta publicação. Os ensaios
sintéticos e o ciclo observado não certificam toda aplicação, topologia ou
carga em produção. A publicação não instala os pacotes em outros servidores.
O manifesto congelado documenta a preparação original; os recibos de
implantação e publicação registram as ações posteriores.
