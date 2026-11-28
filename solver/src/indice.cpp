#include "indice.hpp"
#include "movimentos.hpp"

bool EstadoQuinas::operator==(const EstadoQuinas& outro) const {
    return cp == outro.cp && co == outro.co;
}

bool EstadoQuinas::operator!=(const EstadoQuinas& outro) const {
    return !(*this == outro);
}

EstadoQuinas quinasDoCubo(const Cubo& cubo) {
    return EstadoQuinas{cubo.cp, cubo.co};
}

// ---------------------------------------------------------------------------
// Movimento só nas quinas
//
// Um movimento nunca mistura quinas com arestas: as tabelas de movimentos.hpp
// já guardam as duas partes separadas. Por isso, para a pattern database basta
// aplicar a parte das quinas (8 posições) e ignorar as 12 arestas, sem copiar
// nem atualizar um Cubo inteiro a cada vizinho gerado.
// ---------------------------------------------------------------------------
EstadoQuinas aplicarMovimentoQuinas(const EstadoQuinas& quinas, int movimento) {
    const TabelaMovimento& tab = tabelaMovimento(movimento);
    EstadoQuinas novo{};
    for (int i = 0; i < NUM_QUINAS; ++i) {
        const uint8_t origem = tab.cp[i];
        novo.cp[i] = quinas.cp[origem];
        uint8_t ori = static_cast<uint8_t>(quinas.co[origem] + tab.co[i]);
        if (ori >= 3) {
            ori = static_cast<uint8_t>(ori - 3);
        }
        novo.co[i] = ori;
    }
    return novo;
}

// ---------------------------------------------------------------------------
// Permutação: código de Lehmer
//
// Para cada posição i, c[i] = quantas peças à direita de i são menores que
// cp[i]. Como há (7 - i) posições à direita, 0 <= c[i] <= 7 - i, então c é um
// número no sistema fatorial:
//
//     indice = c[0]*7! + c[1]*6! + ... + c[6]*1! + c[7]*0!
//
// Calculamos pela regra de Horner: indice = (...((c[0])*7 + c[1])*6 + ...)*1 + c[7].
//
// Exemplo com 3 peças, [2, 0, 1]: c = [2, 0, 0] -> 2*2! + 0*1! + 0*0! = 4.
// ---------------------------------------------------------------------------
uint32_t indicePermutacao(const std::array<uint8_t, NUM_QUINAS>& cp) {
    uint32_t indice = 0;
    for (int i = 0; i < NUM_QUINAS; ++i) {
        uint32_t menoresADireita = 0;
        for (int j = i + 1; j < NUM_QUINAS; ++j) {
            if (cp[j] < cp[i]) {
                ++menoresADireita;
            }
        }
        indice = indice * static_cast<uint32_t>(NUM_QUINAS - i) + menoresADireita;
    }
    return indice;
}

// Caminho inverso: extrai os dígitos fatoriais (do menos para o mais
// significativo) e depois, da esquerda para a direita, c[i] diz qual das peças
// ainda não usadas (em ordem crescente) ocupa a posição i.
std::array<uint8_t, NUM_QUINAS> permutacaoDoIndice(uint32_t indice) {
    std::array<uint8_t, NUM_QUINAS> digitos{};
    for (int i = NUM_QUINAS - 1; i >= 0; --i) {
        const uint32_t base = static_cast<uint32_t>(NUM_QUINAS - i);
        digitos[i] = static_cast<uint8_t>(indice % base);
        indice /= base;
    }

    std::array<uint8_t, NUM_QUINAS> disponiveis{};
    for (int i = 0; i < NUM_QUINAS; ++i) {
        disponiveis[i] = static_cast<uint8_t>(i);
    }
    int restantes = NUM_QUINAS;

    std::array<uint8_t, NUM_QUINAS> cp{};
    for (int i = 0; i < NUM_QUINAS; ++i) {
        const int k = digitos[i];
        cp[i] = disponiveis[k];
        // Remove a peça usada mantendo as restantes em ordem crescente.
        for (int j = k; j < restantes - 1; ++j) {
            disponiveis[j] = disponiveis[j + 1];
        }
        --restantes;
    }
    return cp;
}

// ---------------------------------------------------------------------------
// Orientação: base 3 com as 7 primeiras quinas
//
//     indice = co[0]*3^6 + co[1]*3^5 + ... + co[6]*3^0
//
// co[7] não entra: como (co[0] + ... + co[7]) % 3 == 0 em todo cubo válido,
// ela é recuperada a partir das outras 7.
// ---------------------------------------------------------------------------
uint32_t indiceOrientacao(const std::array<uint8_t, NUM_QUINAS>& co) {
    uint32_t indice = 0;
    for (int i = 0; i < NUM_QUINAS - 1; ++i) {
        indice = indice * 3 + co[i];
    }
    return indice;
}

std::array<uint8_t, NUM_QUINAS> orientacaoDoIndice(uint32_t indice) {
    std::array<uint8_t, NUM_QUINAS> co{};
    int soma = 0;
    for (int i = NUM_QUINAS - 2; i >= 0; --i) {
        co[i] = static_cast<uint8_t>(indice % 3);
        indice /= 3;
        soma += co[i];
    }
    co[NUM_QUINAS - 1] = static_cast<uint8_t>((3 - soma % 3) % 3);
    return co;
}

// ---------------------------------------------------------------------------
// Índice combinado
// ---------------------------------------------------------------------------
uint32_t indiceQuinas(const EstadoQuinas& quinas) {
    return indicePermutacao(quinas.cp) * NUM_ORIENTACOES_QUINAS + indiceOrientacao(quinas.co);
}

uint32_t indiceQuinas(const Cubo& cubo) {
    return indicePermutacao(cubo.cp) * NUM_ORIENTACOES_QUINAS + indiceOrientacao(cubo.co);
}

EstadoQuinas quinasDoIndice(uint32_t indice) {
    return EstadoQuinas{
        permutacaoDoIndice(indice / NUM_ORIENTACOES_QUINAS),
        orientacaoDoIndice(indice % NUM_ORIENTACOES_QUINAS)
    };
}
