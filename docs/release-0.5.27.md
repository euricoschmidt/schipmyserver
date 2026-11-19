> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Schipmyserver 0.5.27+schip1

Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.

## Fechamento durável do Fleet

O agente aguarda a aplicação das decisões certificadas, drena as cópias de
descritores de sincronização e fecha os bancos abertos pela sua thread de
aplicação antes de persistir o estado de parada limpa. O checkpoint inclui
os arquivos de índices com prefixo `@<comprimento>_<tabela>` e verifica os
erros de sincronização dos dados, índices e diretórios. Falhas preservam o
redo necessário à recuperação e impedem a gravação de um novo estado limpo.

Um checkpoint de fundo ainda em andamento é aguardado por prazo limitado.
Consumidores nativos ativos conservam a proteção de presença; o último
usuário continua responsável pelo fechamento final. Parada forçada ou erro
de I/O podem exigir recuperação no próximo acesso. O prazo do supervisor
não é ampliado por esta correção.

A regressão inclui três réplicas, dois bancos, transações concorrentes,
rollback durante parada, handles nativos abertos, erros de I/O em dados e
índices, checkpoint retido, recuperação e reinícios sob carga. Os resultados
exatos da coorte ficam no manifesto e nos recibos de qualificação.

Mantém o alocador da 0.5.26, colunas calculadas, CHECK TABLE e REPLACE com
múltiplas linhas. Não altera ABI pública 3, dados ou mapas de travas v2.
Atualize runtime, módulo Fleet e SDK em conjunto; programas estáticos devem
ser religados. Group commit e experimentais permanecem desligados nos
padrões. A qualificação usa durabilidade ativa.

Siga [a atualização com backup frio](atualizacao-0.5.27.md) e
[os detalhes do fechamento](fleet-redo-fechamento-20261022.md).

## Qualificação e publicação

Os sete pacotes desta publicação são os mesmos implantados no schip,
subspace e Observium, com hashes conferidos e sem recompilação. Passaram
54 etapas obrigatórias, 851 verificações SQL, 339 PostgreSQL (uma divergência
previamente declarada), AddressSanitizer, 13 testes do atualizador e o ensaio
de atualização com dpkg isolado. Os recibos preservam também as tentativas
iniciais recusadas e as repetições aprovadas.

Na implantação foram conferidos backup frio, configuração, bibliotecas
carregadas, quórum, replicação de commits e rollbacks e uma amostra recente
do histórico do Zabbix nas três réplicas. O ciclo natural do Observium
validou a coleta e 236 portas STP, sem modificar os switches. Durabilidade
permaneceu ativa; Fleet permaneceu desligado no Observium e ativo no cluster.

A observação de 24 horas do arquivo `.var` continua em uma janela que
inclui a transição autorizada da 0.5.26 para a 0.5.27. Ela contém segmentos
e lacunas e não representa 24 horas exclusivas de uma versão. Esta publicação
não pressupõe sua conclusão nem certifica toda carga ou topologia futura.
