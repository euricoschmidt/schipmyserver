# Redistribuição segura de blocos .var — 22/10/2026

A correção está nos fontes da libschip e foi validada em laboratório. Não houve
implantação, publicação, compactação ou alteração na produção. O formato `.var`,
o formato da dica `.var.free`, a ABI pública e os mapas de travas permanecem iguais.

## Comportamento implementado

Cada worker conserva até **4 MiB de capacidade certificada por campo/handle**,
além dos pequenos cabeçalhos dos blocos.
Uma única reserva maior é permitida quando o próprio bloco excede esse limite,
para continuar suportando valores grandes. O excedente perde a posse OFD
exclusiva e fica disponível como candidato na dica compartilhada.

Um worker sem bloco adequado revisita as dicas mesmo quando seu pool já existe.
A atualização é limitada a uma tentativa a cada 32 faltas, além do carregamento
inicial. Os candidatos importados entram em quarentena: não viram espaço pronto
apenas porque outro worker os publicou.

Antes de usar um candidato, continuam obrigatórias a transação fresca, a barreira
sem espera do banco, a exclusão de leitores, a conferência das referências vivas
e buffers C, a sincronização e drenagem do redo e a aquisição da posse OFD.
Quando essas condições não existem, o motor pode acrescentar um bloco para
continuar atendendo; não passa a esperar uma transação longa só para reciclar.

A busca privilegia a classe de tamanho que causou a falta. Enquanto existe uma
reserva útil, ela é consumida antes de refazer a coleta completa. Candidatos
reservados por outro processo ficam como candidatos, sem adquirir autorização
para sobrescrevê-los.

Isso limita a monopolização de espaço livre. Não representa uma cota absoluta
do arquivo: valores vivos crescentes, classes maiores, transações longas, falta
de oportunidade de coleta ou falhas de I/O ainda podem exigir expansão. O reuso
também não trunca automaticamente um arquivo que já cresceu.

## Qualificação isolada

Foi criado um SDK privado sobre a 0.5.25+schip1 qualificada. Apenas `dbvar.o`
foi reconstruído com o novo `dbvar_reuse.inc`; os demais objetos permaneceram
idênticos. O servidor SQL original recebeu o runtime privado por
`LD_LIBRARY_PATH`, sem substituir a instalação local ou remota. As opções
experimentais e group commit ficaram desligados e a durabilidade ativa.

| Perfil sintético Observium | Atualizações | Original | Corrigido, repetição final |
| --- | ---: | ---: | ---: |
| 1 worker | 17.400 | 4.342.824 bytes | 4.342.824 bytes |
| 4 workers | 69.600 | 40.478.364 bytes | 26.171.640 bytes |
| 8 workers | 17.400 | 50.606.148 bytes | 24.106.752 bytes |

Os valores têm a mesma classe de tamanho em todas as versões: 38 dispositivos,
29 atualizados, aproximadamente dez KiB de JSON e 622.744 bytes de capacidade
viva. A regressão final executou **104.400 atualizações do perfil**, conferindo
cada valor após a escrita, todas as linhas ao final e ROLLBACK. Os três casos
passaram nos orçamentos de espaço definidos pelo teste.

Um ensaio instrumentado separado, com oito workers, observou no máximo 252
blocos prontos num pool, ou 4.128.768 bytes de capacidade. No diagnóstico anterior
eram até 1253 blocos, aproximadamente 20,53 MB com cabeçalhos. A coluna corrigida
da tabela não usa probe. O valor original de oito workers veio do ensaio
instrumentado do diagnóstico; não é uma comparação de TPS ou CPU.

## Regressões de segurança

- Transferência determinística entre dois processos: o receptor cria seu pool
  **antes** da publicação do excedente; depois reutiliza o espaço enquanto o
  doador continua aberto. O mesmo teste falha com a biblioteca original.
- Blocos maiores que quatro MiB e classes pequenas/grandes alternadas, com
  leitura integral dos valores e rollback C exato.
- Suíte de reuso existente em modos durável e não durável: índices de strings
  longas, aliases, SAVEPOINT, gatilhos OLD/NEW, rollback de gatilhos, DELETE/INSERT,
  NULL e transições inline/externo; preservação de cursor e separação entre bancos.
- Barreira recusada com outra imagem de undo viva, erros de sincronização de
  dados/diretório, dicas inválidas e dica sobrepondo um bloco vivo, reinício e
  recuperação após queda com reuso.
- Três rodadas de concorrência C/SQL com criador mantido aberto: **36 mil escritas
  com leitura antes do commit**, além dos demais casos da suíte.
- ENOSPC em UPDATE/INSERT, strict/permissive, rollback, índice e retomada.
- Cluster Fleet isolado de três réplicas: compactação offline de cada réplica,
  recuperação e replicação após retorno, restauração após falha injetada e
  reinício completo. Manutenção com servidor vivo continua recusada.
- AddressSanitizer no objeto do alocador alterado e no harness: transferência
  para pool já existente, classes mistas e valores grandes passaram. Os demais
  objetos herdados não foram instrumentados nesse ensaio; não é uma execução
  ASan de todo o servidor.

O caso de espaço passou a integrar `scripts/release_regressions.py`. A transferência
e as classes grandes passaram a integrar `test/var_reuse_check.sh`. A próxima
versão deverá executar seu gate completo novamente com seus próprios pacotes;
os recibos da versão publicada não foram alterados.

## Artefatos e limites

Código: `libschip/src/dbvar_reuse.inc`. Construção privada reproduzível:
`scripts/var_allocator_build.py`. Ensaios e provas de hashes:
`build/var-allocator-fix-20261022/`.

O primeiro ensaio de transferência foi descartado por usar um caminho relativo
de executável no reexec do filho; passou a ser executado por caminho absoluto.
Uma primeira tentativa ASan ocorreu antes do término do link; foi repetida após
confirmar sua conclusão. Ambos os registros de preparação permanecem preservados.

A correção não é uma nova versão oficial e ainda não foi instalada no Observium,
schip ou subspace. As medições são sintéticas e dependem do escalonamento; não
demonstram um teto universal de crescimento nem substituem observação de produção
após uma futura implantação autorizada.
