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

/**
 * @file dbschip.h
 * @brief API pública principal da SchipDB.
 *
 * Este header define os tipos centrais (@ref Tfile, @ref Tdb, @ref Tlink)
 * e declara todas as funções públicas da biblioteca.
 *
 * Inclua apenas este arquivo (ou @ref dblib.h) na sua aplicação.
 */
#ifndef	dbschip_h
#define	dbschip_h		1

#include<dbtypes.h>

/** @brief Versão da biblioteca (100 = 1.0.0). @ingroup core */
#define	SCHIPDB_VERSION		100

/* Os flags de tipo de tabela vivem em dbtypes.h, junto de s_table.type:
 * dbflat.h precisa deles e e incluido antes deste header. */

/** @brief Flags de campo (s_field.index): atributos de um campo. @ingroup fields */
#define	Ix	0x0001 /**< Campo de índice (faz parte da chave de busca). */
#define	Dp	0x0002 /**< Duplicatas permitidas: o recid entra na chave. Sem Dp, um campo Ix e chave unica e a segunda gravacao com o mesmo valor retorna Tdb_err_dupkey. */
#define	Pt	0x0004 /**< Ponteiro de relacionamento para outra tabela. */
#define	Lt	0x0008 /**< Lista encadeada de filhos (1:N). */
#define	Vw	0x0010 /**< View: campo exibido na seleção rápida (lookup). */
#define	Nn	0x0020 /**< Not Null: campo obrigatório. */
#define	Sf	0x0040 /**< Self-reference ou campo opcional em relacionamento. */
#define	Ck	0x0080 /**< Check: campo validado por constraint customizada. */
#define	Mt	0x0100 /**< Campo matrix (array de valores). */
#define	I4	0      /**< Índice 32 bits (padrão de criação, Tschiptree_flg_rec32). */
#define	I8	((Tshort)0x8000) /**< Força criação do índice em 64 bits (para tabelas > 2^31 registros). */

/**
 * @name Índice composto (vários campos numa chave só)
 *
 * Um campo `Ix` sem grupo (grupo 0) é uma chave própria, como sempre foi.
 * Campos `Ix` que compartilham o mesmo grupo 1..7 formam UMA chave composta,
 * concatenada na ordem em que aparecem no dataset.
 *
 * Exemplo — índice único sobre (hostid, clock):
 * @code
 * {{0,f_null,Ix|Icg(1), Type_ulong,1,0, "hostid", "Host"  }},
 * {{0,f_null,Ix|Icg(1), Type_int,  1,0, "clock",  "Clock" }},
 * @endcode
 *
 * Limite de 7 grupos por tabela e #Tkey_max_fields campos por grupo. A ordem
 * das colunas na chave é a ordem dos campos no dataset, não a ordem em que
 * foram declaradas no `CREATE INDEX` — irrelevante para unicidade, relevante
 * para busca por prefixo.
 * @{ */
#define	Icg_shift	9
#define	Icg_mask	0x0E00			/**< Bits 9-11: id do grupo (0 = sem grupo). */
#define	Icg(n)		(((n) << Icg_shift) & Icg_mask)	/**< Declara o grupo `n` (1..7). */
#define	Icg_of(i)	(((i) & Icg_mask) >> Icg_shift)	/**< Extrai o grupo de `f.index`. */
/**
 * @brief Além do grupo composto, o campo tem também um índice próprio.
 *
 * Sem isto um campo pertence a UMA chave só, e uma coluna que participa de um
 * índice composto perderia o índice de coluna única — no schema do Zabbix são
 * 30 casos (`items.key_` está no composto `(hostid,key_)` e sozinha).
 *
 * Vive nos flags porque `s_field.index` é persistido no catálogo: uma lista de
 * índices separada, só no dataset compilado, faria uma ferramenta que abre o
 * banco pelo catálogo reconstruir um conjunto de chaves diferente do da
 * aplicação — e os arquivos de índice não bateriam.
 */
#define	Ixs	0x1000

/**
 * @brief Campo `Type_double` declarado FLOAT (precisão simples) no DDL.
 *
 * `Type_double` sempre armazena `double` de 8 bytes -- este bit NAO muda
 * isso, so' registra que o SQL original disse FLOAT (ou, no PostgreSQL,
 * REAL/FLOAT4), para SHOW CREATE TABLE/information_schema devolverem o
 * mesmo nome. Sem ele, FLOAT sempre voltava como DOUBLE: um `mysqldump`
 * deste servidor achatava a declaracao, e o GLPI (que declara varias
 * colunas FLOAT) via a tabela como divergente do esquema oficial. Bit
 * novo em vez de reaproveitar `.dec` -- esse campo JA' tem uso real em
 * `Type_double` (casas decimais de exibicao, ver `Tvar_double`), e
 * hospedar os dois sentidos ali faria um `FLOAT` sem casas declaradas
 * herdar a marca e formatar o valor com uma precisao que ninguem pediu.
 * Bit 0 (sem `Fl`) preserva o comportamento anterior em todo catalogo
 * existente, que so' conhecia DOUBLE.
 */
#define	Fl	0x2000

/**
 * @name Posição da coluna dentro da chave composta
 *
 * Sem isto a ordem das colunas na chave é a ordem dos campos no dataset, que
 * não tem relação com a ordem declarada no índice. Irrelevante para
 * unicidade, decisivo para busca por prefixo: quem é o primeiro campo define
 * quais consultas o índice atende.
 *
 * São 2 bits, ou seja posições 0..3 — cobre índice composto de até 4 colunas
 * (o máximo do schema do Zabbix). Campos além da posição 3 entram na ordem do
 * dataset, depois dos ordenados.
 * @{ */
#define	Icp_shift	13
#define	Icp_mask	0x6000
#define	Icp(n)		(((n) << Icp_shift) & Icp_mask)	/**< Posição `n` (0..3) na chave. */
#define	Icp_of(i)	(((i) & Icp_mask) >> Icp_shift)
/** @} */
/** @} */

/** @brief Flags de navegação em Tfile. @ingroup core */
#define	Tfile_flg_pkey		0x0100 /**< Usar chave primária na navegação do link. */
#define	Tfile_flg_nextkey	0x0800 /**< Avançar para próxima chave. */
#define	Tfile_flg_homerec	0x1000 /**< Posicionar no primeiro registro. */
#define	Tfile_flg_endrec	0x2000 /**< Posicionar no último registro. */
#define	Tfile_flg_nextrec	0x4000 /**< Avançar para o próximo registro. */
#define	Tfile_flg_prevrec	0x8000 /**< Retroceder para o registro anterior. */
#define	Tfile_flg_minor		Tfile_flg_down /**< Alias: direção descendente. */
#define	Tfile_flg_major		Tfile_flg_up   /**< Alias: direção ascendente. */
#define	Tfile_flg_keynext	(Tfile_flg_pkey | Tflat_flg_next)
#define	Tfile_flg_keyprev	(Tfile_flg_pkey | Tflat_flg_prev)
#define	Tfile_flg_initrec	0x0001 /**< Inicializar buffer do registro ao abrir. */
#define	Tfile_flg_default	0x0000 /**< Sem flags adicionais. */

/* Bancos abertos usam um vetor dinamico de ponteiros e Tdb alocados
 * individualmente, sem teto fixo por processo. Os handles permanecem
 * estaveis ate Tdb_close(); chamadas repetidas de Tdb_open() para o mesmo
 * nome compartilham o handle. O servidor aplica seu proprio limite. */
/**
 * @brief Máximo de tabelas por banco de dados.
 * @ingroup core
 *
 * Era 128, depois 512 (2026-08-04, pra caber schemas de terceiros — o do
 * Zabbix server tem 207 tabelas). Desde então `Tdb_open` reserva
 * `db->i` com `mmap(..., MAP_NORESERVE)` em vez de `calloc`
 * (`dbschip.c`, `Tdb_open`/`Tdb_close`), então o teto alto não custa RAM:
 * o Linux só compromete memória física nas páginas que `nfiles` realmente
 * tocar, não no bloco inteiro reservado. O motivo de existir um teto (e de
 * `db->i` nunca poder crescer via `realloc`) é a estabilidade de endereço —
 * dezenas de lugares na lib e as macros `P_<banco>` de cada dataset
 * compilado guardam `Tfile*`/`Tvar*` calculados como `db->i + tableid` sem
 * revalidar; mover o bloco os deixaria pendurados.
 *
 * `nfiles` e `cdfile` (o código da tabela relacionada em campos `Pt`/`Lt`)
 * são `Tshort` (16 bits, teto 32767); este valor fica bem abaixo disso pra
 * sobrar margem em aritmética como `tableid + 1`.
 */
#define	Tdb_max_tables		16384
#define	Tdb_flg_lockindex	0x01 /**< @brief Bloquear arquivo de índice. @ingroup flatfile */
#define	Tdb_flg_lockrecord	0x02 /**< @brief Bloquear registro individual. @ingroup flatfile */

#define	Tfile_key_read		2

/** @brief Flags de link: fases do protocolo de relacionamento. @ingroup links */
#define	Tdb_flg_link_false	0x0001 /**< Fase de validação do link (pré-escrita). */
#define	Tdb_flg_link_true	0x0002 /**< Fase de efetivação do link (pós-escrita). */
#define	Tdb_flg_link_rd		0x0004 /**< Leitura do registro pai durante o link. */
#define	Tdb_flg_link_wr		0x0008 /**< Reescrita do registro pai após o link. */
#define	Tdb_flg_link_fase1	(Tdb_flg_link_false | Tdb_flg_link_rd)  /**< Fase 1: validar e ler pai. */
#define	Tdb_flg_link_fase2	(Tdb_flg_link_true | Tdb_flg_link_wr)   /**< Fase 2: confirmar e gravar pai. */

#define	Tflat_mmap_min_size	4096 		// Mínimo para usar mmap (evita overhead em arquivos muito pequenos)
#define Tflat_chunk_size	8192		// Multiplicado por recsize


//#define	Tkey_max_key_size	64
/*
#define	Tkey_nodes_bits		2
#define	Tkey_levels_per_byte	(8 / Tkey_nodes_bits)
#define	Tkey_itens_per_node	(1 << Tkey_nodes_bits)
#define	Tkey_node_size		(Tkey_itens_per_node * sizeof(Trec))
#define	Tkey_level_max		(Tkey_max_key_size * Tkey_levels_per_byte)
#define	Tkey_chunk_size		(Tkey_node_size * Tdb_node_max)
*/


