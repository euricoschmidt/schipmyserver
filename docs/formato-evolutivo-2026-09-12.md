> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Evolução do formato — implementação inicial

## Escopo implementado

Esta etapa corrige índices e acrescenta identificação verificável do formato de armazenamento. Não implementa WAL, novos codecs decimais, múltiplos schemas ou collations. O formato de linhas e os registros atuais dos catálogos permanecem iguais. A auditoria estrutural continua sendo a lista de trabalho; esta etapa não a encerra.

* ALTER ADD PRIMARY/UNIQUE/INDEX usa até 32 partes, valida a lista antes de criar a chave e preserva prefixos. A API de índices recusa prefixos que não cabem no catálogo antes da conversão para inteiro de 16 bits.
* UNIQUE declarado em cada coluna gera uma restrição independente; não se junta a outros UNIQUE nem desaparece ao compartilhar coluna com a PRIMARY KEY. O limite anterior de oito declarações inline foi removido. O caminho CREATE mantém seu limite de 64 índices nomeados.
* Bancos novos recebem `sets/table.format`. Bancos legados sem esse arquivo abrem pelo codec atual, sem escrita de migração na abertura.
* Descritores desconhecidos, corrompidos ou incompatíveis são recusados antes de abrir os mapas do catálogo. O preinst também verifica o descritor antes de substituir o pacote.

As correções SQL não reconstroem automaticamente restrições antigas que tenham sido criadas incorretamente. Para essas bases, é necessário comparar o esquema original da aplicação com o catálogo e conferir duplicatas antes de corrigir restrições.

## Descritor v1

Arquivo de 80 bytes. Inteiros de 32 bits sem sinal, explicitamente little-endian, independentemente da ABI do compilador. Nenhuma struct C é gravada diretamente neste descritor.

| Offset | Conteúdo |
| --- | --- |
| 0 | Assinatura ASCII `SCHIPFMT`, oito bytes |
| 8 | Versão principal do envelope: 1 |
| 12 | Comprimento: 80 |
| 16–23 | Bitmap de capacidades obrigatórias; atualmente zero |
| 24–31 | Bitmap consultivo; bits desconhecidos não alteram interpretação dos dados |
| 32 | Codec do catálogo: 3, catálogo com índices de 32 partes |
| 36 | Codec das linhas: 1, representação nativa legada |
| 40,44,48 | Tamanhos de s_table, s_field, s_index: 159,170,205 na ABI empacotada; os registros físicos de table/field têm 143/154 bytes, excluindo slots virtuais de listas |
| 52 | Prefixo inline de campos variáveis: 64 |
| 56 | Cabeçalho Tvarlen: 12 |
| 60 | Largura de Trec: 8 |
| 64 | Ordem de bytes do codec legado: 1=little-endian, 2=big-endian |
| 68 | Largura do código Type: 2 |
| 72 | Reservado; zero obrigatório em v1 |
| 76 | FNV-1a de 32 bits dos primeiros 76 bytes, para detecção de corrupção acidental |

Publicação usa arquivo temporário, fsync, link sem substituição e fsync do diretório. O descritor é imutável durante uso do banco. Isso não garante atomicidade transacional dos arquivos de dados nem equivale a um journal. O checksum não é autenticação criptográfica.

O envelope registra e valida o codec existente. Ainda não permite variar o prefixo inline por tabela nem ler codecs novos. Essas evoluções deverão acrescentar leitores explícitos e identificar a capacidade obrigatória antes de gravar os primeiros dados no novo formato. Não reutilizar silenciosamente números de tipos, flags ou bytes reservados.

Backup lógico v5 continua transportando o esquema/dados suportados e a restauração cria um descritor compatível com o codec de destino. Cópias físicas devem incluir o descritor. Uma versão futura com novos metadados obrigatórios também precisará evoluir backup/restore antes de habilitá-los; não pode omiti-los em um dump v5. Remover o descritor não é um procedimento de downgrade.

## Próximas etapas ainda necessárias

1. Catálogo extensível por objeto com identificadores mais largos, namespace, descritores de tipo, collation e definições completas de índice; leitura dos registros antigos continua obrigatória.
2. Codecs de decimal de precisão variável e comprimentos maiores, com semântica SQL e transporte correspondentes.
3. Recuperação durável com ordenação correta de journal e escritas mmap, cobrindo catálogo, índices e arquivos auxiliares. Validar quedas durante transação e durante a própria recuperação.
4. Verificação de esquemas legados que podem ter sofrido o erro de UNIQUE inline, com plano de reparo específico por base.

Não há migração de produção nesta etapa. Não declarar estabilização completa do armazenamento enquanto os itens acima permanecerem abertos.

## Verificação local

* indexmodelcheck: 191 verificações, incluindo 9/32/33 partes, UNIQUE independente, prefixos, listas inválidas, reabertura e backup/restore.
* sqlcheck: 788 verificações; pgcheck: 319; transcheck: 43. Todas sem falhas.
* `python3 test/format_preflight.py`: aprovado, com variantes de versão, capacidades, layout, checksum, truncamento e symlink.
* Pacote candidato: `build/schipmyserver_0.4.22_amd64.deb`, SHA-256 `4db914fc6994af14e4f514d75423bf63200b748ac77a765d8302a5eee10f81ce`.
* Pacote instalado e aprovado em contêiner Ubuntu 24.04 descartável no subspace, sem montar dados de produção. `test/structural_package.py` verificou criação via protocolo MySQL, abertura pela CLI instalada, índices de 32 partes, UNIQUE independente, recusa de descritor truncado pela engine e pelo preinst, e abertura de legado sem conversão. Contêiner removido ao terminar. Log: `/var/tmp/schip-structural-GfqnSh/result.log` no subspace.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

