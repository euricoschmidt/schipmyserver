> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Avisos de registros apagados — 0.5.9-2

A leitura Tflat_readrec devolve ERRO/Tdb_err_recdeleted ao encontrar um slot
apagado. Varreduras físicas, JOIN e CHECK TABLE podem encontrar esses slots
normalmente e ignorá-los. O logger padrão emitia WARNING para cada ocorrência:
34.995 mensagens no subspace entre 11:36:40 e 11:37:00 de 27/09/2026.
A mensagem isolada não prova corrupção nem falha de lookup de índice.

Em libschip/src/dbschip.c, Tdb_erros deixa de enviar especificamente
Tdb_err_recdeleted ao syslog padrão. Código, retorno ERRO, callbacks explícitos
e demais avisos são preservados. Nenhuma alteração de ABI, dados ou índices.
Registros históricos do journal foram preservados.

Regressão make errorlogcheck intercepta syslog: 10 mil ocorrências de slot
apagado não geram mensagens; outro erro gera uma mensagem; callback explícito
recebe o código original. Com bibliotecas do pacote 0.5.9-1, o mesmo teste
registra 10.001 mensagens e três verificações falham. Com a correção: uma
mensagem (outro erro), um callback, zero falhas. Groupstress: 609/0.

Instalado o .deb 0.5.9-2 somente em subspace. SHA-256:
89c739e139a4eae69a1ebfade5ad5b17f5373f99f60b65d1a0aea88cb199a4db.
Backup frio /var/backups/schipmyserver/release-0.5.9-2-20260927-113945,
verificado: 14.270 arquivos, 77 diretórios, um FIFO. Config preservada,
rollback 0.5.9-1 guardado, SQL e três aplicativos auxiliares ativos.

Após instalação, CHECK TABLE em 24 bancos/1.524 tabelas: zero falhas;
seis probes SQL/rollback aprovados. Consulta PHP mysqli do REDCap: uma linha,
sem erro, 0,096 s de parede (diagnóstico pontual). Journal desde o início
dessa verificação: zero mensagens de registros apagados.

Também foram vistas recusas SQL REDCap com "tabela esperada", em outras
consultas derivadas. São problemas distintos, não corrigidos nem silenciados
por esta alteração. Observium permanece 0.5.9.

Evidências no diretório de mesmo nome deste documento.
