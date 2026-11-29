#ifndef PDB_HPP
#define PDB_HPP

#include "arestas.hpp"
#include "cubo.hpp"
#include "indice.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

// Pattern database das quinas, gerada por `make pdb` (src/gerar_pdb.cpp).
//
// tabela[indiceQuinas(cubo)] = número mínimo de movimentos para resolver só as
// quinas. Como resolver o cubo inteiro exige resolver as quinas, esse valor
// nunca passa da distância real: é uma heurística admissível para a busca (#5).

constexpr int CODIGO_ERRO_PDB = 2;  // CONTRATO.md, seção 4.3

// Quantos estados das quinas existem em cada profundidade (0..11), segundo a
// issue #4 (Korf, 1997). Usado para validar a geração e o arquivo carregado.
constexpr int PROFUNDIDADE_MAXIMA_QUINAS = 11;
constexpr std::array<uint64_t, PROFUNDIDADE_MAXIMA_QUINAS + 1> DISTRIBUICAO_ESPERADA_QUINAS = {
    1, 18, 243, 2874, 28000, 205416, 1168516, 5402628, 20776176, 45391616, 15139616, 64736
};

class TabelaQuinas {
public:
    // Lê o arquivo inteiro para a memória. Em caso de falha (arquivo ausente,
    // ilegível ou com tamanho diferente de NUM_ESTADOS_QUINAS), devolve false e
    // preenche `erro` com uma mensagem pronta para stderr.
    bool carregar(const std::string& caminho, std::string& erro);

    bool carregada() const { return dados_.size() == NUM_ESTADOS_QUINAS; }

    uint8_t distancia(uint32_t indice) const { return dados_[indice]; }
    uint8_t distancia(const EstadoQuinas& quinas) const { return dados_[indiceQuinas(quinas)]; }
    uint8_t distancia(const Cubo& cubo) const { return dados_[indiceQuinas(cubo)]; }

private:
    std::vector<uint8_t> dados_;
};

// Pattern database de 6 arestas (#10), gerada por `make pdb-arestas`.
// tabela[indiceArestas(cubo, grupo)] = mínimo de movimentos para levar só
// essas 6 arestas ao lugar. Também é admissível.
class TabelaArestas {
public:
    bool carregar(const std::string& caminho, std::string& erro);

    bool carregada() const { return dados_.size() == NUM_ESTADOS_ARESTAS; }

    uint8_t distancia(uint32_t indice) const { return dados_[indice]; }

private:
    std::vector<uint8_t> dados_;
};

// Caminho de data/quinas.bin calculado a partir da pasta do executável
// (<pasta do binário>/../data/quinas.bin), e não da pasta atual. Assim o
// ./solver encontra a tabela mesmo quando o Python o chama de outra pasta.
// `argv0` só é usado como alternativa se /proc/self/exe não estiver disponível.
std::string caminhoPadraoTabelaQuinas(const char* argv0 = nullptr);

// O mesmo para data/arestas_0.bin e data/arestas_1.bin (grupo 0 ou 1).
std::string caminhoPadraoTabelaArestas(int grupo, const char* argv0 = nullptr);

#endif  // PDB_HPP
