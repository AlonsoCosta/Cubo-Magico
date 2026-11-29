#include "cubo.hpp"
#include "ida_star.hpp"
#include "movimentos.hpp"
#include "pdb.hpp"

#include <chrono>
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

// Saída conforme CONTRATO.md, seção 4.2: exatamente duas linhas em stdout.
//   linha 1: a solução (vazia se já resolvido)
//   linha 2: nos=<inteiro> tempo=<segundos> profundidade=<inteiro>
// Com --debug, as informações extras vão para stderr, para não quebrar o
// formato de stdout.

namespace {

std::string formatarSegundos(double segundos) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.4f", segundos);
    return buffer;
}

void imprimirDepuracao(const Cubo& cubo, const TabelaQuinas& pdb, const std::string& caminhoPdb,
                       double segundosCarga, const ResultadoBusca& resultado) {
    std::cerr << "--- depuracao ---\n";
    imprimirEstado(cubo, std::cerr);
    std::cerr << "PDB: " << caminhoPdb << " (carregada em " << formatarSegundos(segundosCarga)
              << " s)\n";
    std::cerr << "Heuristica inicial (quinas): " << static_cast<int>(pdb.distancia(cubo)) << "\n";
    std::cerr << "Iteracoes do IDA*:\n";
    for (std::size_t i = 0; i < resultado.limites.size(); ++i) {
        std::cerr << "  limite=" << resultado.limites[i] << " nos=" << resultado.nosPorIteracao[i]
                  << "\n";
    }
    if (resultado.segundos > 0) {
        std::cerr << "Nos por segundo: " << static_cast<uint64_t>(resultado.nos / resultado.segundos)
                  << "\n";
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    std::string entrada;
    bool debug = false;

    if (argc == 2) {
        entrada = argv[1];
    } else if (argc == 3 && std::string(argv[1]) == "--debug") {
        entrada = argv[2];
        debug = true;
    } else {
        std::cerr << "Uso: " << argv[0] << " [--debug] \"<embaralhamento>\"\n";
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
    const ResultadoBusca resultado = resolverIdaStar(cubo, pdb);
    if (!resultado.encontrou) {
        std::cerr << "Erro interno: nenhuma solucao com ate " << PROFUNDIDADE_MAXIMA
                  << " movimentos.\n";
        return 3;
    }

    if (debug) {
        imprimirDepuracao(cubo, pdb, caminhoPdb, segundosCarga, resultado);
    }

    std::cout << sequenciaParaTexto(resultado.solucao) << "\n"
              << "nos=" << resultado.nos << " tempo=" << formatarSegundos(resultado.segundos)
              << " profundidade=" << resultado.solucao.size() << "\n";
    return 0;
}
