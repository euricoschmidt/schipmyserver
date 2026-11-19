> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Schipmyserver 0.5.25+schip1

Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados.

## REPLACE com múltiplas linhas

Corrige a recusa de `REPLACE INTO tabela (...) VALUES (...), (...)` na
primeira vírgula entre tuplas. O parser e o executor compartilhados com
INSERT já processavam as tuplas; a validação intermediária agora reconhece
também REPLACE. Mantém a validação da cauda e o rollback da instrução.

O caso do Observium usa o schema de `stp_ports` da atualização 503 e dados
sintéticos. Confere inserção em lote, substituição por chave composta,
contagem de linhas afetadas, colisões em duas chaves únicas, colunas
implícitas, colunas calculadas, gatilhos, savepoint, rollback, erros tardios,
concorrência e recuperação durável após encerramento abrupto.
Execute `make replacemulticheck`. A regressão integra a qualificação
obrigatória dos pacotes, com o mesmo binário e runtime distribuídos.

## Compatibilidade e atualização

A coorte parte dos fontes congelados da 0.5.24 qualificada e altera somente
a validação SQL descrita acima. ABI pública 3, formatos dos dados e mapas
de travas v2 permanecem iguais. Não incorpora as otimizações pendentes de
importação, sequências ou alocação Fleet.

Atualize servidor, biblioteca e SDK juntos conforme o
[procedimento com backup frio](atualizacao-0.5.25.md). A configuração do
administrador é preservada. Fleet não é habilitado automaticamente.
Group commit e as 13 opções experimentais permanecem desligados nos padrões
distribuídos; os testes de gravação usam durabilidade ativa.

Preparar esta versão não modifica a instalação do Observium nem configura
equipamentos de rede. A coleta das portas STP em produção só poderá ser
validada após uma implantação autorizada. A regressão sintética não constitui
validação da resposta SNMP de todos os modelos de switch.

## Qualificação e publicação

Sete pacotes qualificados: 42 etapas obrigatórias, 851 verificações de SQL,
339 de PostgreSQL (uma divergência previamente declarada), AddressSanitizer
e 13 testes do coordenador de atualização. O ensaio isolado com dpkg validou
backup frio, mapas v1/v2, configuração preservada, bloqueio por falha de saúde
e retomada após validação. As tentativas recusadas estão preservadas nas evidências.

O Observium foi atualizado com estes mesmos pacotes: 38 dispositivos e
1.989 interfaces preservados; coleta normal dos 29 dispositivos disponíveis,
oito indisponíveis já existentes; sete bridges, sete instâncias e 236 portas
STP, hashes calculados corretos e sem vínculos órfãos ou novos erros SQL no
ciclo observado. Fleet permaneceu desligado e os switches não foram alterados.
Isso não certifica outros modelos de equipamento, outras aplicações ou uma
nova execução do ensaio de carga de 24 horas. A publicação não atualiza outros hosts.
