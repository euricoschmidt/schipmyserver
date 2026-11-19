/* Copyright (c) 1988 Eurico Schmidt. Todos os direitos reservados. */
/*
 * Fleet opcional (libschip/manual/FLEET.md): agente de cluster por no'.
 * Linkar libschipfleet.a; nao faz parte de libschip.so. Esta interface
 * conserva o agente pre-fork: o hospedeiro instala callbacks, coordena
 * transacoes/leituras e supervisiona o agente. Fleet_trans_liga associa um
 * handle controlado; Fleet_cliente_abre conecta programas independentes ao
 * endpoint local opcional do hospedeiro.
 * Os workers mandam o
 * writeset de cada COMMIT por um socketpair; o agente leva ao lider, que da'
 * a posicao global e distribui em lotes; com a maioria tendo o lote, cada no'
 * certifica na ordem global e o agente responde a' origem (aceito/conflito) e
 * aplica os writesets dos outros.
 */
#ifndef DBSCHIP_FLEET_H
#define DBSCHIP_FLEET_H

#include <stddef.h>
#include <stdint.h>

typedef struct Tdb Tdb;
/* Consumidor C controlado: um handle por processo, canal herdado de
 * Fleet_worker_inicia, Tdb_concorrente ligado e coordenacao dos leitores.
 * inicia registra transacao aberta ANTES de testar a barreira; termina
 * desfaz esse registro e libera leitores. bf consome o pedido cooperativo.
 * Callbacks sao obrigatorios, nunca chamados de handler de sinal. */
typedef struct {
    int (*inicia)(void *contexto, Tdb *db);
    void (*termina)(void *contexto, Tdb *db);
    int (*bf)(void *contexto);
    void *contexto;
} Fleet_trans_ops;
enum { FLEET_TRANS_LIVRE, FLEET_TRANS_ATIVA, FLEET_TRANS_ESPERA,
       FLEET_TRANS_REPLAY, FLEET_TRANS_CONFLITO, FLEET_TRANS_RECUSADA,
       FLEET_TRANS_INDETERMINADA };
int Fleet_trans_liga(Tdb *db, const Fleet_trans_ops *ops);
int Fleet_trans_desliga(Tdb *db); /* exige nenhuma transacao/decisao pendente */
int Fleet_trans_passo(Tdb *db); /* ponto cooperativo entre operacoes C */
int Fleet_trans_estado(Tdb *db);
/* Posicao do ultimo commit C confirmado neste handle; 0 antes do primeiro.
 * Conflito, rollback, commit vazio e erro nao avancam essa posicao.
 * Espera causal no no' local, FORA de transacao: 0 aplicado, -1 com errno
 * (ETIMEDOUT, EBUSY, ESTALE, ENOTCONN, EIO, EINVAL). Prazo em ms >=0;
 * zero apenas consulta. Nao abre snapshot nem isola leituras Tflat/mmap.
 * Posicoes so valem dentro da mesma historia do cluster. */
uint64_t Fleet_trans_posicao(Tdb *db);
int Fleet_trans_espera(Tdb *db, uint64_t posicao, int prazo_ms);
/* A escrita C usa Tdb_begin/write/rewrite/delete/commit/rollback normais.
 * Leituras que decidem escrita precisam Tdb_lock_table e tratamento de
 * Tdb_err_reclock. Nao usar Tflat_* de escrita nem DDL neste handle.
 * Commit espera a decisao sem timeout que autorize rollback. Canal perdido
 * ou falha local apos aceite: INDETERMINADA, no' invalidado para copia. */
int Fleet_worker_numero(void);
void Fleet_worker_invalida(void);
/* Endpoint local opcional, configurado pelo hospedeiro ANTES de Fleet_prepara.
 * Soma vagas aos workers herdados (total <=64). Caminho absoluto, mesmo UID.
 * Cliente: configure SCHIP_DBROOT, conecte ANTES de abrir qualquer Tdb e use
 * um handle por processo. Herda a durabilidade do no'. Use cliente_fecha
 * (nao Tdb_close): desfaz transacao aberta e fecha o handle.
 * Resultado indeterminado exige encerrar o processo; fecha retorna -1.
 * O cliente deve chamar Fleet_trans_passo entre operacoes demoradas. */
