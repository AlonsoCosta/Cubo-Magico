#include "arestas.hpp"

#include "movimentos.hpp"

bool EstadoArestas::operator==(const EstadoArestas& outro) const {
    return pos == outro.pos && ori == outro.ori;
}

bool EstadoArestas::operator!=(const EstadoArestas& outro) const {
    return !(*this == outro);
}

EstadoArestas arestasDoCubo(const Cubo& cubo, int grupo) {
    const int primeira = ARESTAS_POR_GRUPO * grupo;
    EstadoArestas estado{};
    for (int p = 0; p < NUM_ARESTAS; ++p) {
        const int k = cubo.ep[p] - primeira;
        if (k >= 0 && k < ARESTAS_POR_GRUPO) {
            estado.pos[k] = static_cast<uint8_t>(p);
            estado.ori[k] = cubo.eo[p];
        }
    }
    return estado;
}

// ---------------------------------------------------------------------------
// Movimento só nas 6 arestas
//
// As tabelas de movimentos.hpp estão no formato "pull": a peça que estava na
// posição tabela.ep[i] vai para a posição i. Aqui acompanhamos peças, então
// precisamos do caminho contrário: destino[j] = para onde vai a peça que está
// em j. A orientação nova é a antiga mais a da tabela na posição de chegada.
// ---------------------------------------------------------------------------
namespace {

struct Destinos {
    std::array<std::array<uint8_t, NUM_ARESTAS>, NUM_MOVIMENTOS> destino{};

    Destinos() {
        for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
            const TabelaMovimento& tab = tabelaMovimento(m);
            for (int i = 0; i < NUM_ARESTAS; ++i) {
                destino[m][tab.ep[i]] = static_cast<uint8_t>(i);
            }
        }
    }
};

const Destinos& destinos() {
    static const Destinos d;
    return d;
}

}  // namespace

EstadoArestas aplicarMovimentoArestas(const EstadoArestas& estado, int movimento) {
    const TabelaMovimento& tab = tabelaMovimento(movimento);
    const std::array<uint8_t, NUM_ARESTAS>& destino = destinos().destino[movimento];
    EstadoArestas novo{};
    for (int k = 0; k < ARESTAS_POR_GRUPO; ++k) {
        const uint8_t nova = destino[estado.pos[k]];
        novo.pos[k] = nova;
        novo.ori[k] = static_cast<uint8_t>(estado.ori[k] ^ tab.eo[nova]);
    }
    return novo;
}

// ---------------------------------------------------------------------------
// Arranjo das posições: parecido com o código de Lehmer da #4, mas as 6 peças
// escolhem entre 12 posições. A 1ª peça tem 12 opções, a 2ª tem 11 (as que
// sobraram), ..., a 6ª tem 7. Para cada peça k, o "dígito" é a posição dela
// contada só entre as posições ainda livres:
//
//     dígito[k] = pos[k] - (quantas peças anteriores estão em posição menor)
//     arranjo   = dígito[0]*11*10*9*8*7 + dígito[1]*10*9*8*7 + ... + dígito[5]
//
// Calculado pela regra de Horner: arranjo = (...(dígito[0])*11 + dígito[1])*10 ...
// ---------------------------------------------------------------------------
uint32_t indiceArestas(const EstadoArestas& estado) {
    uint32_t arranjo = 0;
    uint32_t orientacao = 0;
    for (int k = 0; k < ARESTAS_POR_GRUPO; ++k) {
        uint32_t ocupadasAntes = 0;
        for (int j = 0; j < k; ++j) {
            if (estado.pos[j] < estado.pos[k]) {
                ++ocupadasAntes;
            }
        }
        arranjo = arranjo * static_cast<uint32_t>(NUM_ARESTAS - k) + (estado.pos[k] - ocupadasAntes);
        orientacao = orientacao * 2 + estado.ori[k];
    }
    return arranjo * NUM_ORIENTACOES_ARESTAS + orientacao;
}

uint32_t indiceArestas(const Cubo& cubo, int grupo) {
    return indiceArestas(arestasDoCubo(cubo, grupo));
}

EstadoArestas arestasDoIndice(uint32_t indice) {
    EstadoArestas estado{};

    uint32_t orientacao = indice % NUM_ORIENTACOES_ARESTAS;
    for (int k = ARESTAS_POR_GRUPO - 1; k >= 0; --k) {
        estado.ori[k] = static_cast<uint8_t>(orientacao & 1);
        orientacao >>= 1;
    }

    // Extrai os dígitos (do menos para o mais significativo) e depois, para
    // cada peça, pega a dígito[k]-ésima posição ainda livre.
    uint32_t arranjo = indice / NUM_ORIENTACOES_ARESTAS;
    std::array<uint8_t, ARESTAS_POR_GRUPO> digitos{};
    for (int k = ARESTAS_POR_GRUPO - 1; k >= 0; --k) {
        const uint32_t base = static_cast<uint32_t>(NUM_ARESTAS - k);
        digitos[k] = static_cast<uint8_t>(arranjo % base);
        arranjo /= base;
    }

    std::array<bool, NUM_ARESTAS> ocupada{};
    for (int k = 0; k < ARESTAS_POR_GRUPO; ++k) {
        int livres = -1;
        int p = 0;
        for (; p < NUM_ARESTAS; ++p) {
            if (!ocupada[p] && ++livres == digitos[k]) {
                break;
            }
        }
        ocupada[p] = true;
        estado.pos[k] = static_cast<uint8_t>(p);
    }
    return estado;
}
