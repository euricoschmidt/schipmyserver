# schipmyserver
# Copyright (c) 1988 Eurico Schmidt <euricoalvesschmidt@gmail.com>
# All rights reserved.
#
# PROPRIETARY AND CONFIDENTIAL:
# This software and associated documentation are the proprietary property of
# Eurico Schmidt. Unauthorized copying, reverse engineering, decompilation,
# distribution, or public display of this file or compiled binaries, via any
# medium, is strictly prohibited without prior written permission.
#
# Provided under the terms of the Evaluation & Commercial License.
# See LICENSE in the repository root for details.

# Exemplos de CLIENTE do schipmyserverd.
#
#   make            compila todos
#   make run        cria o banco, sobe o servidor, roda tudo e derruba
#   make servidor   sobe o servidor e deixa rodando (Ctrl-C para parar)
#   make 02-crud    compila um so
#   make clean      apaga binarios e o banco de demonstracao
#
# Os exemplos linkam contra a libmariadb OFICIAL, nao contra codigo nosso.
# E' de proposito: um protocolo consistente consigo mesmo passa em qualquer
# teste escrito com ele proprio. So' um cliente de terceiro prova que o
# handshake e o enquadramento estao certos de verdade.
#
# Debian/Ubuntu:  apt install libmariadb-dev
# RHEL/Fedora:    dnf install mariadb-connector-c-devel

ifneq ($(filter default undefined,$(origin CC)),)
CC := clang
endif

PKG   ?= ..
RAIZ  ?= $(CURDIR)/data-exemplos
PORTA ?= 13306
SENHA ?= segredo
BANCO ?= loja

# mariadb_config e mysql_config expoem os mesmos flags; qualquer um serve.
MARIA_CFLAGS := $(shell mariadb_config --cflags 2>/dev/null || \
                        mysql_config --cflags 2>/dev/null || echo -I/usr/include/mariadb)
MARIA_LIBS   := $(shell mariadb_config --libs 2>/dev/null || \
                        mysql_config --libs 2>/dev/null || echo -lmariadb)

CFLAGS ?= -O2 -Wall -Wextra
EXEMPLOS = 01-conectar 02-crud 03-consultas 04-transacao 05-prepared

# O LD_LIBRARY_PATH e' consultado ANTES do RUNPATH gravado nos binarios
# (/schip/lib), entao o pacote roda sem instalar nada e sem root.
EXEC_ENV = LD_LIBRARY_PATH=$(abspath $(PKG)/lib):$$LD_LIBRARY_PATH

.PHONY: all run servidor banco clean clean-db check

all: $(EXEMPLOS)

%: %.c loja.h
	$(CC) $(CFLAGS) $(MARIA_CFLAGS) $< $(MARIA_LIBS) -o $@

# O importador e' usado aqui para carregar o exemplo completo de uma vez;
# o servidor tambem aceita CREATE/ALTER/DROP DATABASE e CREATE TABLE pelo fio.
banco: clean-db
	@mkdir -p $(RAIZ)
	@cd $(RAIZ) && $(EXEC_ENV) SCHIP_DBROOT=$$PWD \
	    $(abspath $(PKG)/bin/myimport) $(CURDIR)/loja.sql $(BANCO)

# Sobe o servidor, roda os exemplos na ordem, derruba. O trap garante que o
# servidor morra tambem quando um exemplo falha ou voce interrompe com Ctrl-C.
run: all banco
	@cd $(RAIZ) && $(EXEC_ENV) SCHIP_DBROOT=$$PWD \
	    $(abspath $(PKG)/bin/schipmyserverd) -p $(PORTA) -s $(SENHA) -d $(BANCO) & \
	 srv=$$!; trap 'kill $$srv 2>/dev/null; wait $$srv 2>/dev/null' EXIT INT TERM; \
	 sleep 1; \
	 for e in $(EXEMPLOS); do \
	   echo ""; \
	   echo "############################################################"; \
	   echo "# ./$$e"; \
	   echo "############################################################"; \
	   SMY_PORT=$(PORTA) SMY_PASS=$(SENHA) SMY_DB=$(BANCO) ./$$e || exit 1; \
	 done

check: run
	@echo ""; echo "OK: todos os exemplos compilaram e rodaram."

# Deixa o servidor no ar para voce conectar com o cliente que quiser:
#   mysql --protocol=TCP -h 127.0.0.1 -P 13306 -u teste -psegredo -D loja
servidor: banco
	@echo "servidor em 127.0.0.1:$(PORTA), banco '$(BANCO)', senha '$(SENHA)'"
	@echo "conecte com:  mysql --protocol=TCP -h 127.0.0.1 -P $(PORTA) -u teste -p$(SENHA) -D $(BANCO)"
	@cd $(RAIZ) && $(EXEC_ENV) SCHIP_DBROOT=$$PWD \
	    $(abspath $(PKG)/bin/schipmyserverd) -p $(PORTA) -s $(SENHA) -d $(BANCO)

clean-db:
	rm -rf $(RAIZ)

clean: clean-db
	rm -f $(EXEMPLOS)
