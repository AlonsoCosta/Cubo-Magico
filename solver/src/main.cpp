#include "cubo.hpp"
#include "ida_star.hpp"
#include "kociemba.hpp"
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
//
// Uso: ./solver [--debug] [--modo=otimo|subotimo] "<embaralhamento>"
//   otimo    (padrão): IDA* com a tabela das quinas (#5). Menor solução possível,
//            mas lento a partir de ~13 movimentos. Precisa de data/quinas.bin.
//   subotimo: Two-Phase de Kociemba (#19). Solução curta, mas não
//            necessariamente a menor, em frações de segundo. Não usa data/.

namespace {

std::string formatarSegundos(double segundos) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.4f", segundos);
    return buffer;
}

void imprimirIteracoes(const char* nome, const ResultadoBusca& resultado) {
    std::cerr << nome << ":\n";
    for (std::size_t i = 0; i < resultado.limites.size(); ++i) {
        std::cerr << "  limite=" << resultado.limites[i] << " nos=" << resultado.nosPorIteracao[i]
                  << "\n";
    }
    if (resultado.segundos > 0) {
        std::cerr << "Nos por segundo: " << static_cast<uint64_t>(resultado.nos / resultado.segundos)
                  << "\n";
    }
}

int uso(const char* programa) {
    std::cerr << "Uso: " << programa << " [--debug] [--modo=otimo|subotimo] \"<embaralhamento>\"\n";
    return 1;
}

}  // namespace

int main(int argc, char* argv[]) {
    std::string entrada;
    bool temEntrada = false;
    bool debug = false;
    bool subotimo = false;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--debug") {
            debug = true;
        } else if (arg == "--modo=otimo") {
            subotimo = false;
        } else if (arg == "--modo=subotimo") {
            subotimo = true;
        } else if (arg.rfind("--", 0) == 0) {
            std::cerr << "Erro: opcao invalida \"" << arg << "\".\n";
            return uso(argv[0]);
        } else if (!temEntrada) {
            entrada = arg;
            temEntrada = true;
        } else {
            return uso(argv[0]);
        }
    }
    if (!temEntrada) {
        return uso(argv[0]);
    }

    std::vector<int> movimentos;
    std::string erro;
    if (!parsearSequencia(entrada, movimentos, erro)) {
        std::cerr << "Erro: " << erro << "\n";
        return 1;
    }
    const Cubo cubo = aplicarSequencia(cuboResolvido(), movimentos);

    ResultadoBusca resultado;
    if (subotimo) {
        const double segundosTabelas = prepararTabelasKociemba();
        int tamanhoFase1 = 0;
        resultado = resolverKociemba(cubo, OpcoesKociemba{}, &tamanhoFase1);
        if (debug) {
            std::cerr << "--- depuracao (subotimo: Two-Phase de Kociemba) ---\n";
            imprimirEstado(cubo, std::cerr);
            std::cerr << "Tabelas geradas em " << formatarSegundos(segundosTabelas) << " s\n";
            std::cerr << "Fase 1: " << tamanhoFase1 << " movimentos, fase 2: "
                      << resultado.solucao.size() - tamanhoFase1 << " movimentos\n";
            imprimirIteracoes("Profundidades da fase 1", resultado);
        }
    } else {
        const auto inicioCarga = std::chrono::steady_clock::now();
        const std::string caminhoPdb = caminhoPadraoTabelaQuinas(argv[0]);
        TabelaQuinas pdb;
        if (!pdb.carregar(caminhoPdb, erro)) {
            std::cerr << erro << "\n";
            return CODIGO_ERRO_PDB;
        }
        const double segundosCarga =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - inicioCarga).count();

        resultado = resolverIdaStar(cubo, pdb);
        if (debug) {
            std::cerr << "--- depuracao (otimo: IDA*) ---\n";
            imprimirEstado(cubo, std::cerr);
            std::cerr << "PDB: " << caminhoPdb << " (carregada em " << formatarSegundos(segundosCarga)
                      << " s)\n";
            std::cerr << "Heuristica inicial (quinas): " << static_cast<int>(pdb.distancia(cubo))
                      << "\n";
            imprimirIteracoes("Iteracoes do IDA*", resultado);
        }
    }

    if (!resultado.encontrou) {
        std::cerr << "Erro interno: nenhuma solucao encontrada.\n";
        return 3;
    }

    std::cout << sequenciaParaTexto(resultado.solucao) << "\n"
              << "nos=" << resultado.nos << " tempo=" << formatarSegundos(resultado.segundos)
              << " profundidade=" << resultado.solucao.size() << "\n";
    return 0;
}
