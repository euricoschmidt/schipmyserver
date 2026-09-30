> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Larguras de campos e restauração — 12/09/2026

Ao preparar a evolução do catálogo por objeto, a revisão do backup encontrou reduções remanescentes para 16 bits. A correção dessas falhas passou à frente do catálogo extensível: a migração futura depende de backup e restauração confiáveis.

## Mudanças

* `dbbackup.c`: gravação do tamanho declarado e construção do descritor da origem usam os 32 bits já previstos pelo formato. O backup permanece v5; leitores v3/v4 continuam disponíveis.
* `dbmisc.c`: importação de schema JSON preserva larguras de 32 bits e recusa tamanho negativo, fracionário ou fora do intervalo suportado, em vez de converter com truncamento.
* `dbvar.h`: `Tvar.size` e `Tvar.inputsize` passam de 16 para 32 bits. São campos de memória, não registros em disco. O cálculo de deslocamentos em `Tdb_structure` também passa a usar 32 bits. O teste com CHAR de 40.000 caracteres revelou corrupção de memória com os tipos antigos.
* Backup/restore propaga erros de leitura de conteúdo variável, de alocação durante sua leitura e de gravação, incluindo falhas de inserção de registro. Uma restauração incompleta não deve terminar como sucesso por ter pulado uma escrita com erro.
* Declarações de largura no backup que excedam a representação atual são recusadas antes da criação do banco de destino.

Não há conversão dos arquivos de dados ou do catálogo. A alteração de `Tvar` muda a ABI pública: biblioteca, ferramentas e servidor precisam ser recompilados juntos. Não misturar binários antigos com a biblioteca nova; o pacote inclui bibliotecas privadas.

## Limites da correção

Não recupera a declaração original de backups antigos que já tenham sido produzidos com o tamanho truncado. Quando a base original estiver disponível, gerar um backup novo com a versão corrigida e validar a restauração em outra raiz.

A restauração continua sem atomicidade global: um erro pode deixar o destino parcialmente preenchido, mas deve ser reportado como falha. Utilizar destino separado e descartá-lo/recriá-lo se a restauração falhar. Esta mudança não implementa WAL nem recuperação após queda.

O catálogo extensível por objeto, os novos codecs e a recuperação durável continuam pendentes. Ampliar tipos em memória não equivale a ampliar todas as capacidades SQL ou a suportar valores de 4 GB.

## Regressão

`make backupwidthcheck` cobre larguras 32.767, 32.768, 65.535, 65.536, 70.000, 16.777.215 e 1.073.741.823; conteúdo textual e binário de 70 KB; reabertura; conversão para CHAR de largura diferente; schema JSON; larguras inválidas e falhas de leitura/gravação de arquivos variáveis.

Antes da correção, o primeiro teste reproduziu oito divergências de largura entre backup/restauração e reabertura. A inclusão de CHAR grande revelou o overflow dos descritores em memória.

Resultados locais após recompilação limpa: backupwidthcheck 76, indexmodelcheck 191, sqlcheck 788, pgcheck 319 e transcheck 43, todos sem falhas. O preflight de formato também passou.

Pacote `build/schipmyserver_0.4.23_amd64.deb`, SHA-256 `e393df76d1d68d018bcce933cfbe0c361f5dc2490d23873df16339fec3868fe0`, instalado em contêiner Ubuntu 24.04 descartável no subspace. O teste de backup passou com as bibliotecas privadas instaladas pelo pacote; o teste da CLI/protocolo, legado, índices e preinst também passou. Log no host: `/var/tmp/schip-width-mAomka/result.log`. O contêiner foi removido ao terminar. Os serviços de produção não foram substituídos.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