#define	Tkey_pos_null	0x8000000000000000
#define	DISPLAY_REC	19

#define	Tkey_pos_mask	(Tkey_pos_null - 1)

/*
#define	Tfile_mode_output	0x0001
#define	Tfile_mode_input	0x0002
#define	Tfile_mode_io		0x0004
#define	Tfile_mode_inuse	0x0020
#define	Tfile_mode_clear	0x0040
#define	Tfile_mode_deep		0x0080
#define	Tfile_mode_temp		0x0100
#define	Tfile_mode_nopath	0x0400
*/


#define	f_null			(-1)
#define	f_end			(-2)

#define	MAXGD			9

/**
 * @brief Iterador interno de um extremo de um relacionamento.
 * @ingroup links
 *
 * Usado internamente por @ref Tlink para rastrear o estado de navegação
 * em um dos lados (pai ou filho) de um relacionamento 1:N.
 */
typedef	struct {
	Tfile	*p;   /**< Tabela deste extremo do relacionamento. */
	Tvar	*v;   /**< Campo de chave que conecta ao outro extremo. */
	Tlnk	lf;   /**< Arquivo `.lkn` deste lado: par de ponteiros indexado 1:1
	                   pelo recid de `p` (ver @ref Tlnk_get / @ref Tlnk_put). */
} Tlinki;

/**
 * @brief Descritor de um relacionamento 1:N entre duas tabelas.
 * @ingroup links
 *
 * Cada `Tlink` representa uma aresta do grafo de relacionamentos do banco.
 * A tabela pai (`m`) mantém, no seu `.lkn`, os ponteiros para o primeiro e
 * último filho; a tabela filha (`s`) mantém, no dela, os ponteiros para o
 * registro anterior e o próximo na lista — formando uma lista duplamente
 * encadeada fora do registro de ambas as tabelas.
 *
 * Os links são preenchidos automaticamente por @ref Tdb_write,
 * @ref Tdb_rewrite e @ref Tdb_delete.
 */
typedef	struct {
	Tshort	flg;  /**< Flags de estado da iteração (@ref Tfile_flg_pkey, etc.). */
	Tshort	erro; /**< Código de erro da última operação de link. */
	Tlinki	m;    /**< Extremo mestre (tabela pai, 1). */
	Tlinki	s;    /**< Extremo escravo (tabela filho, N). */
} Tlink;

/**
 * @brief Descritor de Foreign Key com lista encadeada .lkn (Pt/Lt estendido).
 */
typedef struct Tfklink {
	Tchar	cname[SCHIP_NAME_SIZE]; /**< Nome da constraint (ex: "c_hosts_1"). */
	Tshort	flg;  /**< Flags de estado da iteração (@ref Tfile_flg_pkey, etc.). */
	Tshort	erro; /**< Código de erro da última operação de link. */
	Tlinki	m;    /**< Extremo mestre (tabela pai, 1). */
	Tlinki	s;    /**< Extremo escravo (tabela filho, N). */
	Tshort	ondel; /**< Ação referencial: 0 = RESTRICT/NO ACTION, 1 = CASCADE, 2 = SET NULL. */
	Tshort	onupd; /**< Ação referencial no UPDATE. */
	Tkey	*mk;   /**< Índice da PK do pai para resolução rápida valor -> recid. */
	Trec parent; /**< Pai resolvido na primeira fase da escrita. */
	Trec cascade_parent; /**< Recid transitorio preservado durante cascatas. */
} Tfklink;



/**
 * @brief Descritor de uma tabela (arquivo) do banco de dados.
 * @ingroup core
 *
 * `Tfile` é o handle central para todas as operações sobre uma tabela.
 * A aplicação declara um array estático de `Tfile` para descrever o schema
 * e obtém um ponteiro de volta após @ref Tdb_open.
 *
 * Campos de maior interesse para o usuário da biblioteca:
 * - @c F        — array de campos (@ref Tvar).
 * - @c t        — metadados da tabela (nome, tipo, número de campos).
 * - @c f        — handle de baixo nível do arquivo flat-file (@ref Tflat).
 * - @c db       — banco de dados proprietário.
 * - @c nlinks   — número de relacionamentos desta tabela.
 * - @c status   — modo de operação corrente (`Tvar_perms_inc`, `_alt`, `_exc`).
 *
 * @note Não construa um `Tfile` manualmente. Declare o descritor estático e
 *       deixe @ref Tdb_open preencher os demais campos.
 */
typedef struct	Tfile {
	Tvar	*F;       /**< Array de campos (Tvar). O índice 0 é reservado; campos reais começam em 1. */
	s_table	t;        /**< Metadados: nome (`t.id`), tipo (`t.type`), número de campos (`t.nf`). */
	Tfile	*detail;  /**< Tabela de detalhe vinculada (uso interno de relatórios). */
	Treport	*r;       /**< Descritor de relatório associado a esta tabela. */
	Tflat	*f;       /**< Handle do arquivo flat-file (acesso de baixo nível). */
	Tlink	*plinks;  /**< Array de todos os relacionamentos desta tabela. */
	Tlink	*plink;   /**< Ponteiro para o relacionamento corrente (usado por @ref Tdb_forlist). */
	Tlnk	*pmasters; /**< Arquivos `.lkn` onde esta tabela e o lado mestre (campos `Lt` + blob), um por campo. */
	Tfklink	*pfklinks; /**< Array de links de Foreign Key onde esta tabela é filha/escrava. */
	Tlnk	*pfkmasters; /**< Vistas dos slots de mestre no arquivo compartilhado. */
	Tlnk *fkfiles; /**< Dois arquivos compartilhados: filho [0] e pai [1]. */
	Tvoid	(*init)(Tfile *); /**< Callback chamado após a tabela ser aberta. */
	Tvoid	*tmp;     /**< Buffer temporário de uso interno. */
	Tdb	*db;      /**< Banco de dados proprietário desta tabela. */
	Tvar	**blob;   /**< Array de campos blob associados. */
	s_index	*indexes; /**< Chaves adicionais independentes dos flags dos campos. */
	Ttype	param;    /**< Parâmetro de tipo auxiliar. */
	Trec	*mat;     /**< Array de posições para navegação em lista (TUI). */
	Trec	(*selecao)(Tfile *, Tshort); /**< Callback de seleção customizada. */
	Tint	status;   /**< Modo corrente: `Tvar_perms_inc` (inserção), `_alt` (alteração), `_exc` (exclusão). */
	Tint	(*edit)(Tfile *, Tint);   /**< Callback de edição do formulário TUI. */
	Tint	perms;    /**< Máscara de permissões CRUD da tabela. */
	Tint	mode;     /**< Flags de modo de abertura (interno). */
	Tint	menuflg;  /**< Flags do menu TUI associado. */
	Tint	(*display)(Tfile *, Tchar *, Tint, Tint); /**< Callback de exibição customizada. */
	Tshort	(*edit_events)(Tfile *, Tvar *, Tshort, Tshort); /**< Callback de eventos de teclado no formulário. */
	Tshort	(*func_padrao)(Tfile *, Tshort); /**< Callback para operações CRUD padrão. */
	Tshort	(*keyfunc)(Tfile *, Tshort);     /**< Callback para teclas de função. */
	Tshort	*validos;  /**< Lista de campos válidos para entrada no formulário. */
	Tshort	tableid;   /**< Índice desta tabela dentro do array `db->i`. */
	Tshort	flg;       /**< Flags de estado da tabela (interno). */
	Tshort	ret;       /**< Valor de retorno da última operação de interface. */
	Tshort	maxs;      /**< Número máximo de linhas exibidas na lista TUI. */
	Tshort	cnt;       /**< Contador auxiliar de uso geral. */
	Tshort	nblob;     /**< Número de campos blob nesta tabela. */
	Tshort	nlinks;    /**< Total de relacionamentos com outras tabelas. */
	Tshort	nmasters;  /**< Total de campos onde esta tabela e o lado mestre (Lt + blob). */
	Tshort	nfklinks;  /**< Total de Foreign Keys onde esta tabela e filha. */
	Tshort	nfkmasters; /**< Total de Foreign Keys onde esta tabela e mestre. */
	Tshort	nindexes;  /**< Numero de entradas em indexes. */
	Tshort	opt;       /**< Opção selecionada no menu. */
	Tshort	field;     /**< Índice do campo com foco no formulário. */
	Tshort	lin;       /**< Linha corrente na janela TUI. */
	Tshort	linhas;    /**< Número de linhas da janela TUI. */
	Tshort	colunas;   /**< Número de colunas da janela TUI. */
	Tshort	nelem;     /**< Número de elementos no array `elem`. */
	Tshort	buflen;    /**< Tamanho do buffer de exibição. */
	Tshort	col;       /**< Coluna corrente na janela TUI. */
	Tshort	coli;      /**< Coluna inicial do formulário. */
	Tshort	keylen;    /**< Tamanho da chave de índice em bytes. */
	Tmemo	setkeys[32]; /**< Configuração de até 32 índices alternativos. */
	Tchar	**elem;    /**< Array de strings para listas de seleção. */
	Tchar	*tit;      /**< Título exibido na janela TUI. */
	Tchar	flgmax;    /**< Flag de limite máximo atingido. */
	Tchar	tp;        /**< Tipo auxiliar de contexto. */
	Tchar	align;     /**< Alinhamento do título (`ALIGN_LEFT`, `ALIGN_CENTER`, `ALIGN_RIGHT`). */
	/* Defaults avaliados ao criar uma linha. Fica no fim por compatibilidade
	 * ABI; o vetor tem `t.nf` entradas e e' persistido no arquivo .def. */
	Tuchar	*dyn_defaults;
	/* Origem da PRIMARY KEY SQL, persistida no .def.  0 = sem PRIMARY;
	 * positivo = posicao (base 1) em f->pkeys; negativo = indice adicional
	 * em `indexes` (-1 = indexes[0]).  Sem isso a primeira UNIQUE era
	 * anunciada incorretamente como PRIMARY pelas interfaces SQL. */
	Tshort	primary_key;
} Tfile;
/**
 * @brief Contexto de um banco de dados aberto.
 * @ingroup core
 *
 * `Tdb` é o handle de mais alto nível da biblioteca. Um ponteiro para `Tdb`
 * é retornado por @ref Tdb_open e deve ser passado para todas as funções que
 * operam no nível do banco de dados.
 *
 * A aplicação normalmente não constrói um `Tdb` diretamente — use @ref Tdb_open.
 *
 * Campos de maior interesse para o usuário:
 * - @c id      — nome do banco (string, até 63 caracteres).
 * - @c i       — array de tabelas abertas (`Tfile[nfiles]`).
 * - @c nfiles  — número de tabelas no banco.
 * - @c flg     — flags de estado (ex.: `Tdb_flg_opened`).
 * - @c userid  — chave do usuário autenticado corrente.
 */
