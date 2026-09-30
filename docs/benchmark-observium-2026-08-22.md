> Registro técnico histórico. Para instalar e desenvolver com a versão deste kit, consulte [INSTALL.md](../INSTALL.md).

<!--
  Copyright (c) 1988 Eurico Schmidt <euricosalvesschmidt@gmail.com>
  Todos os direitos reservados. All rights reserved.
  Documentacao proprietaria e confidencial.
-->

# Comparacao operacional: Observium

Data: 2026-08-22. Origem: MySQL 5.7.42 no servidor de producao. Destino:
SchipMyServer 0.2.97 (`8.0.35-schipdb`) no `cli000-px`.

## Metodo

As medicões foram executadas localmente em cada servidor, usando a conexao e
as credenciais reais do Observium. Cada consulta teve 3 aquecimentos e 30
repeticoes na mesma conexao PHP/mysqli. Sao somente leituras. Portanto este e'
um benchmark operacional do servico instalado (hardware, banco e dados atuais),
nao uma afirmacao isolada sobre um motor em hardware identico.

| Consulta real | MySQL mediana / p95 | SchipMyServer mediana / p95 | Ganho na mediana |
| --- | ---: | ---: | ---: |
| Agregacao de portas usada pelo dashboard | 8,95 / 10,12 ms | 3,14 / 6,47 ms | **2,85x** |
| `COUNT` de sensores ativos | 1,34 / 1,40 ms | 0,56 / 0,59 ms | **2,38x** |
| Ultimas 1.000 portas, com `JOIN devices` | 5,48 / 5,75 ms | 5,06 / 5,52 ms | **1,08x** |

## Concorrencia

Foram abertas 8 conexoes simultaneas; cada uma executou as tres consultas 30
vezes (720 consultas no total). Tempo de parede:

| Banco | Tempo | Vazao equivalente |
| --- | ---: | ---: |
| MySQL de producao | 1,621 s | 444 consultas/s |
| SchipMyServer | 0,934 s | 771 consultas/s |

Neste cenario o destino terminou **1,74x mais rapido**. A diferenca maior nas
agregacoes e' a que interessa diretamente ao dashboard; na consulta que devolve
1.000 linhas o custo de serializar/enviar os resultados domina, por isso os
tempos ficam proximos.

## Leitura correta do resultado

O resultado sustenta que a migracao esta' mais rapida na carga observada, sem
reivindicar que os motores foram comparados sob hardware identico. Para uma
comparacao estritamente de engine, o proximo passo seria restaurar o mesmo dump
em ambos no mesmo host e repetir este roteiro.

---

### Propriedade Intelectual e Contato

**schipmyserver** é um software proprietário desenvolvido e mantido por:

* **Autor:** Eurico Schmidt
* **Contato Comercial / Avaliação Técnica:** `euricoalvesschmidt@gmail.com`
* **Licenciamento:** Proprietário / Avaliação Técnica sob Demanda. O uso em produção, distribuição de binários ou engenharia reversa são estritamente proibidos sem contrato prévio de licença comercial.

*Copyright © 1988 Eurico Schmidt. Todos os direitos reservados.*

