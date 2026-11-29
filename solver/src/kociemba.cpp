#include "kociemba.hpp"

#include "indice.hpp"
#include "movimentos.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <vector>

// ---------------------------------------------------------------------------
// Ideia geral
//
// O IDA* ótimo (#5) busca no cubo inteiro, ~4,3·10^19 estados. O Two-Phase
// quebra o problema em dois espaços bem menores, e em cada um a heurística é
// tão boa que o IDA* termina quase sem errar o caminho:
//
//   Fase 1: só interessam 3 "coordenadas" do cubo:
//     twist  = orientação das 8 quinas   (3^7  = 2.187 valores)
//     flip   = orientação das 12 arestas (2^11 = 2.048 valores)
//     slice  = QUAIS 4 posições guardam as arestas do meio, sem importar a
//              ordem (C(12,4) = 495 valores)
//   O objetivo é twist = 0, flip = 0 e slice = "as 4 na faixa do meio": G1.
//
//   Fase 2: dentro de G1 a orientação já está certa e não muda mais (os 10
//   movimentos de G1 não desorientam nada). Sobram 3 permutações:
//     cp       = permutação das 8 quinas          (8! = 40.320)
//     ud_ep    = permutação das 8 arestas de U/D  (8! = 40.320)
//     slice_ep = permutação das 4 arestas do meio (4! = 24)
//
// Coordenada = número que resume uma parte do estado. Para cada coordenada
// guardamos uma tabela de transição: transicao[valor][movimento] = novo valor.
// Assim, durante a busca, girar o cubo é só ler 3 números de tabelas, sem
// montar Cubo nenhum.
//
// A heurística de cada fase é uma tabela de poda: a distância exata (BFS) de
// cada par de coordenadas até o objetivo. Como resolver o par é necessário
// para resolver a fase, essa distância nunca exagera:
//     h1 = max(poda[slice][twist], poda[slice][flip])
//     h2 = max(poda[slice_ep][cp], poda[slice_ep][ud_ep])
// ---------------------------------------------------------------------------