typedef struct	Tdb {
	Tchar	id[64];     /**< Nome do banco de dados (usado para localizar o diretório de dados). */
	Tshort	nfiles;     /**< Número de tabelas abertas neste banco. */
	Tfdata	d;          /**< Descriptor de layout das tabelas (cópia do `Tfdata` passado ao open). */
	s_table	*rtable;    /**< Ponteiro para a tabela de metadados de tabelas no schema. */
	s_field	*rfield;    /**< Ponteiro para a tabela de metadados de campos no schema. */
	s_index	*rindex;    /**< Registro corrente do catalogo de indices adicionais. */
	Trec	userid;     /**< Chave do registro de usuário autenticado (@ref a_user). */
	Tfile	*aux;       /**< Tabela auxiliar de uso interno. */
	Tfile	*ptable;    /**< Tabela de metadados de tabelas (schema). */
	Tfile	*pfield;    /**< Tabela de metadados de campos (schema). */
	Tfile	*pindex;    /**< Catalogo persistente de indices adicionais. */
	Tfile	*puser;     /**< Tabela de usuários. */
	Tfile	*i;         /**< Array de tabelas do banco (índice 0 = primeira tabela da aplicação). */
	Tfile	*model;     /**< Dataset compilado desejado (`N_*`) usado por migrate/dataset. */
	Tvar	*password;  /**< Campo de senha do usuário corrente. */
	Tvar	*v;         /**< Campo auxiliar de uso interno. */
	Ttype	arg;        /**< Argumento de tipo passado entre operações. */
	Tint	flg;        /**< Flags de estado (ver `Tdb_flg_*`). */
	Tshort	(*perms)(Tdb *, Tfile *);  /**< Callback de verificação de permissões por tabela. */
	Tshort	(*dbsite)(Tflow *);        /**< Callback de roteamento HTTP/REST. */
	Tshort	(*dbws)(Tflow *);          /**< Callback de leitura de dados WebSocket. */
	Tshort	(*migrate_convert)(Tfile *dstfile, Tvar *dst, Tfile *srcfile, Tvar *src); /**< Conversão customizada por campo durante `-o migrate -x`. */
	Tvoid	*handle;    /**< Handle genérico (ex.: conexão TLS, contexto de plugin). */
	Ttime	time;       /**< Timestamp da última operação. */
	Tlong	bytes;      /**< Total de bytes processados (diagnóstico). */
	Tlong	contador;   /**< Contador de registros processados. */
	Tlong	erros;      /**< Contador de erros encontrados. */
	Tlong	correcoes;  /**< Contador de correções aplicadas automaticamente. */
	Tshort	cnt;        /**< Contador de argumentos de linha de comando não reconhecidos. */
	Tshort	type;       /**< Tipo de dado corrente (usado por `--type` na CLI). */
	Tshort	tableid;    /**< ID da tabela selecionada via `-t` na CLI. */
	Tshort	pipein;     /**< Descritor de arquivo de pipe de entrada. */
	/**
	 * @brief Transação em andamento (`Tdb_trans *`), ou NULL.
	 *
	 * Campo no FIM da struct: `Tdb` é público e um binário já compilado não
	 * pode ver os offsets anteriores mudarem. NULL fora de transação, e todo
	 * o caminho de escrita testa este ponteiro antes de qualquer outra coisa
	 * — quem não usa `Tdb_begin()` não paga nada.
	 */
	Tvoid	*trans;

	Tchar	**argv;     /**< Argumentos de linha de comando (passados a @ref Tdb_opts). */
	Tchar	*user;      /**< Nome de usuário para autenticação (`-u`). */
	Tchar	*pass;      /**< Senha para autenticação (`-p`). */
	Tchar	*cmd;       /**< Nome do comando (basename de argv[0]). */
	Tchar	*strcmd;    /**< Comando string (ex.: `xmlimport`) passado via `-o`. */
	Tchar	*file;      /**< Caminho de arquivo de entrada/saída (`-f`). */
	Tchar	*desc;      /**< Descrição textual do banco. */
	Tchar	*infile;    /**< Arquivo de importação (`-i`). */
	Tchar	*campo;     /**< Nome do campo alvo de operação CLI (`-c`). */
	Tchar	*json;      /**< String JSON de entrada (`-j`). */
	Tchar	*typestr;   /**< Nome do tipo selecionado via `--type`. */

	/**
	 * @brief Descritor do `<tabela>.schema.gen`, guardado entre comandos.
	 *
	 * Guardado como `fd + 1` para que ZERO signifique "ainda nao aberto":
	 * `Tdb` chega zerado das varias formas de alocacao, e zero e' descritor
	 * valido (stdin). Campo no FIM da struct pela mesma razao que `trans`.
	 *
	 * Existe por medicao: `Tdb_schema_generation()` roda A CADA COMANDO para
	 * detectar DDL de outra conexao, e abria o arquivo toda vez. Enquanto
	 * nenhum DDL o cria, o `open` FALHA -- e o custo nao e' a falha, e' a
	 * resolucao do caminho no kernel. Medido no benchmark: 65.305 `openat` e
	 * 163.314 `newfstatat` para 32.662 consultas, quase todos ENOENT, com
	 * dois tercos do tempo de CPU dentro do kernel.
	 */
	Tint	schema_genfd;
	Tulong fk_generation; /**< Geracao usada pelos handles de FK deste processo. */

	/**
	 * @brief Palavra COMPARTILHADA que diz qual processo tem transacao aberta.
	 *
	 * Mapeada `MAP_SHARED` de `<tabela de catalogo>.trans`, entao todos os
	 * processos que abrem o banco enxergam a mesma. Guarda o PID do dono, ou
	 * zero.
	 *
	 * Existe porque a isolacao era POR PROCESSO: o schipmyserver ja' suspendia
	 * as demais conexoes DO MESMO worker enquanto a transacao estava aberta,
	 * mas duas conexoes em workers diferentes nao se enxergavam -- verificado
	 * com dois clientes, um lia o valor nao confirmado do outro e depois do
	 * rollback o valor voltava. A garantia dependia de em qual worker a
	 * conexao caiu, que e' pior que nao ter garantia nenhuma.
	 *
	 * E' uma LEITURA DE MEMORIA, sem syscall: quem nao esta' em transacao paga
	 * o custo de ler uma palavra por comando.
	 */
	Tvoid	*transown;
	Tint	transfd;
	Tvoid	*reidx_map;
	Tint	reidx_fd;
} Tdb;
/** @addtogroup core
 *  @{
 */

/**
 * @brief Abre um banco de dados existente.
 * @param name   Nome do banco (subdiretório dentro de `/schip/data/`).
 * @param argv   Argumentos de linha de comando (ou NULL para uso programático).
 * @param flg    Combinação de flags `Tdb_flg_*` (ex.: `Tdb_flg_hash | Tdb_flg_init`).
 * @param fdata  Array `Tfdata[]` com o layout das tabelas, terminado por entrada vazia.
 * @param files  Array `Tfile[]` com os descritores das tabelas.
 * @param init   Callback chamado após o banco ser aberto (ou NULL).
 * @return Ponteiro para o `Tdb` aberto, ou termina o processo com erro.
 * @note Use `Tdb_flg_create` para criar o banco se não existir.
 */
/* Raiz associada ao Fleet: a lib compartilhada descobre o agente e carrega
 * o modulo opcional antes de abrir arquivos. A API antiga continua valida;
 * escritas suportadas sem BEGIN usam transacao implicita por operacao.
 * Falha de agente/modulo recusa a abertura; nunca cai para escrita local.
 * Hospedeiros pre-fork preservam sua coordenacao propria. */
Tdb*	Tdb_open(Tchar *name, Tchar **argv, Tint flg, Tfdata *fdata, Tfile *files, Tvoid(*init)(Tdb *));
Tint Tdb_catalog_name_bytes(Tvoid);

/**
 * @brief Cria e abre um novo banco de dados.
 *
 * Equivalente a @ref Tdb_open com `Tdb_flg_create` implícito.
 * Falha se o banco já existir, a menos que `Tdb_flg_reset` também seja passado.
 *
 * @param name   Nome do banco.
 * @param argv   Argumentos de linha de comando (ou NULL).
 * @param flg    Flags `Tdb_flg_*`.
 * @param fdata  Layout das tabelas, ou NULL para criar somente o catálogo.
 * @param files  Descritores das tabelas, ou NULL para criar banco vazio.
 * @param init   Callback pós-abertura (ou NULL).
 * @return Ponteiro para o `Tdb` criado, ou termina o processo com erro.
 * @note Com @p fdata e @p files NULL, cria um banco vazio; tabelas posteriores
 *       devem ser adicionadas com @ref Tdb_schema_addtable.
 */
Tdb*	Tdb_new(Tchar *name, Tchar **argv, Tint flg, Tfdata *fdata, Tfile *files, Tvoid(*init)(Tdb *));

/**
 * @brief Fecha um banco de dados e libera todos os recursos.
 * @param flg  Flags de fechamento (0 para comportamento padrão).
 * @param db   Handle do banco a fechar.
 */
Tvoid	Tdb_close(Tint flg, Tdb *db);

