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

#ifndef	dbaddress_h
#define	dbaddress_h	1
#include<dbtypes.h>

#pragma pack(1)
typedef	struct {
	Tint	recid;			// Record_id
	Tstring	sigla[3];		// Sigla do Pais
	Tstring	desc[45];		// Nome do Pais
	Tstring	moeda[3];		// Moeda Abreviatura
	Tstring	regiao[20];		// Regi�o
	Tushort	carea;			// C�digo de �rea
	} s_address_pais;
typedef	struct {
	Tint	recid;			// Record_id
	Tuf	uf;			// Codigo Estado
	Tstring	desc[64];		// Descricao Municipio
	} s_address_municipio;
typedef	struct {
	Tint	recid;			// Record_id
	Tuint	id;			// CEP
	Tuint	municipioid;		// Codigo Municipio IBGE
	Topt	logrtp;			// Tipo do Logradouro
	Tstring	logradouro[40];		// Logradouro
	Tstring	complemento[30];	// Informacoes adicionais
	Tstring	bairro[40];		// Bairro
	Tuint	altitude;		// Altitude
	Tuint	latitude;		// Latitude
	Tuint	longitude;		// Longitude
	} s_address_cep;
typedef	struct {
	Tint	recid;			// Record_id
	Taddr	endereco;		// Endereco
	} s_address_rec;
#pragma pack()

enum {
	f_address_pais = 2,
	f_address_municipio,
	f_address_cep,
	f_address_rec,
	f_address_maxtables
};

enum {
	f_address_pais_recid,
	f_address_pais_sigla,
	f_address_pais_desc,
	f_address_pais_moeda,
	f_address_pais_regiao,
	f_address_pais_carea
};

enum {
	f_address_municipio_recid,
	f_address_municipio_uf,
	f_address_municipio_desc
};

enum {
	f_address_cep_recid,
	f_address_cep_id,
	f_address_cep_municipioid,
	f_address_cep_logrtp,
	f_address_cep_logradouro,
	f_address_cep_complemento,
	f_address_cep_bairro,
	f_address_cep_altitude,
	f_address_cep_latitude,
	f_address_cep_longitude
};

#define k_address_cep_id		0

enum {
	f_address_rec_recid,
	f_address_rec_endereco
};

typedef	struct {
	Tfile	*table,
		*field,
		*pais,
		*municipio,
		*cep,
		*rec;
	} p_address;

typedef	struct {
	s_table				*table;
	s_field				*field;
	s_address_pais			*pais;
	s_address_municipio		*municipio;
	s_address_cep			*cep;
	s_address_rec			*rec;
	} s_address;

extern	p_address	P_address;
extern	s_address	R_address, D_address, O_address, T_address;
#endif