namespace {

constexpr int NUM_TWIST = 2187;
constexpr int NUM_FLIP = 2048;
constexpr int NUM_SLICE = 495;
constexpr int NUM_CP = 40320;
constexpr int NUM_UD_EP = 40320;
constexpr int NUM_SLICE_EP = 24;

constexpr int NUM_MOVIMENTOS_G1 = 10;
constexpr std::array<int, NUM_MOVIMENTOS_G1> MOVIMENTOS_G1 = {
    MOV_U, MOV_U2, MOV_U_LINHA, MOV_D, MOV_D2, MOV_D_LINHA, MOV_R2, MOV_L2, MOV_F2, MOV_B2
};

// Qualquer estado sai de G0 para G1 em no máximo 12 movimentos, e de G1 até o
// resolvido em no máximo 18 (só com os movimentos de G1).
constexpr int MAX_FASE1 = 12;
constexpr int MAX_FASE2 = 18;

using Transicao18 = std::vector<std::array<uint16_t, NUM_MOVIMENTOS>>;
using Transicao10 = std::vector<std::array<uint16_t, NUM_MOVIMENTOS_G1>>;

// ---------------------------------------------------------------------------
// Coordenadas: Cubo -> número e número -> um Cubo representante
// ---------------------------------------------------------------------------

int combinacao(int n, int k) {
    if (k < 0 || k > n) {
        return 0;
    }
    int resultado = 1;
    for (int i = 0; i < k; ++i) {
        resultado = resultado * (n - i) / (i + 1);
    }
    return resultado;
}

// twist: as 7 primeiras orientações em base 3 (a mesma conta do índice da #4).
int coordTwist(const Cubo& c) {
    return static_cast<int>(indiceOrientacao(c.co));
}

Cubo cuboComTwist(int twist) {
    Cubo c = cuboResolvido();
    c.co = orientacaoDoIndice(static_cast<uint32_t>(twist));
    return c;
}

// flip: as 11 primeiras orientações de aresta em base 2; a 12ª é a paridade.
int coordFlip(const Cubo& c) {
    int flip = 0;
    for (int i = 0; i < NUM_ARESTAS - 1; ++i) {
        flip = flip * 2 + c.eo[i];
    }
    return flip;
}

Cubo cuboComFlip(int flip) {
    Cubo c = cuboResolvido();
    int soma = 0;
    for (int i = NUM_ARESTAS - 2; i >= 0; --i) {
        c.eo[i] = static_cast<uint8_t>(flip & 1);
        soma += c.eo[i];
        flip >>= 1;
    }
    c.eo[NUM_ARESTAS - 1] = static_cast<uint8_t>(soma & 1);
    return c;
}

// slice: o conjunto de posições p0 < p1 < p2 < p3 que guardam arestas do meio
// (FR, FL, BL, BR = 8..11), numerado pelo sistema combinatório:
//     slice = C(p0,1) + C(p1,2) + C(p2,3) + C(p3,4)    (0..494)
// No cubo resolvido as posições são {8, 9, 10, 11}: slice = 494.
int coordSlice(const Cubo& c) {
    int slice = 0;
    int k = 0;
    for (int pos = 0; pos < NUM_ARESTAS; ++pos) {
        if (c.ep[pos] >= FR) {
            ++k;
            slice += combinacao(pos, k);
        }
    }
    return slice;
}

Cubo cuboComSlice(int slice) {
    // Volta do sistema combinatório: do maior k para o menor, a posição é a
    // maior p com C(p, k) <= o que sobrou.
    std::array<bool, NUM_ARESTAS> doMeio{};
    int pos = NUM_ARESTAS - 1;
    for (int k = 4; k >= 1; --k) {
        while (combinacao(pos, k) > slice) {
            --pos;
        }
        doMeio[pos] = true;
        slice -= combinacao(pos, k);
        --pos;
    }

    Cubo c = cuboResolvido();
    uint8_t proximaDoMeio = FR;
    uint8_t proximaOutra = UR;
    for (int p = 0; p < NUM_ARESTAS; ++p) {
        c.ep[p] = doMeio[p] ? proximaDoMeio++ : proximaOutra++;
    }
    return c;
}

// cp: código de Lehmer das 8 quinas (a mesma função da #4).
int coordCp(const Cubo& c) {
    return static_cast<int>(indicePermutacao(c.cp));
}

Cubo cuboComCp(int cp) {
    Cubo c = cuboResolvido();
    c.cp = permutacaoDoIndice(static_cast<uint32_t>(cp));
    return c;
}

// ud_ep: código de Lehmer de ep[0..7]. Só faz sentido em G1, onde as posições
// 0..7 guardam exatamente as arestas 0..7.
int coordUdEp(const Cubo& c) {
    std::array<uint8_t, 8> ud{};
    std::copy(c.ep.begin(), c.ep.begin() + 8, ud.begin());
    return static_cast<int>(indicePermutacao(ud));
}

Cubo cuboComUdEp(int udEp) {
    Cubo c = cuboResolvido();
    const std::array<uint8_t, 8> ud = permutacaoDoIndice(static_cast<uint32_t>(udEp));
    std::copy(ud.begin(), ud.end(), c.ep.begin());
    return c;
}

// slice_ep: código de Lehmer das 4 arestas do meio (posições 8..11).
int coordSliceEp(const Cubo& c) {
    int indice = 0;
    for (int i = 8; i < NUM_ARESTAS; ++i) {
        int menoresADireita = 0;
        for (int j = i + 1; j < NUM_ARESTAS; ++j) {
            if (c.ep[j] < c.ep[i]) {
                ++menoresADireita;
            }
        }
        indice = indice * (NUM_ARESTAS - i) + menoresADireita;
    }
    return indice;
}

Cubo cuboComSliceEp(int sliceEp) {
    std::array<int, 4> digitos{};
    for (int i = 3; i >= 0; --i) {
        digitos[i] = sliceEp % (4 - i);
        sliceEp /= (4 - i);
    }
    std::vector<uint8_t> disponiveis = {FR, FL, BL, BR};
    Cubo c = cuboResolvido();
    for (int i = 0; i < 4; ++i) {
        c.ep[8 + i] = disponiveis[digitos[i]];
        disponiveis.erase(disponiveis.begin() + digitos[i]);
    }
    return c;
}

// ---------------------------------------------------------------------------
// Geração das tabelas
// ---------------------------------------------------------------------------

// transicao[valor][j] = coordenada depois de aplicar movimentos[j] a um cubo
// com essa coordenada. Funciona porque cada coordenada só depende da parte do
// cubo que ela descreve: qualquer representante dá o mesmo resultado.
template <std::size_t N>
std::vector<std::array<uint16_t, N>> gerarTransicao(int numValores, Cubo (*montar)(int),
                                                    int (*coordenada)(const Cubo&),
                                                    const std::array<int, N>& movimentos) {
    std::vector<std::array<uint16_t, N>> tabela(numValores);
    for (int v = 0; v < numValores; ++v) {
        const Cubo c = montar(v);
        for (std::size_t j = 0; j < N; ++j) {
            tabela[v][j] = static_cast<uint16_t>(coordenada(aplicarMovimento(c, movimentos[j])));
        }
    }
    return tabela;
}

// Tabela de poda de um par de coordenadas (a, b): BFS a partir do objetivo
// (a0, b0). poda[a * numB + b] = menor número de movimentos até o objetivo.
template <std::size_t N>
std::vector<int8_t> gerarPoda(const std::vector<std::array<uint16_t, N>>& transA,
                              const std::vector<std::array<uint16_t, N>>& transB, int a0, int b0) {
    const int numA = static_cast<int>(transA.size());
    const int numB = static_cast<int>(transB.size());
    std::vector<int8_t> poda(static_cast<std::size_t>(numA) * numB, -1);

    std::vector<uint32_t> fila;
    fila.reserve(poda.size());
    const uint32_t inicio = static_cast<uint32_t>(a0 * numB + b0);
    poda[inicio] = 0;
    fila.push_back(inicio);

    for (std::size_t cabeca = 0; cabeca < fila.size(); ++cabeca) {
        const uint32_t atual = fila[cabeca];
        const int a = static_cast<int>(atual / numB);
        const int b = static_cast<int>(atual % numB);
        for (std::size_t j = 0; j < N; ++j) {
            const uint32_t vizinho = static_cast<uint32_t>(transA[a][j]) * numB + transB[b][j];
            if (poda[vizinho] < 0) {
                poda[vizinho] = static_cast<int8_t>(poda[atual] + 1);
                fila.push_back(vizinho);
            }
        }
    }
    return poda;
}

std::array<int, NUM_MOVIMENTOS> todosMovimentos() {
    std::array<int, NUM_MOVIMENTOS> m{};
    for (int i = 0; i < NUM_MOVIMENTOS; ++i) {
        m[i] = i;
    }
    return m;
}

struct TabelasKociemba {
    Transicao18 twist, flip, slice;
    Transicao10 cp, udEp, sliceEp;
    std::vector<int8_t> podaSliceTwist, podaSliceFlip;  // fase 1
    std::vector<int8_t> podaSliceEpCp, podaSliceEpUdEp;  // fase 2
    int sliceResolvido = 0;
    double segundosGeracao = 0.0;

