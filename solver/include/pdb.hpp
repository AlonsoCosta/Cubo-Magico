#ifndef PDB_HPP
#define PDB_HPP

#include "cubo.hpp"
#include "indice.hpp"

#include <cstdint>
#include <string>
#include <vector>

// Pattern database das quinas, gerada por `make pdb` (src/gerar_pdb.cpp).
//
// tabela[indiceQuinas(cubo)] = número mínimo de movimentos para resolver só as
// quinas. Como resolver o cubo inteiro exige resolver as quinas, esse valor
// nunca passa da distância real: é uma heurística admissível para a busca (#5).

constexpr int CODIGO_ERRO_PDB = 2;  // CONTRATO.md, seção 4.3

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

// Caminho de data/quinas.bin calculado a partir da pasta do executável
// (<pasta do binário>/../data/quinas.bin), e não da pasta atual. Assim o
// ./solver encontra a tabela mesmo quando o Python o chama de outra pasta.
// `argv0` só é usado como alternativa se /proc/self/exe não estiver disponível.
std::string caminhoPadraoTabelaQuinas(const char* argv0 = nullptr);

#endif  // PDB_HPP
