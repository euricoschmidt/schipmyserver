/*
 * include
 *
 * Copyright (c) 1988 Eurico Schmidt <euricoalvesschmidt@gmail.com>
 * All rights reserved.
 *
 * PROPRIETARY AND CONFIDENTIAL:
 * This software and associated documentation are the proprietary property of
 * Eurico Schmidt. Unauthorized copying, reverse engineering, decompilation,
 * distribution, or public display of this file or compiled binaries, via any
 * medium, is strictly prohibited without prior written permission.
 *
 * Provided under the terms of the Evaluation & Commercial License.
 * See LICENSE in the repository root for details.
 */

#ifndef	dbbonus_argus_h
#define	dbbonus_argus_h	1

#pragma pack(1)
typedef	struct {
	Tint	recid;
	Temail	email[64];
	Tchar	password[64];
	Tchar	nome[60];
	Tchar	perfil[16];
	Tbool	ativo;
	Tshort	tentativas;
	Ttime	bloqueadoAte;
	Tstring	token[64];
	Ttime	tokenExp;
	Ttime	criadoEm;
	Ttime	atualizadoEm;
	} s_argus_usuario;
typedef	struct {
	Tint	recid;
	Tchar	cnpj[20];
	Tchar	nome[80];
	Temail	email[64];
	Tlong	conta;
	Tbool	ativo;
	Ttime	criadoEm;
	Ttime	atualizadoEm;
	Tint	Lte2[2];
	} s_argus_recebedor;
typedef	struct {
	Tint	recid;
	Tstring	codigo[16];
	Tchar	cpf[16];
	Temail	usuarioEmail[64];
	Tchar	usuarioNome[80];
	Tchar	usuarioTelefone[24];
	Ttime	dataAbertura;
	Tchar	canalAbertura[16];
	Tchar	descricao[256];
	Tlong	valorTotal;
	Tchar	statusGeral[16];
	Tshort	scoreEvidencia;
	Ttime	prazoFinal;
	Ttime	criadoEm;
	Ttime	atualizadoEm;
	Tint	criadoPor;
	Tint	Lte2[2];
	Tint	Ltorigem[2];
	Tint	Ltevidencia[2];
	Tint	Ltaudit[2];
	} s_argus_evento;
typedef	struct {
	Tint	recid;
	Tint	eventoid;
	Tint	Ptevento[2];
	Tint	recebedorid;
	Tint	Ptrecebedor[2];
	Tstring	codigoE2[40];
	Tlong	valor;
	Ttime	dataHoraTransacao;
	Tchar	bancoOrigem[32];
	Tbool	validado;
	Tchar	extraidoVia[16];
	Tshort	confiancaExtracao;
	Tbool	revisadoPorHumano;
	Tint	evidenciaid;
	} s_argus_evento_e2;
typedef	struct {
	Tint	recid;
	Tint	eventoid;
	Tint	Ptevento[2];
	Tchar	canal[16];
	Tchar	protocoloExterno[48];
	Tchar	numeroRdr[48];
	Tdate	dataRecebimentoOficio;
	Ttime	dataEntrada;
	Ttime	prazoFinal;
	Tchar	status[20];
	Tbool	origemAutomatica;
	Tchar	dadosBrutos[256];
	} s_argus_origem;
typedef	struct {
	Tint	recid;
	Tint	eventoid;
	Tint	Ptevento[2];
	Tchar	nome[96];
	Tchar	tipoEvidencia[40];
	Tstring	e2Extraido[40];
	Tshort	pesoEvidencia;
	Tchar	storagePath[160];
	Tlong	tamanho;
	Ttime	criadoEm;
	} s_argus_evidencia;
typedef	struct {
	Tint	recid;
	Tchar	origem[20];
	Tchar	canalIdExterno[48];
	Tchar	cpf[16];
	Temail	usuarioEmail[64];
	Tchar	usuarioNome[80];
	Tchar	relato[256];
	Tchar	recebedorNomeSugerido[80];
	Tlong	valorSolicitado;
	Tshort	confiancaExtracao;
	Tchar	status[16];
	Ttime	criadoEm;
	Ttime	atualizadoEm;
	} s_argus_pre_cadastro;
typedef	struct {
	Tint	recid;
	Tint	eventoid;
	Tint	Ptevento[2];
	Tint	usuarioid;
	Tchar	ator[48];
	Tchar	acao[160];
	Tchar	detalhe[256];
	Tip	ip;
	Ttime	em;
	} s_argus_audit;
typedef	struct {
	Tint	recid;
	Tchar	instituicao[80];
	Tchar	cnpj[20];
	Tchar	ispb[12];
	Tchar	ambiente[16];
	Tshort	prazoMedHoras;
	Tshort	prazoTriagemHoras;
	Tbool	webhookNodeAtivo;
	Tchar	evolutionUrl[120];
	Tchar	emailEntrada[80];
	Ttime	atualizadoEm;
	} s_argus_config;
