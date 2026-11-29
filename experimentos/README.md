# Experimentos para o Relatório (Issue #9)

## Como reproduzir

A partir da raiz do repositório (com `solver/solver` compilado e as tabelas em `data/` geradas via `make pdb` e `make pdb-arestas` na pasta `solver/`):

```bash
python3 experimentos/benchmark.py
```

Configuração usada em [`resultados.csv`](resultados.csv):
- **Semente aleatória fixa:** `2026` (sem movimentos consecutivos na mesma face);
- **Tamanhos de embaralhamento (`k`):** 6 a 14 movimentos, **20 cubos** para cada `k` (180 execuções no total);
- **Modo e heurística:** `--modo=otimo` com a heurística completa `max(quinas, arestas_0, arestas_1)`.

## Resumo dos resultados

| `k` | Profundidade média | Nós (média) | Nós (mediana) | Tempo médio (s) |
|---:|---:|---:|---:|---:|
| 6 | 5,65 | 51,0 | 49,0 | 0,0000 |
| 7 | 6,90 | 153,3 | 76,5 | 0,0001 |
| 8 | 7,60 | 165,2 | 135,5 | 0,0001 |
| 9 | 8,95 | 1.203,8 | 860,0 | 0,0006 |
| 10 | 9,70 | 5.194,6 | 3.956,0 | 0,0019 |
| 11 | 10,75 | 23.272,2 | 19.146,5 | 0,0083 |
| 12 | 11,50 | 272.476,5 | 182.999,5 | 0,0981 |
| 13 | 12,40 | 2.443.509,2 | 1.934.054,5 | 0,8709 |
| 14 | 13,05 | 15.102.759,3 | 8.078.820,0 | 5,4877 |

![Nós expandidos em função do tamanho do embaralhamento (escala logarítmica)](nos_vs_k.png)

## Análise: crescimento exponencial e efeito da poda

O número de nós expandidos pelo IDA\* cresce exponencialmente com o tamanho do embaralhamento `k`, o que fica evidente pela tendência aproximadamente linear da curva no gráfico em escala logarítmica (de ~51 nós em `k = 6` para ~15,1 milhões em `k = 14`, um salto de mais de cinco ordens de grandeza). Isso ocorre porque, a cada movimento adicional que aumenta a profundidade ótima `C*`, a busca em profundidade com aprofundamento iterativo precisa explorar uma camada a mais da árvore de estados, multiplicando o total de nós por um fator de ramificação efetivo próximo ao da árvore podada (~13,35) sempre que a heurística não consegue cortar o ramo antecipadamente (`g + h <= C*`). Nesse cenário, duas otimizações são decisivas para viabilizar `k` maiores: a **poda de movimentos redundantes** (proibir a mesma face em sequência e impor ordem entre faces opostas que comutam, reduzindo o fator de ramificação de `18` para `~13,35`) e a **heurística mais informada** (`max(quinas, arestas_0, arestas_1)`). Nas medições da issue #5 (PR #18, usando apenas a tabela das quinas em 5 cubos), a poda sozinha já reduziu os nós em `k = 10` de **44.135.827** (`2,508 s`) para **3.100.813** (`0,212 s`) — uma redução de **~14×** —, enquanto o acréscimo das tabelas de arestas na busca ótima reduz a média em `k = 10` para **~5.195 nós** (`0,0019 s`), permitindo resolver `k = 14` em ~5,5 s em média.