/**
 * @name Transação com desfazer em memória
 *
 * Entre `Tdb_begin()` e `Tdb_commit()`, cada `Tdb_write`/`Tdb_rewrite`/
 * `Tdb_delete` guarda a imagem anterior do registro; `Tdb_rollback()` desfaz
 * na ordem inversa.
 *
 * O que ISTO NÃO É, dito de frente:
 *
 * - **Não há isolamento.** A leitura nesta engine não toma lock nenhum (é de
 *   onde vem a velocidade), então outra conexão enxerga o dado antes do
 *   commit. Dar isolamento exigiria travar ou versionar a leitura.
 * - **Não há atomicidade em queda.** O desfazer vive em memória: um processo
 *   que morre no meio deixa a transação aplicada pela metade.
 *
 * **Tabela com `Pt`/`Lt` participa da transação.** A primeira alteração de cada
 * célula do `.lkn` guarda a imagem anterior (`Tdb_linkundo`), e o
 * `Tdb_rollback()` restaura os ponteiros depois dos registros, na ordem
 * inversa — a lista volta ao estado de antes do `Tdb_begin()`.
 *
 * Campo de comprimento variável também não é mais recusado: o conteúdo que
 * transborda vai para `<tabela>.<campo>.var` em modo APPEND e o registro
 * guarda offset e tamanho, então desfazer o registro já devolve o offset
 * antigo, que aponta para o conteúdo antigo, intacto. O transbordo da operação
 * abortada fica como espaço ocioso que a compactação recolhe — não é
 * corrupção.
 * @{ */
Tint	Tdb_begin(Tdb *db);
Tint	Tdb_commit(Tdb *db);
Tint	Tdb_rollback(Tdb *db);
/* Provedor opcional de transacao, por processo (NULL: caminho local).
 * 0: continuar no motor; ERRO: recusa. Begin/commit/rollback aceitam tambem
 * 1: operacao concluida pelo provedor. Demais eventos so' permitem/recusam.
 * O provedor deve filtrar seus handles e proteger chamadas locais recursivas.
 * Nao muda o layout de Tdb nem instala dependencia do modulo Fleet. */
enum { Tdb_tx_begin = 1, Tdb_tx_commit, Tdb_tx_rollback, Tdb_tx_write,
       Tdb_tx_checkpoint, Tdb_tx_savepoint, Tdb_tx_close,
       Tdb_tx_operacao, Tdb_tx_sucesso, Tdb_tx_falha };
typedef Tint (*Tdb_trans_provider_fn)(Tdb *db, Tint evento, Tfile *p);
extern Tdb_trans_provider_fn Tdb_trans_provider;
/** Confirma o que a transacao gravou ate' aqui e a mantem aberta, com a posse
 * do banco. Fronteira para DDL dentro de transacao (ver dbschip.c). */
Tint	Tdb_trans_checkpoint(Tdb *db);
Tint Tdb_savepoint(Tdb *db, const Tchar *name);
Tint Tdb_rollback_to(Tdb *db, const Tchar *name);
Tint Tdb_release_savepoint(Tdb *db, const Tchar *name);
/** Registra a imagem de um catalogo auxiliar para rollback transacional. */
Tint Tdb_undo_file(Tfile *table,const Tchar *path);
/** True se há transação em andamento. */
Tbool	Tdb_intrans(Tdb *db);

/**
 * Trava a tabela ate' o fim da transacao corrente (`SELECT ... FOR UPDATE`).
 *
 * Fora de transacao nao faz nada: nao ha' ponto de liberacao definido, e e' o
 * mesmo que o MySQL faz com FOR UPDATE em autocommit. Sem deteccao de
 * deadlock -- ver o comentario da implementacao.
 */
Tint	Tdb_lock_table(Tfile *p);
/** @} */

/*
 * `Tdb_opts()` e `Tdb_cmd()` NAO sao declarados aqui de proposito: a camada de
 * linha de comando (-d, -o, -u, -p, -t, -f, -v) pertence a ferramenta
 * `dbschip-admin`, nao a libschip. `Tdb_open()` apenas guarda o ponteiro em
 * `db->argv`; nada em libschip.so/.a interpreta `argv` nem preenche
 * `db->strcmd`. Uma aplicacao que queira a mesma CLI implementa a sua.
 */

/**
 * @brief Escreve ou insere um registro na tabela.
 *
 * Se `key == Tflat_flg_newrec`, insere um novo registro e retorna
 * a chave atribuída. Caso contrário, sobrescreve o registro na posição
 * indicada por `key`.
 *
 * Atualiza automaticamente os índices e os ponteiros de link (relacionamentos).
 * Dispara o callback `f->write` antes e depois da escrita, se definido.
 *
 * @param p    Tabela de destino (deve estar posicionada com o registro em `p->f->rec`).
 * @param key  `Tflat_flg_newrec` para inserção, ou chave flat existente para atualização.
 * @return Chave flat do registro gravado, ou `ERRO` em caso de falha.
 */
Trec	Tdb_write(Tfile *p, Trec key);

/**
 * @brief Implementa a semantica de REPLACE sob um unico lock.
 *
 * Remove todas as linhas que conflitam com a imagem corrente em qualquer
 * chave unica (inclusive composta) e insere a nova imagem antes de liberar
 * os locks da tabela e relacionamentos.
 *
 * @param p        Tabela com a nova imagem em `p->f->rec`.
 * @param ndeleted Recebe quantas linhas conflitantes foram removidas.
 * @return Recid inserido, ou ERRO.
 */
Trec	Tdb_replace(Tfile *p, Tint *ndeleted);

/** Callback usado por Tdb_upsert para alterar a linha conflitante. */
typedef Tvoid (*Tdb_upsert_fn)(Tfile *p, Tvoid *ctx);
/**
 * @brief Insere ou atualiza uma linha conflitante sob um unico lock.
 * @param p        Tabela com a imagem candidata em `p->f->rec`.
 * @param update   Callback que aplica as atribuicoes sobre a linha existente.
 * @param ctx      Contexto entregue ao callback.
 * @param affected Recebe 1 (insert), 2 (update alterado) ou 0 (sem mudanca).
 */
Trec	Tdb_upsert(Tfile *p, Tdb_upsert_fn update, Tvoid *ctx, Tint *affected);
Trec	Tdb_upsert_key(Tfile *p, Tkey *target, Tdb_upsert_fn update, Tvoid *ctx, Tint *affected);

/**
 * @brief Reescreve o registro corrente (atualização in-place).
 *
 * Detecta campos alterados, atualiza os índices afetados e reorganiza
 * os ponteiros de link se um campo de relacionamento mudou.
 * Exige que o registro tenha sido previamente lido (posicionado).
 *
 * @param p  Tabela com o registro corrente a atualizar.
 * @return Chave flat do registro atualizado, ou `ERRO`.
 */
Trec	Tdb_rewrite(Tfile *p);

/**
 * @brief Exclui um registro pelo seu número de registro (flatkey).
 *
 * Marca o registro como deletado, remove seus índices, desfaz os ponteiros
 * de link e cascateia a exclusão para listas filhas com flag `Lt`.
 *
 * @param p        Tabela que contém o registro.
 * @param flatkey  Número de registro retornado por @ref Tdb_write.
 * @return O `flatkey` excluído, ou `ERRO`.
 */
Trec	Tdb_delete(Tfile *p, Trec flatkey);

/**
 * @brief Retorna o handle de uma tabela pelo nome.
 * @param db    Handle do banco.
 * @param name  Nome da tabela (string `t.id`).
 * @return Ponteiro para o `Tfile`, ou NULL se não encontrada.
 */
Tfile	*Tdb_filebyname(Tdb *db, char *name);

/**
 * @brief Retorna o índice numérico de uma tabela pelo nome.
 * @param db    Handle do banco.
 * @param name  Nome da tabela.
 * @return Índice >= 0, ou `ERRO` se não encontrada.
 */
Tint	Tdb_codbyname(Tdb *db, char *name);

/**
 * @brief Abre uma tabela individual a partir de seu ID numérico.
 * @param db  Handle do banco.
 * @param id  Índice da tabela em `db->i`.
 * @return Ponteiro para o `Tfile`, ou NULL.
 */
Tfile	*Tdb_opentable(Tdb *db, Tshort id);

/**
 * @brief Fecha uma tabela individual.
 * @param p  Tabela a fechar.
 * @return `Ok` ou `ERRO`.
 */
Tshort	Tfile_close(Tfile *p);

/**
 * @brief Itera para a próxima tabela no banco.
 *
 * Usada pela macro @ref Tdb_fortable.
 *
 * @param db   Handle do banco.
 * @param p    Ponteiro corrente (inicie com `db->i`).
 * @param flg  `Tdb_flg_systables` para incluir tabelas de sistema.
 * @return Próximo `Tfile` válido, ou NULL ao final.
 */
Tfile	*Tdb_next(Tdb *db, Tfile *p, Tint flg);

/**
 * @brief Aplica uma função callback a todas as tabelas do banco.
 * @param db     Handle do banco.
 * @param funcao Callback `void f(Tdb*, Tfile*, Tshort)`.
 * @param flg    Flags passadas ao callback.
 */
Tvoid	Tdb_nextfile(Tdb *db, Tvoid (*funcao)(Tdb *, Tfile *, Tshort), Tshort flg);

/**
 * @brief Lê recursivamente todos os campos de chave estrangeira de um registro.
 *
 * Para cada campo com `cdfile != f_null` e sem flag `Lt`, lê o registro
 * pai apontado. Útil para resolver todos os lookups de uma vez antes de exibir.
 *
 * @param p  Tabela com o registro corrente já lido.
 * @return `Ok` se todos os relacionamentos foram resolvidos, `ERRO` se algum falhou.
 */
Tshort	Tdb_readeep(Tfile *p);

/**
 * @brief Calcula o hash de verificação de estrutura do banco.
 * @param db   Handle do banco.
 * @param buf  Buffer de destino (pelo menos 33 bytes para MD5 hex).
 * @return Ponteiro para `buf`.
 */
Tchar	*Tdb_gethash(Tdb *db, Tchar *buf);

/**
 * @brief Configura os ponteiros de função da interface do banco.
 * @param db  Handle do banco.
 * @param p1  Ponteiro para o callback de permissões por tabela.
 * @param p2  Ponteiro para o callback de roteamento HTTP/REST (dbsite).
 * @param p3  Ponteiro para o callback WebSocket (dbws).
 * @param p4  Ponteiro para o handle de conexão (SSL/plugin).
 * @param p5  Ponteiro reservado para uso futuro.
 */