int Fleet_local_prepara(const char *socket, unsigned vagas);
/* Supervisor: trava de dono da raiz, antes de Fleet_entrada/Fleet_prepara.
 * Conservada ate o fim do processo (e filhos); impede dois hospedeiros
 * operando os mesmos arquivos, inclusive com endpoints/portas diferentes. */
int Fleet_no_trava(void);
Tdb *Fleet_cliente_abre(const char *socket, const char *banco);
int Fleet_cliente_fecha(Tdb *db);
/* Integracao do hospedeiro: leitores publicam ANTES de consultar dono.
 * Cada worker executa uma leitura por vez; sair limpa a marca desse banco.
 * BF e quiescencia incluem clientes externos, alem dos workers SQL. */
void Fleet_local_leitura(const char *banco, int lendo);
void Fleet_local_leitor_limpa(unsigned worker);
int Fleet_local_dono(const char *banco);
int Fleet_local_bf(int pid);
int Fleet_local_quieto(void);
int Fleet_worker_vivo(void);
int Fleet_worker_revogado(void);
/* Hospedeiro: revoga handles C antes de DROP DATABASE; retorna 1 quando
 * todos terminaram suas transacoes. Libera a barreira com (NULL, 0). */
int Fleet_local_solta(const char *banco, int nova);

#define FLEET_MAX		9

/* Identidade estavel da raiz, configurada pelo hospedeiro e herdada por C. */
int Fleet_identidade_recid(void);
/* Maior ENTRADA do log: cabe sozinha num lote do transporte (fleet.c). DDL
 * acima disso e' recusada na origem. */
#define FLEET_WS_MAX	(1024U * 1024U - 4096U - 128U)
/*
 * TRANSACAO GRANDE. Writeset acima de FLEET_WS_MAX vai em FRAGMENTOS, cada um
 * uma entrada comum do log (o transporte e os batimentos nao mudam): o
 * agente de origem corta, cada no' junta na ordem do log e a transacao e'
 * certificada e aplicada INTEIRA na posicao do fragmento que a completa
 * (fleet.c, Fleet_frag_junta). Maior que FLEET_TX_MAX: recusada na origem.
 * Fragmento: FLEET_FRAG_MAGIA, transacao (ticket, 8), indice (4), total de
 * fragmentos (4), tamanho do writeset inteiro (4), pedaco.
 */
#define FLEET_TX_MAX		(1024U * 1024U * 1024U)
#define FLEET_FRAG_MAGIA	"FFR1"
#define FLEET_FRAG_CAB		24
#define FLEET_FRAG		(FLEET_WS_MAX - FLEET_FRAG_CAB)

/* FLEET_APLICADO: aceito e REEXECUTADO pelo agente (Fleet_replay_marca). */
/* FLEET_DDL_ERRO: a DDL falhou (em todos os nos -- e' deterministica); o
 * erro esta' em Fleet_ddl_erro. */
/* FLEET_ABANDONADA: resposta a Fleet_abandona -- o agente esqueceu o
 * pendente antes da certificacao; aceito, ele mesmo a aplica. */
enum { FLEET_ACEITO = 1, FLEET_CONFLITO = 2, FLEET_ERRO = 3, FLEET_APLICADO = 4, FLEET_DDL_ERRO = 5, FLEET_ABANDONADA = 6 };