    TabelasKociemba() {
        const auto inicio = std::chrono::steady_clock::now();
        const std::array<int, NUM_MOVIMENTOS> todos = todosMovimentos();

        twist = gerarTransicao(NUM_TWIST, cuboComTwist, coordTwist, todos);
        flip = gerarTransicao(NUM_FLIP, cuboComFlip, coordFlip, todos);
        slice = gerarTransicao(NUM_SLICE, cuboComSlice, coordSlice, todos);
        cp = gerarTransicao(NUM_CP, cuboComCp, coordCp, MOVIMENTOS_G1);
        udEp = gerarTransicao(NUM_UD_EP, cuboComUdEp, coordUdEp, MOVIMENTOS_G1);
        sliceEp = gerarTransicao(NUM_SLICE_EP, cuboComSliceEp, coordSliceEp, MOVIMENTOS_G1);

        const Cubo resolvido = cuboResolvido();
        sliceResolvido = coordSlice(resolvido);
        podaSliceTwist = gerarPoda(slice, twist, sliceResolvido, 0);
        podaSliceFlip = gerarPoda(slice, flip, sliceResolvido, 0);
        podaSliceEpCp = gerarPoda(sliceEp, cp, 0, 0);
        podaSliceEpUdEp = gerarPoda(sliceEp, udEp, 0, 0);

        segundosGeracao =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - inicio).count();
    }
};