/** Aloca os cinco vetores que `Tdb_setup` preenche (um por tabela), para quem
 *  cria banco sem dataset compilado. Devolve ERRO se faltar memoria. */
Tint	Tdb_fdata_alloc(Tfdata *z, Tint ntables);
Tvoid	Tdb_setup(Tdb *db, Tvoid **p1, Tvoid **p2, Tvoid **p3, Tvoid **p4, Tvoid **p5);

/**
 * @brief Retorna o caminho completo do arquivo de dados de uma tabela.
 * @param db   Handle do banco.
 * @param p    Tabela (ou NULL para o diretório do banco).
 * @param buf  Buffer de destino (pelo menos `PATH_MAX` bytes).
 * @return Ponteiro para `buf`.
 */
Tchar	*Tdb_getpath(Tdb *db, Tfile *p, Tchar *buf);

/** @} */ /* addtogroup core */

/** @addtogroup fields
 *  @{
 */

/**
 * @brief Inicializa o buffer de registro com valores padrão.
 *
 * Zera os campos numéricos e preenche os campos de texto com espaços.
 * Deve ser chamado antes de preencher um novo registro para inserção.
 *
 * @param p    Tabela a inicializar.
 * @param flg  `True` para usar valor padrão do campo, `False` para zero puro.
 */
Tvoid	Tfile_initrec(Tfile *p, Tbool flg);
/** Consulta/altera o bit SQL NULL de um campo no buffer rec/def/old/tmp. */
Tbool   Tvar_isdbnull(Tvar *v, Tint flg);
Tvoid   Tvar_setnull(Tvar *v, Tint flg);
Tvoid   Tvar_clearnull(Tvar *v, Tint flg);
/** Marca todos os campos de uma imagem como NULL (uso de outer join). */
Tvoid   Tfile_setallnull(Tfile *p, Tint flg);
Tint    Tfile_default_save(Tfile *p);
Tshort  Tfile_default_dynamic(Tfile *p, Tshort field, Tuchar kind);
/** Registra a presenca da clausula DEFAULT; o chamador persiste com default_save. */
Tshort  Tfile_default_declaration(Tfile *p, Tshort field, Tbool declared);
Tbool   Tvar_default_declared(Tvar *v);
#define Tfile_dyn_none              0
#define Tfile_dyn_current_timestamp 1
/* DEFAULT CURRENT_TIME/CURTIME: mesma ideia do CURRENT_TIMESTAMP acima --
 * nao pode viver na imagem .def, que e' persistente e congelaria a hora do
 * CREATE. Nao existe ON UPDATE CURRENT_TIME em nenhum dos dois dialetos;
 * so' o bit de DEFAULT (nao o de onupdate) aceita este kind. */
#define Tfile_dyn_current_time      2
/* Bit independente do tipo de DEFAULT: atualiza no UPDATE sem congelar ou
 * alterar o default de INSERT. */
#define Tfile_dyn_onupdate_current_timestamp 0x80
#define Tfile_dyn_kind_mask          0x0f
#define Tfile_def_known              0x20
#define Tfile_def_declared           0x40
Tshort  Tfile_onupdate_dynamic(Tfile *p, Tshort field, Tuchar kind);
/** Grava na imagem `.def` os DEFAULT declarados no dataset (`Tvar.d`/`Tvar.dnull`).
 *  Chamado por Tdb_new(); so' faz sentido na criacao do banco. */
Tint    Tfile_default_apply(Tfile *p);
/** Prepara em `tmp` o valor natural de cada tipo (referencia de Tdb_defaultstr). */
Tvoid   Tdb_defaultbase(Tfile *p);
/** Texto do DEFAULT gravado em `.def`, escapado para C/JSON, ou NULL se a
 *  coluna nao tem default proprio. Exige Tdb_defaultbase() antes. */
Tchar  *Tdb_defaultstr(Tvar *v, Tchar *buf, Tint sz);
/** Dump binario autodescrito do banco (ver src/dbbackup.c). Saida em `db->file`
 *  ou stdout; honra `-t` para uma tabela so'. */
Tint    Tdb_backup(Tdb *db);
/* Extensible, table-owned object metadata. IDs are independent of column
 * ordinals. Values are optional annotations, except the reserved mandatory
 * column/table identities (their reserved kinds, object 0, property 1).
 * get: 1 found, 0 absent, ERRO invalid; put with NULL removes the key.
 * The binary import/export envelope is versioned and endian independent. */
Tint Tdb_meta_get(Tfile *,uint32_t kind,uint64_t object,uint32_t property,Tbuf *);
Tint Tdb_meta_get_ex(Tfile *,uint32_t kind,uint64_t object,uint32_t property,Tbuf *,uint32_t *value_version);
Tint Tdb_meta_put(Tfile *,uint32_t kind,uint64_t object,uint32_t property,const void *,uint32_t);
Tint Tdb_meta_export(Tfile *,Tbuf *);
Tint Tdb_meta_import(Tfile *,const void *,size_t);
Tint Tdb_meta_validate(const void *,size_t);
#define Tdb_meta_max_bytes (1024u*1024u) /* current undo budget, not format limit */
/* Column IDs are local to a table incarnation. Read returns 1 found, 0 absent,
 * ERRO invalid; create initializes IDs for its current named columns. */
#define Tdb_meta_column_kind UINT32_C(0x53434f4c)
Tint Tdb_column_id(Tfile *,const Tchar *,uint64_t *,Tbool create);
#define Tdb_meta_table_kind UINT32_C(0x53435442)
#define Tdb_table_id_bytes 16
/* Opaque random table identity; backups retain it, DROP/recreate does not.
 * Both APIs return 1 found, 0 absent, ERRO invalid; outputs clear on failure. */
Tint Tdb_table_id(Tfile *,unsigned char id[Tdb_table_id_bytes],Tbool create);
Tint Tdb_column_identity(Tfile *,const Tchar *,unsigned char table_id[Tdb_table_id_bytes],uint64_t *column_id,Tbool create);
/* Named indexes stored in s_index; native keys in field flags are excluded. */
#define Tdb_meta_index_kind UINT32_C(0x53434958)
Tint Tdb_index_id(Tfile *,const Tchar *,uint64_t *,Tbool create);
Tint Tdb_index_identity(Tfile *,const Tchar *,unsigned char table_id[Tdb_table_id_bytes],uint64_t *index_id,Tbool create);
#define Tdb_meta_native_kind UINT32_C(0x53434e4b)
/* key_number selects a current zero-based Tkey slot, NOT a persistent ID.
 * Only unnamed native keys on user columns; named and recid keys return 0. */
Tint Tdb_native_index_id(Tfile *,Tint key_number,uint64_t *,Tbool create);
Tint Tdb_native_index_identity(Tfile *,Tint key_number,unsigned char table_id[Tdb_table_id_bytes],uint64_t *,Tbool create);
#define Tdb_meta_storage_kind UINT32_C(0x53435459)
/* Versioned storage description, not a SQL type declaration. Legacy codec 1
 * retains its existing architecture-dependent representation. Never write
 * this C struct to disk. The API returns 1 found, 0 absent, ERRO invalid. */
typedef struct {
    uint64_t column_id;
    uint32_t codec, version, type, width;
    int32_t scale;
    uint32_t elements, inline_bytes;
} Tdb_column_storage;
Tint Tdb_column_storage_get(Tfile *,const Tchar *,Tdb_column_storage *,Tbool create);
/** Le o dump de `db->infile` no banco aberto, casando os campos pelo NOME --
 *  o destino pode ter schema diferente do da origem. */
Tint    Tdb_restore(Tdb *db);
/** Cria o banco vazio com o schema do cabecalho do dump e devolve-o aberto.
 *  Usado quando o destino do restore ainda nao existe. */
Tdb    *Tdb_restore_create(Tchar *id, Tchar *path);
/** Cria o banco a partir do SCHEMA de um dump `-o json` (sem os dados) e
 *  devolve-o aberto. Os dados entram depois, com `jsonimport`. */
Tdb    *Tdb_json_create(Tchar *id, Tchar *path);

/**
 * @brief Define qual índice será usado nas operações de busca.
 * @param p      Tabela.
 * @param keynum Índice do índice (0 = primário).
 * @return `Ok` ou `ERRO`.
 */

/**
 * @brief Itera para o próximo campo válido de uma tabela.
 *
 * Usada pela macro @ref Tfile_forfield.
 *
 * @param p    Tabela.
 * @param v    Campo corrente (inicie com `p->F`).
 * @param flg  Máscara de permissão (ex.: `Tvar_perms_view_all`).
 * @return Próximo `Tvar` válido, ou NULL ao final.
 */
Tvar	*Tfile_next(Tfile *p, Tvar *v, Tint flg);

/**
 * @brief Busca um campo pelo nome.
 * @param p    Tabela.
 * @param str  Nome do campo (`f.name`).
 * @param flg  Máscara de permissão.
 * @return Ponteiro para o `Tvar`, ou NULL se não encontrado.
 */
Tvar	*Tfile_fieldbyname(Tfile *p, Tchar *str, Tint flg);

/**
 * @brief Busca um campo em qualquer tabela, com suporte a notação `tabela.campo[pos]`.
 * @param db   Handle do banco.
 * @param str  String no formato `"tabela"`, `"tabela.campo"` ou `"tabela.campo[n]"`.
 * @param len  Comprimento de `str`.
 * @return Ponteiro para o `Tvar`, ou NULL.
 */
Tvar	*Tdb_fullfield(Tdb *db, Tchar *str, Tshort len);

/**
 * @brief Define permissões em campos individuais.
 *
 * @param p     Tabela.
 * @param perms Máscara de permissão (`Tvar_perms_rdonly`, `Tvar_perms_invisible`, etc.).
 * @param ...   Índices dos campos terminados por `f_end`.
 */
Tvoid	Tfile_varperms(Tfile *p, Tint perms, ...);

/**
 * @brief Define permissões em campos especificados por string de IDs separados por ':'.
 * @param p     Tabela.
 * @param perms Máscara de permissão.
 * @param str   String de IDs, ex.: `"1:3:5"`.
 */