typedef	struct {
	Tint	recid;
	Tint	eventoid;
	Tint	Ptevento[2];
	Tint	recebedorid;
	Tint	Ptrecebedor[2];
	Tint	eventoE2OriginalId;
	Tint	eventoE2RefundId;
	Tlong	valor;
	Tchar	status[20];
	Tchar	comprovantePath[160];
	Tchar	observacao[256];
	Ttime	criadoEm;
	Ttime	executadoEm;
	} s_argus_devolucao;
typedef	struct {
	Tint	recid;
	Tint	eventoid;
	Tint	Ptevento[2];
	Tint	recebedorid;
	Tint	Ptrecebedor[2];
	Tchar	canal[16];
	Tchar	tipo[24];
	Tchar	statusEnvio[20];
	Tchar	gatilhoModeracao[32];
	Tchar	destinatario[80];
	Tchar	assunto[120];
	Tchar	conteudo[512];
	Tbool	origemAutomatica;
	Tbool	revisadoPorHumano;
	Ttime	criadoEm;
	Ttime	enviadoEm;
	Ttime	revisadoEm;
	} s_argus_comunicacao;
typedef	struct {
	Tint	recid;
	Tint	eventoid;
	Tint	Ptevento[2];
	Tint	recebedorid;
	Tint	Ptrecebedor[2];
	Tchar	statusRecurso[24];
	Tchar	motivo[96];
	Tchar	observacao[256];
	Ttime	prazoFinal;
	Ttime	criadoEm;
	Ttime	atualizadoEm;
	} s_argus_recurso;
#pragma pack()

enum {
	f_argus_usuario = f_nsysfiles,
	f_argus_recebedor,
	f_argus_evento,
	f_argus_evento_e2,
	f_argus_origem,
	f_argus_evidencia,
	f_argus_pre_cadastro,
	f_argus_audit,
	f_argus_config,
	f_argus_devolucao,
	f_argus_comunicacao,
	f_argus_recurso,
	f_argus_maxtables
};

enum {
	f_argus_usuario_recid,
	f_argus_usuario_email,
	f_argus_usuario_password,
	f_argus_usuario_nome,
	f_argus_usuario_perfil,
	f_argus_usuario_ativo,
	f_argus_usuario_tentativas,
	f_argus_usuario_bloqueadoAte,
	f_argus_usuario_token,
	f_argus_usuario_tokenExp,
	f_argus_usuario_criadoEm,
	f_argus_usuario_atualizadoEm
};
#define k_argus_usuario_email		0
#define k_argus_usuario_token		1

enum {
	f_argus_recebedor_recid,
	f_argus_recebedor_cnpj,
	f_argus_recebedor_nome,
	f_argus_recebedor_email,
	f_argus_recebedor_conta,
	f_argus_recebedor_ativo,
	f_argus_recebedor_criadoEm,
	f_argus_recebedor_atualizadoEm,
	f_argus_recebedor_Lte2
};
#define k_argus_recebedor_cnpj		0

enum {
	f_argus_evento_recid,
	f_argus_evento_codigo,
	f_argus_evento_cpf,
	f_argus_evento_usuarioEmail,
	f_argus_evento_usuarioNome,
	f_argus_evento_usuarioTelefone,
	f_argus_evento_dataAbertura,
	f_argus_evento_canalAbertura,
	f_argus_evento_descricao,
	f_argus_evento_valorTotal,
	f_argus_evento_statusGeral,
	f_argus_evento_scoreEvidencia,
	f_argus_evento_prazoFinal,
	f_argus_evento_criadoEm,
	f_argus_evento_atualizadoEm,
	f_argus_evento_criadoPor,
	f_argus_evento_tenantId,
	f_argus_evento_codigoInterno,
	f_argus_evento_ragReclassificado,
	f_argus_evento_reclassificadoEm,
	f_argus_evento_encerradoEm,
	f_argus_evento_statusRecurso,
	f_argus_evento_Lte2,
	f_argus_evento_Ltorigem,
	f_argus_evento_Ltevidencia,
	f_argus_evento_Ltaudit
};
#define k_argus_evento_codigo		0
#define k_argus_evento_cpf		1
#define k_argus_evento_usuarioEmail	2

enum {
	f_argus_evento_e2_recid,
	f_argus_evento_e2_eventoid,
	f_argus_evento_e2_recebedorid,
	f_argus_evento_e2_codigoE2,
	f_argus_evento_e2_valor,
	f_argus_evento_e2_dataHoraTransacao,
	f_argus_evento_e2_bancoOrigem,
	f_argus_evento_e2_validado,
	f_argus_evento_e2_extraidoVia,
	f_argus_evento_e2_confiancaExtracao,
	f_argus_evento_e2_revisadoPorHumano,
	f_argus_evento_e2_evidenciaid,
	f_argus_evento_e2_tipo,
	f_argus_evento_e2_statusDevolucao,
	f_argus_evento_e2_statusRecurso,
	f_argus_evento_e2_dataHoraValidacao,
	f_argus_evento_e2_dataHoraDevolucao,
	f_argus_evento_e2_dataHoraReclassificacao
};
#define k_argus_evento_e2_codigoE2	0

