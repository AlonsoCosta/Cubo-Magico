#include "cubo.hpp"
#include "movimentos.hpp"
#include "pdb.hpp"

#include <chrono>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char* argv[]) {
    std::string entrada;
    bool debug = false;

    if (argc == 2) {
        entrada = argv[1];
    } else if (argc == 3 && std::string(argv[1]) == "--debug") {
        entrada = argv[2];
        debug = true;
    } else {
        std::cerr << "Uso: " << argv[0] << " \"<embaralhamento>\"\n";
        return 1;
    }

    std::vector<int> movimentos;
    std::string erro;
    if (!parsearSequencia(entrada, movimentos, erro)) {
        std::cerr << "Erro: " << erro << "\n";
        return 1;
    }

    const auto inicioCarga = std::chrono::steady_clock::now();
    const std::string caminhoPdb = caminhoPadraoTabelaQuinas(argv[0]);
    TabelaQuinas pdb;
    if (!pdb.carregar(caminhoPdb, erro)) {
        std::cerr << erro << "\n";
        return CODIGO_ERRO_PDB;
    }
    const double segundosCarga =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - inicioCarga).count();

    const Cubo cubo = aplicarSequencia(cuboResolvido(), movimentos);
    imprimirEstado(cubo);

    if (debug) {
        std::cout << "PDB: " << caminhoPdb << " (carregada em " << segundosCarga << " s)\n";
        std::cout << "Heuristica (quinas): " << static_cast<int>(pdb.distancia(cubo)) << "\n";
    }
    return 0;
}