Tvoid	SetVarPermsStr(Tfile *p, Tint perms, Tchar *str);

/**
 * @brief Renderiza a chave primária do registro corrente como string.
 * @param p    Tabela.
 * @param buf  Buffer de destino.
 * @param flg  Flags de formatação.
 * @return Número de bytes escritos em `buf`.
 */
Tint	Tfile_display_pkey(Tfile *p, Tchar *buf, Tint flg);

/**
 * @brief Renderiza todos os campos do registro corrente como string delimitada.
 * @param p       Tabela.
 * @param buf     Buffer de destino (ou NULL para imprimir direto na tela TUI).
 * @param flg     Flags de exibição (`Tvar_perms_display`, `Tvar_flg_deep`, etc.).
 * @param inicio  Índice do primeiro campo a incluir (normalmente 1).
 * @param delimit Delimitador entre campos (ex.: `" "`, `","`, NULL = `" "`).
 * @return Número de bytes escritos.
 */
Tint	Tfile_display_rec(Tfile *p, Tchar *buf, Tint flg, Tshort inicio, char *delimit);

/**
 * @brief Serializa o registro corrente como JSON em um `Tbuf`.
 * @param p    Tabela.
 * @param buf  Buffer de saída.
 * @param flg  Flags de serialização.
 */
Tvoid	Tfile_jsondump(Tfile *p, Tbuf *buf, Tshort flg);

/**
 * @brief Serializa um campo individual como JSON em um `Tbuf`.
 * @param v    Campo.
 * @param buf  Buffer de saída.
 * @param flg  Flags de serialização.
 */
Tvoid	Tvar_jsondump(Tvar *v, Tbuf *buf, Tshort flg);

/**
 * @brief Serializa o registro corrente como objeto JSON em um `Tbuf`.
 * @param p    Tabela.
 * @param buf  Buffer de saída.
 * @param flg  Flags de serialização.
 */
Tvoid	Tfile_jsonrec(Tfile *p, Tbuf *buf, Tshort flg);

/** @} */ /* addtogroup fields */

/** @addtogroup links
 *  @{
 */

/**
 * @brief Inicia a navegação em uma lista encadeada de registros filhos.
 *
 * Posiciona o iterador de link no campo de relacionamento indicado por `cdfile`.
 * Use @ref Tdb_forlist (macro) para iterar os filhos de forma idiomática.
 *
 * @param p       Tabela pai (deve ter o registro pai lido).
 * @param cdfile  ID da tabela filha (índice em `db->i`).
 * @param flg     Flags de direção (`Tflat_flg_next` ou `Tflat_flg_prev`).
 * @return Ponteiro para o campo de link, ou NULL se o relacionamento não existir.
 */
Tvar	*Tdb_startlink(Tfile *p, Tint cdfile, Tshort flg);

/**
 * @brief Avança para o próximo registro na lista encadeada.
 *
 * Deve ser precedido por @ref Tdb_startlink. Lê o próximo registro filho
 * na direção configurada.
 *
 * @param p    Tabela filha.
 * @param flg  Flags de navegação.
 * @return Chave flat do registro lido, ou `ERRO` ao final da lista.
 */
Trec	Tdb_linknext(Tfile *p, Tint flg);

/**
 * @brief Reseta todos os ponteiros de link de uma tabela para zero.
 *
 * Útil para reconstrução de relacionamentos após importação de dados.
 *
 * @param p  Tabela cujos links serão limpos.
 */
Tvoid	Tdb_linkclear(Tfile *p);
/** Reconstroi os .lkn a partir dos recids gravados; usar apos Tdb_linkclear().
 *  Vive na libschipsql (dbschema.c), nao na core. */
Tvoid	Tdb_cmd_file(Tdb *db, Tfile *p);

/** @} */ /* addtogroup links */

/** @addtogroup flatfile
 *  @{
 */

/**
 * @brief Retorna o número do último registro no arquivo flat-file.
 * @param f  Handle do arquivo flat-file.
 * @return Chave flat do último registro.
 */
Trec	Tfile_endrec(Tflat *f);

/**
 * @brief Reconstrói todos os índices do arquivo flat-file.
 *
 * Percorre todos os registros e regenera a árvore de índices do zero.
 * Use após corrupção ou importação direta de dados.
 *
 * @param p  Handle do arquivo flat-file.
 * @return `Ok` ou `ERRO`.
 */
Tint	Tflat_reindex(Tflat *p);
/** Deslocamento e tamanho da chave de um campo, ciente de comprimento variavel. */
Tvoid	Tkey_varfield(Tvar *v, Tflat *f, Tshort prefixo, Tbool unico, Tint *off, Tint *size);

/** @} */ /* addtogroup flatfile */

/** @addtogroup util
 *  @{
 */

/**
 * @brief Retorna o número do tipo de dado pelo nome.
 * @param tok  Nome do tipo (ex.: `"char"`, `"cnpj"`, `"time"`).
 * @return Constante `Type_*`, ou `ERRO` se não encontrado.
 */
Tshort	Tdtype_get(Tchar *tok);
Tshort	Tdb_migrate(Tdb *db);

/**
 * @brief Retorna o nome de um tipo de dado para exibição ou geração de código.
 * @param f    Descriptor de campo.
 * @param flg  Formato: `Type_string` (nome C), `Type_void` (tipo C nativo), ou SQL.
 * @return String estática com o nome do tipo.
 */
Tchar	*Tdtype_getstr(s_field *f, Tshort flg);

/**
 * @brief Converte a representação de data/hora de string para valor numérico.
 *
 * Aceita formatos: `YYYYMMDD`, `YYYYMMDDHHMMSS`, offsets relativos (`+Nd`, `+Nh`, etc.)
 * e o prefixo `t` para timestamp Unix literal.
 *
 * @param buf   String de entrada.
 * @param type  Tipo alvo (`Type_date`, `Type_time`, ou `Type_datetime`).
 * @return Valor numérico correspondente.
 */
Tlong	Tdate_fromchar(Tchar *buf, Tshort type);

/**
 * @brief Verifica se um campo ou string está nulo/vazio.
 * @param v    Campo a verificar.
 * @param pos  Posição no array (para campos matrix).
 * @return `True` se nulo, `False` caso contrário.
 */
Tint	Tvar_isnull(Tvar *v, Tint pos);

/**
 * @brief Valida um CNPJ, CPF ou PIS.
 * @param v    Valor numérico (sem pontuação).
 * @param flg  `CHECK_CNPJ`, `CHECK_CPF` ou `CHECK_PIS`.
 * @return `flg` se válido, `ERRO` se inválido.
 */
Tshort	cnpj(Tlong v, Tshort flg);

/**
 * @brief Valida o campo CNPJ/CPF de um `Tvar`.
 * @param v  Campo `Type_cnpj`.
 * @return `Ok` ou `ERRO`.
 */

/**
 * @brief Registra o handler de erros da biblioteca.
 *
 * Por padrão os erros são enviados ao syslog. Esta função permite substituir
 * esse comportamento por um handler customizado.
 *
 * @param flg   `SET_VALUE` para definir, `GET_VALUE` para ler o estado.
 * @param func  Callback `short f(short cod, char *msg)`.
 * @return Estado anterior.
 */
Tchar	DbErroSet(Tchar flg, Tshort (*func)(Tshort, Tchar *));

/**
 * @brief Emite uma mensagem de erro padronizada via syslog ou handler customizado.
 * @param file  Arquivo-fonte (`__FILE__`).
 * @param func  Nome da função (`__PRETTY_FUNCTION__`).
 * @param line  Número de linha (`__LINE__`).
 * @param cod   Código de erro `Tdb_err_*`.
 * @param ...   Argumentos do formato de mensagem.
 * @return `ERRO` sempre (facilita uso em `return DbErro(...)`).
 */
Tint	Tdb_erros(Tchar *file, Tint line, Tint cod, ...);

/**
 * @brief Motivo da ultima recusa de abertura pelo Fleet automatico.
 *
 * Numa raiz de membro do Fleet (`fleet.local`, `fleet.membro` ou
 * `fleet.no.lock`), o `Tdb_open` so' abre o banco atraves do agente; sem ele,
 * a abertura e' recusada. Depois de um `Tdb_open` que devolveu NULL, esta
 * funcao diz se a causa foi essa recusa.
 *
 * @return Texto do motivo (por thread, valido ate' o proximo `Tdb_open`), ou
 *         NULL se a ultima abertura nao foi recusada pelo Fleet.
 */
const Tchar *Tdb_fleet_auto_erro(Tvoid);

/**
 * @brief Formata uma string com suporte às convenções SchipDB.
 *
 * Alternativa ao `sprintf` padrão com suporte a variáveis de relatório
 * (`<$campo>`), formatação de datas (`%D`), valores monetários (`%l`) e
 * campos tipados da tabela corrente.
 *
 * @param buf  Buffer de destino.
 * @param fmt  String de formato.
 * @param ...  Argumentos.
 * @return Número de bytes escritos.
 */
Tint	Tdb_sprintf(Tchar *buf, Tchar *fmt, ...);

/**
 * @brief Funções de suporte a COBOL (formato numérico sem sinal compactado).
 * @param src  Buffer de origem em formato COBOL PIC 9.
 * @param len  Número de dígitos.
 * @return Valor numérico.
 */
Tlong	Tcobol_unum2val(const Tuchar *src, Tshort len);

/**
 * @brief Converte valor numérico para formato COBOL PIC 9 COMP (sem sinal).
 * @param dst  Buffer de destino em formato COBOL.
 * @param len  Número de dígitos a gravar.
 * @param val  Valor a converter.
 */
Tvoid	Tcobol_val2unum(Tuchar *dst, Tshort len, Tlong val);

/** @brief COMP-3 (packed BCD) sem sinal -> valor. @ingroup util */
Tlong	Tcobol_ubcd2val(const Tuchar *src, Tshort len);
/** @brief Valor -> COMP-3 sem sinal. @ingroup util */
Tlong	Tcobol_val2ubcd(Tuchar *dst, Tshort len, Tlong val);
/** @brief COMP-3 (packed BCD) com sinal -> valor (nibble final C=+ D=-). @ingroup util */
Tlong	Tcobol_bcd2val(const Tuchar *src, Tshort len);
/** @brief Valor -> COMP-3 com sinal. @ingroup util */
Tlong	Tcobol_val2bcd(Tuchar *dst, Tshort len, Tlong val);
/** @brief COMP/COMP-4 (binario big-endian com sinal) -> valor. @ingroup util */
Tlong	Tcobol_comp2val(const Tuchar *src, Tshort len);
/** @brief Valor -> COMP/COMP-4. @ingroup util */
Tlong	Tcobol_val2comp(Tuchar *dst, Tshort len, Tlong val);

