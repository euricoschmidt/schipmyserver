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

-- Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
-- Todos os direitos reservados. All rights reserved.
-- Software proprietario e confidencial. Proibida copia, distribuicao
-- ou engenharia reversa sem autorizacao previa por escrito.
-- SPDX-License-Identifier: Proprietary

--
-- Esquema de demonstracao do schipmyserverd.
--
-- E' um dump DDL do MySQL comum -- e' esse o ponto: voce nao escreve um
-- formato proprio para criar um banco SchipDB. O `myimport` le' o dump,
-- traduz o DDL e cria o banco de uma vez.
--
-- As mesmas tres tabelas dos exemplos da libschip, para quem quiser comparar
-- o acesso em C com o acesso pelo protocolo MySQL:
--
--   vendedor 1 --- N cliente 1 --- N pedido
--
-- DUAS COISAS QUE VALEM PARA QUALQUER DUMP QUE VOCE FOR IMPORTAR:
--
-- 1. Indice secundario vai em `CREATE INDEX` SEPARADO, nao em `KEY (...)`
--    dentro do CREATE TABLE. E' a forma que o `mysqldump` gera para o
--    Zabbix e a que o importador le'; a forma inline e' aceita sem erro mas
--    os indices NAO sao criados -- e voce so' descobre pela linha
--    "indices : 0" no relatorio do myimport. Confira esse numero.
--
-- 2. A chave estrangeira vira COLUNA INDEXADA, nao link nativo `Pt`/`Lt` da
--    SchipDB. E' o que se quer aqui: tabela com Pt/Lt nao aceita transacao
--    (ver 04-transacao.c). Quem quiser a navegacao por ponteiro declara o
--    schema em C, nao por dump.
--
-- uso: myimport loja.sql loja
--

CREATE TABLE vendedor (
  vendedorid BIGINT NOT NULL AUTO_INCREMENT,
  cnpj       VARCHAR(14) NOT NULL,
  nome       VARCHAR(30) NOT NULL,
  cidade     VARCHAR(30) NOT NULL,
  comissao   DECIMAL(6,2) NOT NULL,
  PRIMARY KEY (vendedorid)
) ENGINE=InnoDB;
CREATE UNIQUE INDEX vendedor_1 ON vendedor (cnpj);
CREATE INDEX        vendedor_2 ON vendedor (cidade);

CREATE TABLE cliente (
  clienteid  BIGINT NOT NULL AUTO_INCREMENT,
  cnpj       VARCHAR(14) NOT NULL,
  nome       VARCHAR(40) NOT NULL,
  cidade     VARCHAR(30) NOT NULL,
  vendedorid BIGINT NOT NULL,
  PRIMARY KEY (clienteid)
) ENGINE=InnoDB;
CREATE UNIQUE INDEX cliente_1 ON cliente (cnpj);
CREATE INDEX        cliente_2 ON cliente (vendedorid);
CREATE INDEX        cliente_3 ON cliente (cidade);

CREATE TABLE pedido (
  pedidoid  BIGINT NOT NULL AUTO_INCREMENT,
  numero    INTEGER NOT NULL,
  clienteid BIGINT NOT NULL,
  valor     DECIMAL(11,2) NOT NULL,
  status    VARCHAR(12) NOT NULL,
  PRIMARY KEY (pedidoid)
) ENGINE=InnoDB;
CREATE INDEX pedido_1 ON pedido (numero);
CREATE INDEX pedido_2 ON pedido (clienteid);
CREATE INDEX pedido_3 ON pedido (status);

-- O myimport verifica o schema recem-criado executando as consultas marcadas
-- abaixo. Sem nenhuma linha CHECK ele cai num conjunto padrao com nomes de
-- tabela do Zabbix, que nao existem aqui -- e o relatorio sai cheio de FALHA
-- que nao sao falhas suas. Todo dump proprio deve trazer as dele.
-- CHECK: SHOW TABLES
-- CHECK: DESCRIBE cliente
-- CHECK: SELECT COUNT(*) FROM pedido