/*
 * DDL EM ORDEM TOTAL (TOI). O worker nao executa a DDL: manda ao agente um
 * writeset especial (FLEET_DDL_MAGIA, sql_mode u32, dialeto u32, opcoes u32,
 * texto) e espera. Na
 * certificacao ela e' sempre aceita e vira BARREIRA: writeset montado antes
 * dela aplicada (`depende` menor) foi feito sobre o esquema antigo -- 1213.
 * Na aplicacao o agente de CADA no' (o da origem inclusive) a executa sozinha,
 * na posicao dela, por `Fleet_ddl`, e responde a origem com FLEET_APLICADO ou
 * FLEET_DDL_ERRO.
 */
#define FLEET_DDL_MAGIA	"FDL2"	/* dialeto: a DDL de cada porta e' lida no dela */
#define FLEET_DDL_CAB	16
/* opcoes: DDL de BANCO (CREATE/DROP DATABASE). A entrada leva o banco ALVO,
 * que pode nao existir; `Fleet_ddl` recebe db NULL. */
#define FLEET_DDL_BANCO	1u
/* Executa a DDL no banco. 1 feita; 0 tentar de novo (trava); -1 erro em
 * cod/estado/msg. Instalado pelo servidor no processo do agente. */
extern int	(*Fleet_ddl)(void *db, const char *banco, const char *sql, uint32_t len, uint32_t flags, uint32_t dialeto, uint32_t opcoes,
			int *cod, char *estado, char *msg, size_t nmsg);
/* Erro da DDL `ticket` (FLEET_DDL_ERRO). 0 achou; -1 nao (mensagem generica). */
int	Fleet_ddl_erro(uint64_t ticket, int *cod, char *estado, char *msg, size_t nmsg);

typedef struct {
	unsigned	membros, eu, lider;
	char		endereco[FLEET_MAX][64];
	unsigned	porta[FLEET_MAX];
	char		dir[256];		/* ca.crt, <n>.crt, <n>.key */
} Fleet_config;

/* SCHIPMY_FLEET="eu=0;lider=0;membros=10.0.0.1:4801,10.0.0.2:4801,...;certs=/dir".
 * 0: configurado; 1: ausente (Fleet desligado); -1: invalido. */
int	Fleet_config_le(Fleet_config *c, const char *spec, char *erro, size_t nerro);

/* Supervisor, antes de criar workers e agente: canais e memoria compartilhada. */
int	Fleet_prepara(unsigned nworkers);
/* Hospedeiro, antes de iniciar o agente: captura marco monotônico DEPOIS
 * das escritas. desce(fd, marco) só retorna 0 quando elas estão duráveis;
 * um marco maior cobre todos os menores do mesmo arquivo. desce retorna
 * 0/errno e pode executar na thread de flush ou no agente (fallback).
 * NULL/NULL restaura o gancho antigo. Configurar antes do primeiro pedido;
 * o registro retorna 0, ou -1 com errno se o par for inválido ou já iniciado. */
int Fleet_sinc_gancho(uint64_t (*marco)(void), int (*desce)(int, uint64_t));
/* Fonte opcional de prova duravel. Configurar depois dos ganchos e antes
 * da thread. O provedor retorna 0 e ponteiros nao nulos, alinhados, estaveis
 * ate' o fim do agente e nunca reciclados para outro arquivo. Publica por
 * atomicos release: concluido e' o marco de INICIO de um flush bem-sucedido,
 * no mesmo relogio monotono de marco(); erro e' errno persistente (0 sem erro).
 * A biblioteca le' por atomicos acquire e exige concluido > marco da escrita.
 * Retorno diferente de 0/sem registro: usa desce normalmente. Nao transfere
 * propriedade dos registros; eles nao sao escritos pela biblioteca. */
typedef struct { const uint64_t *concluido; const int *erro; } Fleet_sinc_vista;
int Fleet_sinc_observa(int (*fonte)(uint64_t dev, uint64_t ino, Fleet_sinc_vista *vista));
/* BF abort: o agente pede ao servidor que desfaca a transacao local do
 * processo `pid` (dono da trava que a aplicacao precisa). */