// Geradas uma única vez, na primeira chamada (static local).
const TabelasKociemba& tabelas() {
    static const TabelasKociemba t;
    return t;
}

// ---------------------------------------------------------------------------
// Busca
// ---------------------------------------------------------------------------

struct BuscaKociemba {
    const TabelasKociemba& t;
    const Cubo& inicial;
    OpcoesKociemba opcoes;
    std::chrono::steady_clock::time_point inicio;
    uint64_t nos = 0;
    bool parar = false;

    // Caminho atual (fase 1 seguida da fase 2) e a melhor solução até agora.
    std::array<uint8_t, MAX_FASE1 + MAX_FASE2> caminho{};
    std::array<uint8_t, MAX_FASE1 + MAX_FASE2> melhor{};
    int melhorTotal = MAX_FASE1 + MAX_FASE2 + 1;  // "nenhuma ainda"
    int melhorFase1 = 0;

    BuscaKociemba(const TabelasKociemba& tab, const Cubo& c, const OpcoesKociemba& o)
        : t(tab), inicial(c), opcoes(o), inicio(std::chrono::steady_clock::now()) {}

    bool achouAlguma() const { return melhorTotal <= MAX_FASE1 + MAX_FASE2; }

    double segundos() const {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - inicio).count();
    }

    int h1(int twist, int flip, int slice) const {
        return std::max(t.podaSliceTwist[slice * NUM_TWIST + twist],
                        t.podaSliceFlip[slice * NUM_FLIP + flip]);
    }

    int h2(int cp, int udEp, int sliceEp) const {
        return std::max(t.podaSliceEpCp[sliceEp * NUM_CP + cp],
                        t.podaSliceEpUdEp[sliceEp * NUM_UD_EP + udEp]);
    }

    // Fase 1: DFS que procura sequências de exatamente `restante` movimentos
    // que levam a G1. h1 == 0 se e só se o estado está em G1.
    void fase1(int twist, int flip, int slice, int g, int restante, int anterior) {
        ++nos;
        if ((nos & 1023) == 0 && achouAlguma() && segundos() > opcoes.tempoMaximo) {
            parar = true;
        }
        if (parar) {
            return;
        }

        if (restante == 0) {
            // Se o último movimento já é de G1, o estado anterior também estava
            // em G1: essa solução da fase 1 é uma mais curta (já testada na
            // iteração anterior) com um movimento de G1 a mais. Pula.
            if (g > 0 && movimentoDeG1(anterior)) {
                return;
            }
            iniciarFase2(g, anterior);
            return;
        }

        for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
            if (!movimentoPermitido(anterior, m)) {
                continue;
            }
            const int nt = t.twist[twist][m];
            const int nf = t.flip[flip][m];
            const int ns = t.slice[slice][m];
            if (h1(nt, nf, ns) > restante - 1) {
                continue;
            }
            caminho[g] = static_cast<uint8_t>(m);
            fase1(nt, nf, ns, g + 1, restante - 1, m);
            if (parar) {
                return;
            }
        }
    }

    // Chegou em G1 com g movimentos: monta o cubo de verdade (uma vez só) para
    // tirar as coordenadas da fase 2 e roda o IDA* da fase 2. O limite é o que
    // falta para bater a melhor solução até agora.
    void iniciarFase2(int g, int anterior) {
        Cubo c = inicial;
        for (int i = 0; i < g; ++i) {
            aplicarMovimentoEm(c, caminho[i]);
        }
        const int cp = coordCp(c);
        const int udEp = coordUdEp(c);
        const int sliceEp = coordSliceEp(c);

        const int limiteMaximo = std::min(MAX_FASE2, melhorTotal - 1 - g);
        for (int limite = h2(cp, udEp, sliceEp); limite <= limiteMaximo; ++limite) {
            if (fase2(cp, udEp, sliceEp, g, limite, anterior)) {
                melhorTotal = g + limite;
                melhorFase1 = g;
                melhor = caminho;
                if (melhorTotal <= opcoes.profundidadeAlvo) {
                    parar = true;
                }
                return;
            }
        }
    }

    // Fase 2: DFS só com os 10 movimentos de G1. O `anterior` do primeiro
    // movimento é o último da fase 1, então movimentoPermitido() também evita
    // repetir a face (ou inverter faces opostas) na emenda entre as fases.
    bool fase2(int cp, int udEp, int sliceEp, int g, int restante, int anterior) {
        ++nos;
        if (restante == 0) {
            return cp == 0 && udEp == 0 && sliceEp == 0;
        }
        for (int j = 0; j < NUM_MOVIMENTOS_G1; ++j) {
            const int m = MOVIMENTOS_G1[j];
            if (!movimentoPermitido(anterior, m)) {
                continue;
            }
            const int nc = t.cp[cp][j];
            const int nu = t.udEp[udEp][j];
            const int ns = t.sliceEp[sliceEp][j];
            if (h2(nc, nu, ns) > restante - 1) {
                continue;
            }
            caminho[g] = static_cast<uint8_t>(m);
            if (fase2(nc, nu, ns, g + 1, restante - 1, m)) {
                return true;
            }
        }
        return false;
    }
};

}  // namespace