enum {
	f_argus_origem_recid,
	f_argus_origem_eventoid,
	f_argus_origem_canal,
	f_argus_origem_protocoloExterno,
	f_argus_origem_numeroRdr,
	f_argus_origem_dataRecebimentoOficio,
	f_argus_origem_dataEntrada,
	f_argus_origem_prazoFinal,
	f_argus_origem_status,
	f_argus_origem_origemAutomatica,
	f_argus_origem_dadosBrutos
};

enum {
	f_argus_evidencia_recid,
	f_argus_evidencia_eventoid,
	f_argus_evidencia_nome,
	f_argus_evidencia_tipoEvidencia,
	f_argus_evidencia_e2Extraido,
	f_argus_evidencia_pesoEvidencia,
	f_argus_evidencia_storagePath,
	f_argus_evidencia_tamanho,
	f_argus_evidencia_criadoEm
};

enum {
	f_argus_pre_cadastro_recid,
	f_argus_pre_cadastro_origem,
	f_argus_pre_cadastro_canalIdExterno,
	f_argus_pre_cadastro_cpf,
	f_argus_pre_cadastro_usuarioEmail,
	f_argus_pre_cadastro_usuarioNome,
	f_argus_pre_cadastro_relato,
	f_argus_pre_cadastro_recebedorNomeSugerido,
	f_argus_pre_cadastro_valorSolicitado,
	f_argus_pre_cadastro_confiancaExtracao,
	f_argus_pre_cadastro_status,
	f_argus_pre_cadastro_criadoEm,
	f_argus_pre_cadastro_atualizadoEm
};
#define k_argus_pre_cadastro_cpf	0

enum {
	f_argus_audit_recid,
	f_argus_audit_eventoid,
	f_argus_audit_usuarioid,
	f_argus_audit_ator,
	f_argus_audit_acao,
	f_argus_audit_detalhe,
	f_argus_audit_ip,
	f_argus_audit_em
};

enum {
	f_argus_config_recid,
	f_argus_config_instituicao,
	f_argus_config_cnpj,
	f_argus_config_ispb,
	f_argus_config_ambiente,
	f_argus_config_prazoMedHoras,
	f_argus_config_prazoTriagemHoras,
	f_argus_config_webhookNodeAtivo,
	f_argus_config_evolutionUrl,
	f_argus_config_emailEntrada,
	f_argus_config_atualizadoEm
};

enum {
	f_argus_devolucao_recid,
	f_argus_devolucao_eventoid,
	f_argus_devolucao_recebedorid,
	f_argus_devolucao_eventoE2OriginalId,
	f_argus_devolucao_eventoE2RefundId,
	f_argus_devolucao_valor,
	f_argus_devolucao_status,
	f_argus_devolucao_comprovantePath,
	f_argus_devolucao_observacao,
	f_argus_devolucao_criadoEm,
	f_argus_devolucao_executadoEm
};

enum {
	f_argus_comunicacao_recid,
	f_argus_comunicacao_eventoid,
	f_argus_comunicacao_recebedorid,
	f_argus_comunicacao_canal,
	f_argus_comunicacao_tipo,
	f_argus_comunicacao_statusEnvio,
	f_argus_comunicacao_gatilhoModeracao,
	f_argus_comunicacao_destinatario,
	f_argus_comunicacao_assunto,
	f_argus_comunicacao_conteudo,
	f_argus_comunicacao_origemAutomatica,
	f_argus_comunicacao_revisadoPorHumano,
	f_argus_comunicacao_criadoEm,
	f_argus_comunicacao_enviadoEm,
	f_argus_comunicacao_revisadoEm
};

enum {
	f_argus_recurso_recid,
	f_argus_recurso_eventoid,
	f_argus_recurso_recebedorid,
	f_argus_recurso_statusRecurso,
	f_argus_recurso_motivo,
	f_argus_recurso_observacao,
	f_argus_recurso_prazoFinal,
	f_argus_recurso_criadoEm,
	f_argus_recurso_atualizadoEm
};

typedef	struct {
	Tfile	*table,
		*field,
		*usuario,
		*recebedor,
		*evento,
		*evento_e2,
		*origem,
		*evidencia,
		*pre_cadastro,
		*audit,
		*config,
		*devolucao,
		*comunicacao,
		*recurso;
	} p_argus;

typedef	struct {
	s_table				*table;
	s_field				*field;
	s_argus_usuario		*usuario;
	s_argus_recebedor	*recebedor;
	s_argus_evento		*evento;
	s_argus_evento_e2	*evento_e2;
	s_argus_origem		*origem;
	s_argus_evidencia	*evidencia;
	s_argus_pre_cadastro	*pre_cadastro;
	s_argus_audit		*audit;
	s_argus_config		*config;
	s_argus_devolucao	*devolucao;
	s_argus_comunicacao	*comunicacao;
	s_argus_recurso		*recurso;
	} s_argus;

#endif