extern void	(*Fleet_bf)(int pid);
/* Processo do agente (nunca volta). Sai com FLEET_SAIDA_COPIA quando o no'
 * precisa de copia (divergiu, ficou atras do log do lider): o supervisor
 * reinicia o no', e a entrada (Fleet_entrada) a recebe. */
void	Fleet_agente(const Fleet_config *c);
#define FLEET_SAIDA_COPIA	3
/*
 * VOLTA POR COPIA (SST, docs/fleet.md). No supervisor, ANTES de abrir portas
 * e bancos: se o no' precisa de copia -- caiu (membro sem fleet.estado) ou
 * ficou marcado (fleet.copia) --, recebe os bancos de um doador vivo pela
 * rede do Fleet e os troca. O doador segue membro do consenso. 0 pronto para
 * subir (com ou sem copia); -1 parada pedida no meio.
 */
int	Fleet_entrada(const Fleet_config *c);
/* Supervisor: cancelamento cooperativo durante a copia de entrada. NULL
 * conserva a espera existente. Retorno !=0 faz Fleet_entrada devolver -1
 * sem remover fleet.copia. */
extern int (*Fleet_cancelada)(void);
/* Doador, no processo do agente (instalados pelo servidor): 1 se nenhum
 * worker tem transacao aberta; acordar os workers parados pela barreira. */
extern int	(*Fleet_quieto)(void);
extern void	(*Fleet_acorda)(void);
/* Worker: !=0 enquanto o no' doa ou a aplicacao ainda nao alcancou um commit
 * local aceito. Transacao NOVA espera sem segurar travas do aplicador. */
int	Fleet_barreira(void);

/* Worker `idx`, depois do fork: fecha o que nao e' dele; devolve o fd do canal. */
int	Fleet_worker_inicia(unsigned idx);
int	Fleet_worker_fd(void);
/* Posicao global ate' onde tudo ja' foi aplicado neste no' (`depende`). */
uint64_t Fleet_aplicada(void);
/* !=0: posicao que nao aplicou -- no' divergente, fora de servico ate' a copia. */
uint64_t Fleet_divergente(void);
/* Ticket novo do worker `w`: unico tambem entre reinicios do no' (o lider
 * recem-eleito descarta reenvio pelo par origem/ticket). */
uint64_t Fleet_ticket(unsigned w);
/* Pede a certificacao do writeset. `t`: relogio (Fleet_relogio) do envio,
 * para a medicao por etapa; 0 fora dela. 0 enviado; -1 erro. */
int	Fleet_pede(uint64_t ticket, uint64_t depende, const char *db, const void *ws, uint32_t len, uint64_t t);
/*
 * MEDICAO POR ETAPA do commit replicado, so' com o relogio monotonico do no'
 * de origem (os nos nao precisam estar sincronizados). Soma, contagem e
 * histograma (potencias de 2 de us) na memoria compartilhada; SIGUSR2 no
 * agente escreve o resumo no log e zera.
 */
enum { FLEET_E_MONTA, FLEET_E_IDA, FLEET_E_ORDEM, FLEET_E_MAIORIA, FLEET_E_CERT,
	FLEET_E_VOLTA, FLEET_E_RETOMA, FLEET_E_TOTAL, FLEET_ETAPAS };
uint64_t Fleet_relogio(void);			/* ns, CLOCK_MONOTONIC */
/*
 * ESTADO DO CLUSTER para consulta (SHOW STATUS LIKE 'fleet%', o `wsrep_*` do
 * Galera): retrato que o agente publica a cada ~100 ms na memoria
 * compartilhada. Lido sem trava (contador de geracao).
 */
