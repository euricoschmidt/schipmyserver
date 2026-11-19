> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

# 0.5.18 — isolamento de concorrência e regressões de implantação

Preparação e implantação em 19/10/2026, primeiro no schip e depois no subspace.
Esta versão incorpora as correções do incidente do Zabbix. A navegação autenticada
foi confirmada pelo usuário. A implantação teve uma rajada transitória de conflitos
de COMMIT durante a remoção da base de teste. Depois, a investigação isolada
reproduziu dependências causais defasadas; a [correção em fontes](fleet-causal-commit-20261019.md)
foi validada e **ainda não foi implantada**.
Ver [procedimento e resultados](deploy-0.5.18-20261019.md). Isso não homologa todas
as aplicações nem resolve a pendência de concorrência durante manutenção.

As marcas de concorrência passam a usar identidades imutáveis por nomes
completos de banco/tabela, com resolução de colisões e publicação atômica.
O registro é compartilhado pelos workers e pelo agente Fleet. Recuperação de
mutex robusto preserva entradas completas após morte do registrador. A
capacidade é de 32.768 identidades por execução; esgotamento recusa novas
identidades sem criar aliases e permite usar as já registradas e fazer rollback.

Também incorpora a retirada de marcas órfãs após notificação de escrita
recusada, o ReadyForQuery de mensagens PG descartadas antes do despacho e a
reserva de workers PostgreSQL, preservada ao recriar um worker. O padrão
`auto` separa metade do pool para PG quando há protocolos mistos; `0` permite
compartilhar explicitamente. Um único protocolo conserva todo o pool.
O padrão de commit agrupado passa a desligado, sem desativar durabilidade.

`make releasecheck` e `make multibancocheck` executam os testes dirigidos.
`deb-stage`, usado pelo empacotador normal, executa a mesma verificação sobre
o binário efetivamente copiado para o pacote e inclui seu SHA-256 e resultados
em `/usr/share/doc/schipmyserver/regression-acceptance.json`. Uma falha impede
o término do estágio. Os testes criam raízes locais descartáveis; não acessam
subspace, schip ou o ambiente isolado 10.100.2.14.

Cobertura: colisões forçadas, registro simultâneo por fork, morte do
registrador, capacidade, colisões históricas banco/tabela e tabela/tabela,
12 bancos com nomes de tabelas iguais e transações simultâneas, rollback e
leituras não confirmadas, marcas órfãs, enquadramento PG, reserva por protocolo
e recriação do worker, além de Fleet pelos três protocolos com durabilidade.

A reserva por protocolo não é isolamento de CPU/latência por empresa. Dois
bancos no mesmo grupo ainda compartilham workers síncronos. Cargas com essa
exigência precisam de instâncias e recursos próprios; este lançamento não
promete limites de latência para qualquer consulta ou quantidade de bancos.