/**
 * @brief Copia string em formato COBOL com padding por espaços ou zeros.
 * @param dst   Destino.
 * @param src   Origem.
 * @param dlen  Tamanho do destino.
 * @param slen  Tamanho da origem.
 * @param pad   Caractere de padding (0 = espaço).
 */
Tvoid	Tcobol_scopy(char *dst, const char *src, Tshort dlen, Tshort slen, Tshort pad);

/** @} */ /* addtogroup util */

/** @addtogroup core
 *  @{
 */
Tvoid	db_set_flag(Tshort);
Tvoid	EventoUpdate(Tfile *p, Titens *i, Tvoid *rec);
Tvoid	*db_cpvar_by_ref(Tvar *m, Tvar *v, Tvoid *dst, Tvoid *src);
Tshort	Tdb_linkset(Tfile *p);
Tshort	Tdb_newfield(Tdb *db, Tshort tableid, Tvar *v);
/* DDL incremental. Os descritores recebidos sao copiados; o chamador pode
 * libera-los ao retornar. ADD/DROP FIELD recusam campos Pt/Lt/blob quando o
 * migrador nao consegue reconstrui-los com seguranca; DROP TABLE severa
 * Pt/Lt de/para outras tabelas automaticamente (so' blob continua recusado). */
Tshort	Tdb_schema_addtable(Tdb *db, Tfile *model);
Tshort	Tdb_schema_addfield(Tdb *db, Tshort tableid, Tvar *field);
/* Insere campo na posicao SQL (1..nf-1); a API addfield preserva o atalho
 * historico de acrescentar no fim. */
Tshort	Tdb_schema_addfield_at(Tdb *db, Tshort tableid, Tvar *field, Tshort pos);
Tshort	Tdb_schema_addindex(Tdb *db, Tshort tableid, const Tchar *name,
			     Tchar **fields, const Tint *prefix,
			     Tint nfields, Tbool unique);
/* Variante com controle explicito de 32/64 bits (-1 = herda da tabela, 1 = forca 64, 0 = forca 32). */
Tshort	Tdb_schema_addindex_ex(Tdb *db, Tshort tableid, const Tchar *name,
			        Tchar **fields, const Tint *prefix,
			        Tint nfields, Tbool unique, Tint rec64);
/* Remove um indice secundario pelo nome e reconstrui a tabela sem ele.
 * O descritor e o catalogo sao publicados juntos somente apos a copia dos
 * dados terminar; falha deixa a tabela original intacta. */
Tshort	Tdb_schema_dropindex(Tdb *db, Tshort tableid, const Tchar *name);
/**
 * Apaga do catalogo de campos os registros de `tableid` que estao FORA da
 * lista ligada da tabela: esquemas antigos que versoes anteriores deixavam
 * para tras. Ninguem os le; ficavam so' ocupando espaco e expondo o ALTER a
 * listas inconsistentes. Sob a trava de DDL e em transacao.
 * @return quantos registros apagou, ou ERRO.
 */
Tint	Tdb_schema_purge_orphans(Tdb *db, Tshort tableid);
/* Renomeia indice secundario e seu registro persistente. */
Tshort	Tdb_schema_renameindex(Tdb *db, Tshort tableid, const Tchar *oldname,
				  const Tchar *newname);
/* Remove a PRIMARY KEY SQL marcada no descritor, preservando os demais
 * indices/UNIQUE. Nao infere uma UNIQUE como PRIMARY em bancos novos. */
Tshort	Tdb_schema_dropprimary(Tdb *db, Tshort tableid);
Tshort	Tdb_schema_dropfield(Tdb *db, Tshort tableid, const Tchar *name);
Tshort	Tdb_schema_renamefield(Tdb *db, Tshort tableid, const Tchar *oldname,
				  const Tchar *newname);
/* CHANGE COLUMN atomico: troca nome, tipo e nulabilidade em um unico rebuild.
 * `field->f.name` e' o nome novo; os bits de indice pertencem ao campo antigo
 * e sao preservados. */
Tshort	Tdb_schema_changefield(Tdb *db, Tshort tableid, const Tchar *oldname,
				  Tvar *field);
/* Variantes posicionais de CHANGE/MODIFY; pos==0 conserva a posicao atual,
 * demais valores sao a posicao final SQL (1..nf-1). */
Tshort	Tdb_schema_changefield_at(Tdb *db, Tshort tableid, const Tchar *oldname,
				     Tvar *field, Tshort pos);
Tshort	Tdb_schema_modifyfield(Tdb *db, Tshort tableid, Tvar *field);
Tshort	Tdb_schema_modifyfield_at(Tdb *db, Tshort tableid, Tvar *field,
				     Tshort pos);
/* Altera a nulabilidade depois de conferir os registros existentes. */
Tshort	Tdb_schema_setnotnull(Tdb *db, Tshort tableid, const Tchar *name,
				 Tbool notnull);
Tshort	Tdb_schema_truncate(Tdb *db, Tshort tableid);
Tshort	Tdb_schema_droptable(Tdb *db, Tshort tableid);
/* Promove um campo comum ja' existente (com dado gravado) a Pt apontando
 * pra remotetableid, criando o Lt correspondente do outro lado. Antes de
 * marcar o campo, migra o valor de cada linha (tipicamente a chave de
 * negocio de uma FK importada de SQL) para o recid real da linha
 * referenciada em remotefield -- Pt escalar usa o valor cru como recid da
 * tabela pai, entao precisa ser o recid de verdade, nao a chave original.
 * remotefield precisa ser indexado (Ix). So' suporta FK de uma coluna;
 * `erro`/`errosz` recebem uma mensagem quando retorna ERRO (buffer do
 * chamador, pode ser NULL). */
Tshort	Tdb_schema_addforeignkey(Tdb *db, Tshort localtableid, Tchar *localfield,
				  Tshort remotetableid, Tchar *remotefield,
				  Tchar *erro, size_t errosz);
/** Geracao estrutural persistente, compartilhada entre workers pre-fork. */
Tulong	Tdb_schema_generation(Tdb *db);
Tint	Tdb_trans_foreign(Tdb *db);	/* PID de OUTRO processo com transacao aberta, ou 0 */
/**
 * Aviso de tabela suja: chamado uma vez por tabela na PRIMEIRA alteracao dela
 * dentro de uma transacao, ANTES de alterar (`tabela` NULL = catalogo/DDL,
 * todas), e ao fim da transacao (`fim` True). ERRO recusa a escrita. Um por
 * processo; NULL desliga.
 */
typedef Tint	(*Tdb_touchfn)(Tdb *db, const Tchar *tabela, Tbool fim);
Tvoid	Tdb_touch_hook(Tdb_touchfn fn);
extern Tbool	Tdb_exige_transacao;	/* Fleet: escrita de usuario fora de transacao vira erro */
Tvoid	Tdb_touch_rearma(Tdb *db);			/* fim de instrucao: a proxima avisa de novo */
Tbool	Tdb_linha_alheia(Tfile *p, Trec recid);	/* linha com outra transacao viva? */
Tbool Tdb_chave_alheia(Tfile *p, Tkey *k, const Tuchar *bytes); /* chave unica completa codificada */
extern Tbool	Tdb_sync_commit;	/* DESLIGADO por padrao: sem fsync, como sempre foi */
Tint	Tdb_sync(Tdb *db);
/* fn(arg, i) para i em [0, n) em threads auxiliares (dbsyncpar.c); volta
 * depois de todos com o primeiro retorno nao zero. SCHIP_SYNC_PARALELO=0
 * faz em serie. Tdb_paralelo_fdatasync: item que faz fdatasync(((Tint*)arg)[i]). */
Tint	Tdb_paralelo(Tint n, Tint (*fn)(Tvoid *arg, Tint i), Tvoid *arg);
Tint	Tdb_paralelo_fdatasync(Tvoid *fds, Tint i);
/* Se ligado, Tdb_sync desce cada arquivo (dado, indice, ligacao de FK) por ele
 * em vez de msync+fdatasync; devolve 0 ou errno. O servidor compartilha o
 * flush entre workers por aqui. */
extern Tint	(*Tdb_fdatasync_hook)(Tint fd);
/* COMMIT adiado (servidor): com Tdb_sync_adiar ligado, Tdb_sync grava o log de
 * refazer (se ativo) e so' monta a lista de descritores a descer; quem chama
 * os pega com Tdb_sync_lista logo depois do commit e os desce. */
extern Tbool	Tdb_sync_adiar;
Tint	Tdb_sync_lista(Tdb *db, Tint *fds, Tint max);
/* Transacoes CONCORRENTES (dblock.c): ligadas pelo servidor com o pid que
 * representa o pool na palavra .trans. Disputa devolve Tdb_err_reclock com o
 * pid do dono em Tdb_lock_dono; impasse liga Tdb_lock_impasse. */
extern Tbool	Tdb_concorrente, Tdb_lock_impasse, Tdb_lock_conflito;
extern Tint	Tdb_concorrente_marca, Tdb_lock_dono;
Tvoid	Tdb_concorrente_liga(Tint marca);
Tulong	Tdb_lock_epoca(Tdb *db);
Tint	Tdb_lock_ativos(Tdb *db);
Tint	Tdb_lock_key_valor(Tfile *p, Tkey *k, const Tvoid *raw);
Tbool	Tdb_trans_exclusivo(Tdb *db, Tbool tomar);
/* A transacao de `db` espera a do processo `pid` (leitura de tabela suja no
 * servidor). ERRO: ciclo de esperas (impasse). pid 0 desfaz. Nao mexe nos
 * globais de erro do motor. */
Tint	Tdb_lock_espera_pid(Tdb *db, Tint pid);
/* Writeset logico (Fleet, dbwriteset.c): o que a transacao corrente mudou,
 * aplicavel em outro no' pela chave unica. Montar antes do COMMIT; ERRO = nao
 * replicavel (motivo em DbErro). Aplicar dentro de transacao do chamador. */
