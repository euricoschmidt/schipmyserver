> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# Base de comparação Unicode e pendências SQL — 26/09/2026

Foi implementada e validada a primitiva C de pesos e comparação de
`utf8mb4_unicode_ci`. A integração com colunas, SQL e índices ainda está
pendente. **Esta etapa não corrige a aceitação de duplicatas Unicode pelo
UNIQUE nem homologa a collation do produto.** Laboratório GLPI continua em
`0.5.8~glpiaudit22`; pacote audit23 foi instalado somente no contêiner
descartável `schip-collation23`, no Subspace. Produção não foi alterada.

## Implementação

- `../include/dbcollation.h`: API nova, sem alteração de structs/ABI.
- `../lib/libschip/src/dbcollation.c`: iterador UTF-8 estrito, pesos primários,
  comparação e geração de chave, sem alocação dinâmica ou estado global.
- `../lib/libschip/tools/gen_uca400.py`: geração determinística a partir de
  dados oficiais, com hash fixo. Build normal não usa rede/Python.
- Tabelas de pesos: 69.772 bytes de constantes; dados e licença Unicode
  preservados junto da fonte. Licença também incluída no pacote e publish.
- Comprimentos explícitos permitem NUL embutido. UTF-8 inválido é erro,
  inclusive quando aparece depois de um prefixo que já decide a comparação.
- Saída insuficiente é sinalizada: prefixo truncado não pode validar UNIQUE
  nem garantir ordenação completa. Testes verificam os limites de escrita.

O perfil usa a versão legada dos pesos. A documentação oficial distingue
`unicode_ci`, baseada em UCA 4.0, de collations mais novas
([MySQL](https://dev.mysql.com/doc/refman/8.4/en/charset-unicode-sets.html)).
Os dados de entrada são a
[DUCET 4.0 oficial](https://www.unicode.org/Public/UCA/4.0.0/allkeys-4.0.0.txt).
Não foi copiada implementação do MariaDB; ele foi usado como referência
executável por consultas WEIGHT_STRING e STRCMP.

Dois detalhes foram confirmados experimentalmente no MariaDB 10.11.14:

1. A expansão de U+FDFA na DUCET tem 18 pesos, mas a collation legada usa
   pesos implícitos. As sequências contraídas da DUCET também não são
   aplicadas como numa implementação Unicode genérica.
2. PAD SPACE não equivale a aparar ASCII e usar strcmp: `a` é maior que
   `a\t`, e `a` equivale a `a` seguido de NBSP. Para ordenar chaves completas,
   os pesos ausentes precisam ser tratados como 0x0209, não zeros. A chave
   canônica serve para igualdade; prefixos exigem confirmação residual.

## Verificação

| Verificação | Resultado |
|---|---:|
| Amostras WEIGHT_STRING, incluindo todos os escalares BMP | 64.593 iguais |
| Pares STRCMP, incluindo espaços, acentos e expansões | 7.010 iguais |
| Asserções diferenciais de pesos, comparação, chave e limites | 150.284, zero falhas |
| C com ASan/UBSan/LSan, todos os escalares e entradas inválidas | 6.094.664, zero falhas |
| Regressões groupstress anteriores | 248, zero falhas |
| Diferencial sobre lib do audit23 instalado por .deb | 150.284, zero falhas |
| Gate SQL real, audit22 e audit23 | 160 casos, **88 divergências em ambos** |

Os sanitizadores foram executados com `UBSAN_OPTIONS=halt_on_error=1` e
`ASAN_OPTIONS=detect_leaks=1`; log sem diagnósticos. Não foram medidas
latências de GLPI nesta etapa e não há alegação de ganho de desempenho.

Referência reproduzível: `test/uca400_reference.py` consulta somente MariaDB
descartável, sem DDL/DML. O resultado comprimido está em
`test/data/uca400-maria1011.json.gz`. `make uca400check` verifica a biblioteca
local sem servidor. `test/uca400stress.c` permite repetir sanitizadores.

`make collationcheck` compara SQL com servidores descartáveis já iniciados
nas portas/socket de planreviewcheck. Cria e remove apenas uma base própria;
retorna falha enquanto houver divergência. Não confundir esse gate com o
teste da primitiva: o primeiro continua vermelho.

## O que continua errado

Os arquivos audit22 (referência interna) e
audit23 (referência interna) são idênticos,
inclusive planos capturados. Das 88 divergências, 68 são em unicode_ci e
20 em bin: 28/28/12 em scan/índice/UNIQUE Unicode; 8/10/2 em bin. Contagens
de UNIQUE incluem a tentativa de INSERT e a conferência posterior de linhas.

`COLLATE` ainda é metadado decorativo. WHERE, árvore de expressões, JOIN,
GROUP/DISTINCT, ORDER e chaves nativas não consultam o novo comparador.
O novo corpus também expôs que PAD SPACE binário falha em ordenação/faixas
com tabulação e em unicidade com espaço final.

A continuidade requer resolver a collation efetiva da coluna/expressão,
propagar a mesma regra a todos esses caminhos e versionar o formato dos
índices. A migração precisa conferir duplicatas existentes antes de trocar
um índice UNIQUE; reabrir silenciosamente chaves binárias com novos pesos
seria incorreto. Collation de tabela herdada também precisa ser persistida,
pois atualmente opções de tabela podem ser ignoradas. Não ativar a primitiva
apenas no filtro deixando as chaves com outra semântica.

O pacote contém `/usr/share/doc/schipmyserver/Unicode-3.0.txt`. A imagem
Ubuntu mínima usada no teste exclui arquivos em `/usr/share/doc` via dpkg;
o conteúdo foi confirmado no .deb. Isso não altera o teste da biblioteca.