enum { FLEET_SEM_LIDER, FLEET_SEGUIDOR, FLEET_LIDER, FLEET_CANDIDATO };
typedef struct {
	uint32_t	eu, membros, lider, papel, vivos, quorum, abstem, vivo_mask;
	uint64_t	termo, recebida, entregue, certificada, aplicada, divergente;
	uint64_t	pendentes, eleicoes, conflitos, idade_ms;
	uint64_t	apl[FLEET_MAX];		/* no lider: aplicada de cada no' */
	uint64_t	commit_n, commit_ns;	/* medicao por etapa: total desde o ultimo SIGUSR2 */
	uint64_t	doando;			/* copia em curso: posicao dela (0: nao doa) */
	uint64_t	copias;			/* copias doadas desde a partida */
	uint64_t	montando;		/* transacoes fragmentadas a meio caminho aqui */
	uint64_t	alcancando;		/* !=0: voltou (estado, copia) ou doou e ainda alcanca o cluster */
} Fleet_situacao;
/* 0 com o retrato; -1 sem agente ou sem retrato ainda. */
int	Fleet_situacao_le(Fleet_situacao *s);
void	Fleet_etapa(int etapa, uint64_t ns);
/*
 * REEXECUCAO (replay, como no Galera). O BF abort desfaz no worker uma
 * transacao cujo writeset ja' foi ao cluster: a trava disputada nao e'
 * necessariamente chave certificada, e a vitima pode ser ACEITA. O worker marca
 * o ticket ANTES de desfazer; o agente, ao chegar na posicao dela (em ordem),
 * aplica o writeset ele mesmo e responde FLEET_APLICADO. Com a marca, FLEET_ACEITO
 * nao basta: so' FLEET_APLICADO (ou recusa) encerra a espera.
 * 0 marcado; -1 tabela cheia (nao desfazer).
 */
int	Fleet_replay_marca(uint64_t ticket);
/* Recusada: a marca sai (o agente nunca a consumiria). */
void	Fleet_replay_tira(uint64_t ticket);
/*
 * RASTRO (diagnostico; SCHIPMY_FLEET_RASTRO=<diretorio>): agente e workers
 * acrescentam a <diretorio>/rastro.txt uma linha por evento -- ms da hora
 * real, pid, tipo, quatro numeros (aberto pelo supervisor: Fleet_rastro_abre). Agente: R/L/X/D
 * certificada (remota aceita, propria aceita -- o worker confirma --,
 * conflito, DDL: posicao, ticket, origem, depende), P reexecucao (posicao,
 * ticket), A grupo aplicado (de, ate), F/f copia doada congelada/fim
 * (posicao), E volta pelo estado (posicao). Worker: W writeset enviado
 * (depende, ticket, tamanho), K commit local aceito (0, ticket), N outra
 * decisao (decisao, ticket). O ticket e' sempre o 2o numero, em hexa. Sem
 * a variavel, nada.
 */
void	Fleet_rastro_abre(void);
void	Fleet_rastro(char tipo, uint64_t a, uint64_t b, uint64_t c, uint64_t d);
/* Contador de decisoes ja' escritas para ESTE worker: mudou, ha' o que ler
 * (Fleet_resposta) -- conferir custa uma leitura de memoria. */
uint64_t Fleet_avisos(void);
/*
 * Conexao que fecha (ou worker que para) com COMMIT ainda sem decisao: pede ao
 * agente que ESQUECA o pendente. O laco do agente e' um so': ou o ticket ainda
 * nao foi certificado -- sai da lista e, se o cluster o aceitar, o agente o
 * aplica como entrada propria sem worker (FLEET_ABANDONADA vem como resposta)
 * --, ou ja' foi, e a decisao ja' esta' no canal antes da resposta. Sem
 * corrida: o worker so' desfaz depois de saber qual. 0 enviado; -1 erro.
 */
int	Fleet_abandona(uint64_t ticket);
/* Decisao pronta (nao bloqueia): 1 com ticket, res, pos e `t` (relogio do
 * agente ao decidir; 0 sem medicao); 0 nada; -1 canal caiu. */
int	Fleet_resposta(uint64_t *ticket, int *res, uint64_t *pos, uint64_t *t);

#endif