Tint	Tdb_writeset(Tdb *db, Tbuf *out);
Tint	Tdb_writeset_tabela(Tfile *p); /* elegibilidade, antes da escrita */
Tint	Tdb_writeset_aplica(Tdb *db, const Tvoid *ws, Tint len);
Tint	Tdb_writeset_chaves(const Tvoid *ws, Tint len, const Tulong **chaves);
		/* desce dado+indices das tabelas tocadas */
Tshort	Tdb_ErroOnLine(Tshort cod, Tchar *msg);
Tshort	Tdb_openpipe(Tdb *db, pid_t pid, Tshort flg);
Tint	Tdb_structure(Tfile *p, Tint flg);
Tfile	*Tdb_openfile(Tfile *p, Tint flg);
Tfile	*Tfile_tmp(Tfile *src, Tint lin, Tint col, Tshort flg);
Tint	Tdb_dataset(Tdb *db);
/** Caminho do catalogo de FOREIGN KEY (`<banco>/sets/fkey`). */
Tvoid	Tdb_fkeypath(Tdb *db, Tchar *out, size_t nout);
/** Grava `sets/fkey` a partir do vetor de FK do dataset (`Tfdata.fk`). So' na
 *  criacao do banco: substitui o arquivo inteiro. Devolve quantas gravou. */
Tint	Tdb_fkeys_apply(Tdb *db, const s_fkey *fk);
/** Percorre o catalogo de FK (`tabela` NULL = o banco inteiro), uma linha por
 *  chamada de `fn`; `fn` devolvendo ERRO interrompe. Os ponteiros do `s_fkey`
 *  valem so' durante a chamada -- copie o que precisar guardar. */
Tint	Tdb_fkeys_each(Tdb *db, const Tchar *tabela,
		       Tint (*fn)(const s_fkey *, Tvoid *), Tvoid *ctx);
/** Emite no descritor `fd` o vetor `s_fkey K_<banco>[]` do dataset, lido de
 *  `sets/fkey`. Devolve quantas constraints emitiu (0 = nao escreveu nada). */
Tint	Tdb_fkeys_dataset(Tdb *db, Tint fd);
Tint	Tdb_fkeys_linkset(Tdb *db);
Tint	Tdb_fkeys_refresh(Tdb *db);
Tint	Tdb_fkeys_refresh_gen(Tdb *db,Tulong generation);
Tint	Tdb_fkeys_linkbuild(Tdb *db, const Tchar *tabela);
Tvoid	Tdb_fkeys_linkclose(Tfile *p);
Tint	Tdb_fkey_writelink(Tfile *p, Tfklink *l, Tint flg);
Tshort	Tdb_fkey_deletelink(Tfile *p, Tfklink *l);
Trec Tdb_fkey_parent(Tfklink *l, Tshort source);
Tint	Tdb_fkey_difflink(Tfile *p, Tshort flg);
Tbool	Tdb_fkey_active(Tfklink *l);
Tint	Tdb_fkeys_linkdrop(Tdb *db, const Tchar *tabela, const Tchar *nome);
Tint	Tdb_json_import(Tdb *db);
Trec	Tblob_write(Tvar *v, Tbuf *buf);
Tbuf	*Tblob_read(Tvar *v, Tbuf *buf);
Trec	Tblob_delete(Tvar *v);
Tint	Tdb_writelink(Tfile *p, Tlink *l, Tint flg);
Tvoid	loghx(Tbyte *buf, Tshort len);
Tvoid	logwout(Tchar *buf, Tshort len);
Tvoid	lstruct(Tfile *p, Tshort flg);
Tvoid	StructPrint(Tdb *db, Tfile *p, Tshort flg, short fmt);
Tvoid	PrintDataSet(Tdb *db, Tshort flg, short fmt);
Tint	AcceptKey(Tfile *p);
Trec	SysWrite(Tfile *p, Trec key);
Tshort	le_padrao(Tfile *p, Tvar *v, Tshort flg);
Tshort	func_padrao(Tfile *p, Tshort flg);
void	Soma_grdtg(Tgrdt *dst, Tgrd *src, Tlong val, Tshort flg);
void	Soma_grdtl(Tgrdt *dst, Tgrdl *src, Tlong val, Tshort flg);
void	Soma_grdll(Tgrdl *dst, Tgrdl *src, Tshort flg);
void	Soma_grdtt(Tgrdt *dst, Tgrdt *src, Tshort flg);
/** @} */ /* addtogroup core */


#define	MAXBUFTEL		8192

extern	Tvar	a_user[26], a_recid;
extern	Tdtype	Types[Type_max];
extern	Tchar	_db_sort_type;
extern  Tshort	_db_log, _db_sort_pos, _db_erro_cod;
/**
 * @brief Nome da coluna cuja chave UNICA recusou a ultima gravacao.
 *
 * Preenchido junto com `_db_erro_cod = Tdb_err_dupkey`, em
 * `Tflat_writeindex`. Sem isto quem monta a mensagem so' tem a chave
 * primaria do arquivo (`recid`, interna) e reportaria a coluna errada.
 */
extern	Tchar	_db_dupkey[64];
Tshort	CreatePipeFile(Tchar *, Tshort);
Tchar	*InitStrTmp(Tchar *);
Tshort	Tchar_like(Tshort);
Tshort	Twin_inputdate(Tdate *, Tshort, Tshort, Tshort);
Tshort	Twin_inputtime(Ttime *, Tshort, Tshort, Tshort);
Tshort	Twin_bitstr_pick(Toptm *, Tulong *, Tint, Tshort, Tshort);
Tshort  Tchar_isnull(Tshort, Tchar *);
Tchar	*GetFileName(Tchar *);
Tbuf*	IncludeTxt2Buffer(Tbuf *, Tchar *, Tint, Treport *r);
Tshort	Peso12(Tchar *, Tshort);
Tshort	setperms(Tfile *);
Tshort	mostra_padrao(Tfile *, Tvar *, Tshort);
Tshort	Tmenu_lista(Tfile *, Tshort);


Tint	Tags_database(Tdb *);


#define	Tdb_flg_ok		0x00000001
#define	Tdb_flg_select		0x00000002
#define	Tdb_flg_systables	0x00000004
#define	Tdb_flg_fdata		0x00000008
#define	Tdb_flg_new		0x00000010
#define	Tdb_flg_path		0x00000020
#define Tdb_flg_fix		0x00000040
#define Tdb_flg_upgrade		0x00000080
#define Tdb_flg_verbose		0x00000100
#define Tdb_flg_reset		0x00000200
#define	Tdb_flg_hash		0x00000400
#define	Tdb_flg_opened		0x00000800
#define	Tdb_flg_create		0x00001000
#define	Tdb_flg_log		0x00002000
#define	Tdb_flg_dataset		0x00004000
#define	Tdb_flg_data		0x00008000
#define	Tdb_flg_cmd		0x00010000
#define	Tdb_flg_log_opened	0x00020000
#define	Tdb_flg_init		0x00040000
#define	Tdb_flg_user1		0x00080000
#define	Tdb_flg_user2		0x00100000
#define	Tdb_flg_ws		0x00200000
#define	Tdb_flg_temp		0x00400000
#define	Tdb_flg_active		0x00800000
#define	Tdb_flg_lock		0x01000000
#define	Tdb_flg_jsonout		0x02000000
/* Cria o arquivo EXTERNO de uma tabela Raw em vez de exigir que ja' exista.
 * So' o restore liga isto: para uma aplicacao, arquivo Raw ausente e' quase
 * sempre disco nao montado, e criar um vazio esconderia a falha. O dump traz
 * as linhas, entao restaurar sobre um arquivo novo e' o comportamento certo. */
#define	Tdb_flg_rawcreate	0x04000000

#define	Tdb_flg_newdsonly	(Tdb_flg_new | Tdb_flg_dataset)

#define	DB_FASE1		1
#define	DB_FASE2		2

#define	FLG_START		3
#define	FLG_NEXT		4

#define	Top_sexo_fem		1
#define	Top_sexo_masc		2

#define	Tdb_fortable(db, p, f)		for(p = db->i; (p = Tdb_next(db, p, f)); p++)
#define	Tdb_forlist(pfile, flink, fg)	for(Tdb_startlink(pfile, flink, fg); Tdb_linknext(pfile, fg) > 0;)
#define	Tfile_forfield(p, v, f)		for(v = p->F; (v = Tfile_next(p, v, f)); v++)

#define	jaccept(a,b,c,d,e)		Twin_input(a, TYPE_STRING, 0, b, c, d, e)
#define	retfield(b)			g->f[b].pnt.c
#define	Tfile_copyrec(p1, p2)		memcpy(p1->rec, p2->rec, menor(p1->recsize, p2->recsize))
#define	sizestr(a)			sizeof(a), a
#define	strcopy(a,b)			scopy(a, b, sizeof(a), sizeof(b), 0)
//#define	Move_str(a, b)			movestr(sizestr(a), sizestr(b), 32)
#define	Tchar_fromvar(a, b, c)		movestr(sizestr(a), (b)->f.size, c, 0)
#define	DbSetFperms(f)			chmod(f, 0660); chown(f, 0, 150);
#define	pstring(a)			"%.*s", sizestr(a)
#define nfields(a)			(*(&a+1)-a)
#define	Tfile_pvarkey(p)		(p->t.type & Indexed ? p->f->pkeys->v : p->F)

#define	Tchar_fromstring(a, b)		Tchar_from_Tstring(a, sizeof(a), b, sizeof(b))
#define	Tchar_fromchar(a, b)		Tchar_from_Tchar(a, sizeof(a), b)
#define	Tstring_fromchar(a, b)		Tstring_from_Tstring(a, sizeof(a), b, 0)
#define	Tstring_fromstring(a, b)	Tstring_from_Tstring(a, sizeof(a), b, sizeof(b))

#define Tdb_getv(db, pfile, pfield)	(P_##db.pfile->F + f_##db##_##pfile##_##pfield)
#define	DbErro(a, args...)		Tdb_erros(__FILE__, __LINE__, a, ## args)

#endif