bool movimentoDeG1(int movimento) {
    return std::find(MOVIMENTOS_G1.begin(), MOVIMENTOS_G1.end(), movimento) != MOVIMENTOS_G1.end();
}

double prepararTabelasKociemba() {
    return tabelas().segundosGeracao;
}

// ---------------------------------------------------------------------------
// Laço principal
//
// Aprofundamento iterativo na fase 1: tenta soluções da fase 1 com 0, 1, 2...
// movimentos. Cada uma vira um ponto de partida para a fase 2. A primeira
// solução completa sai rápido; depois continuamos (até o tempo acabar) porque
// uma fase 1 um pouco mais longa muitas vezes deixa uma fase 2 bem mais curta.
// Uma fase 1 com tamanho >= melhor total não pode melhorar nada: aí paramos.
// ---------------------------------------------------------------------------
ResultadoBusca resolverKociemba(const Cubo& cubo, const OpcoesKociemba& opcoes, int* tamanhoFase1) {
    const TabelasKociemba& t = tabelas();
    BuscaKociemba busca(t, cubo, opcoes);
    ResultadoBusca resultado;

    const int twist = coordTwist(cubo);
    const int flip = coordFlip(cubo);
    const int slice = coordSlice(cubo);

    for (int profundidade = busca.h1(twist, flip, slice); profundidade <= MAX_FASE1; ++profundidade) {
        if (profundidade >= busca.melhorTotal) {
            break;
        }
        const uint64_t nosAntes = busca.nos;
        busca.fase1(twist, flip, slice, 0, profundidade, -1);
        resultado.limites.push_back(profundidade);
        resultado.nosPorIteracao.push_back(busca.nos - nosAntes);
        if (busca.parar) {
            break;
        }
    }

    resultado.encontrou = busca.achouAlguma();
    if (resultado.encontrou) {
        resultado.solucao.assign(busca.melhor.begin(), busca.melhor.begin() + busca.melhorTotal);
    }
    if (tamanhoFase1 != nullptr) {
        *tamanhoFase1 = resultado.encontrou ? busca.melhorFase1 : 0;
    }
    resultado.nos = busca.nos;
    resultado.segundos = busca.segundos();
    return resultado;
}
