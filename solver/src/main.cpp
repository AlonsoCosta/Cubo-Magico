#include "cubo.hpp"
#include "heuristica.hpp"
#include "ida_star.hpp"
#include "movimentos.hpp"
#include "pdb.hpp"

#include <array>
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
// Uso: ./solver [--debug] [--modo=M] [--heuristica=H] "<embaralhamento>"
//   IDA* (#5). Precisa de data/quinas.bin.
//
// Modo (#23), ver ida_star.hpp:
//   subotimo  (padrão) h = quinas + arestas. A solução pode não ser a menor
//             (e, medido, não é mais rápido: ver ida_star.hpp).
//   otimo     h = heurística escolhida abaixo: menor solução possível.
//   Com --heuristica=fora ou zero não há quinas e arestas para somar: sem
//   --modo, a busca é ótima; --modo=subotimo junto com elas é erro.
//
// Heurística (#10):
//   (padrão)  completa se data/arestas_0.bin e arestas_1.bin existirem,
//             senão quinas (assim o solver funciona mesmo sem make pdb-arestas)
//   completa  max(quinas, arestas 0, arestas 1); erro se faltar alguma tabela
//   quinas    só a tabela das quinas
//   fora      ceil(peças fora do lugar / 8)
//   zero      h = 0 (busca cega)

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
    std::cerr << "Uso: " << programa
              << " [--debug] [--modo=subotimo|otimo] [--heuristica=completa|quinas|fora|zero]"
                 " \"<embaralhamento>\"\n";
    return 1;
}

bool lerHeuristica(const std::string& nome, TipoHeuristica& tipo) {
    for (TipoHeuristica t : {TipoHeuristica::ZERO, TipoHeuristica::FORA_DO_LUGAR,
                             TipoHeuristica::QUINAS, TipoHeuristica::QUINAS_E_ARESTAS}) {
        if (nome == nomeHeuristica(t)) {
            tipo = t;
            return true;
        }
    }
    return false;
}

bool lerModo(const std::string& nome, ModoBusca& modo) {
    for (ModoBusca m : {ModoBusca::OTIMO, ModoBusca::SUBOTIMO}) {
        if (nome == nomeModo(m)) {
            modo = m;
            return true;
        }
    }
    return false;
}

}  // namespace

int main(int argc, char* argv[]) {
    std::string entrada;
    bool temEntrada = false;
    bool debug = false;
    bool heuristicaEscolhida = false;
    TipoHeuristica tipoHeuristica = TipoHeuristica::QUINAS_E_ARESTAS;
    bool modoEscolhido = false;
    OpcoesBusca opcoes;
    opcoes.modo = ModoBusca::SUBOTIMO;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--debug") {
            debug = true;
        } else if (arg.rfind("--heuristica=", 0) == 0) {
            if (!lerHeuristica(arg.substr(13), tipoHeuristica)) {
                std::cerr << "Erro: heuristica invalida \"" << arg.substr(13) << "\".\n";
                return uso(argv[0]);
            }
            heuristicaEscolhida = true;
        } else if (arg.rfind("--modo=", 0) == 0) {
            if (!lerModo(arg.substr(7), opcoes.modo)) {
                std::cerr << "Erro: modo invalido \"" << arg.substr(7) << "\".\n";
                return uso(argv[0]);
            }
            modoEscolhido = true;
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

    const bool usaQuinas = tipoHeuristica == TipoHeuristica::QUINAS ||
                           tipoHeuristica == TipoHeuristica::QUINAS_E_ARESTAS;
    if (!usaQuinas && opcoes.modo == ModoBusca::SUBOTIMO) {
        if (modoEscolhido) {
            std::cerr << "Erro: o modo subotimo precisa da heuristica quinas ou completa.\n";
            return uso(argv[0]);
        }
        opcoes.modo = ModoBusca::OTIMO;
    }

    std::vector<int> movimentos;
    std::string erro;
    if (!parsearSequencia(entrada, movimentos, erro)) {
        std::cerr << "Erro: " << erro << "\n";
        return 1;
    }
    const Cubo cubo = aplicarSequencia(cuboResolvido(), movimentos);

    // Carrega só as tabelas que a heurística usa. A das quinas é exigida
    // (CONTRATO.md, código 2) por quinas e completa; as de arestas, só
    // quando a heurística completa foi pedida explicitamente.
    const auto inicioCarga = std::chrono::steady_clock::now();
    TabelaQuinas quinas;
    std::array<TabelaArestas, NUM_GRUPOS_ARESTAS> arestas;
    if (usaQuinas && !quinas.carregar(caminhoPadraoTabelaQuinas(argv[0]), erro)) {
        std::cerr << erro << "\n";
        return CODIGO_ERRO_PDB;
    }
    std::string avisoArestas;
    if (tipoHeuristica == TipoHeuristica::QUINAS_E_ARESTAS) {
        for (int g = 0; g < NUM_GRUPOS_ARESTAS; ++g) {
            if (!arestas[g].carregar(caminhoPadraoTabelaArestas(g, argv[0]), erro)) {
                if (heuristicaEscolhida) {
                    std::cerr << erro << "\n";
                    return CODIGO_ERRO_PDB;
                }
                avisoArestas = erro;
                tipoHeuristica = TipoHeuristica::QUINAS;
                break;
            }
        }
    }
    const double segundosCarga =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - inicioCarga).count();

    Heuristica heuristica;
    heuristica.tipo = tipoHeuristica;
    heuristica.quinas = &quinas;
    heuristica.arestas = {&arestas[0], &arestas[1]};

    const ResultadoBusca resultado = resolverIdaStar(cubo, heuristica, opcoes);
    if (debug) {
        std::cerr << "--- depuracao (IDA*) ---\n";
        imprimirEstado(cubo, std::cerr);
        std::cerr << "Modo: " << nomeModo(opcoes.modo) << "\n";
        std::cerr << "Heuristica: " << nomeHeuristica(tipoHeuristica) << " (tabelas carregadas em "
                  << formatarSegundos(segundosCarga) << " s)\n";
        if (!avisoArestas.empty()) {
            std::cerr << "Sem as tabelas de arestas, usando so as quinas. " << avisoArestas << "\n";
        }
        if (opcoes.modo == ModoBusca::SUBOTIMO) {
            const int hq = heuristica.distanciaQuinas(cubo);
            const int ha = heuristica.distanciaArestas(cubo);
            std::cerr << "Heuristica inicial: " << hq + ha << " (quinas " << hq << " + arestas "
                      << ha << ")\n";
        } else {
            std::cerr << "Heuristica inicial: " << heuristica(cubo) << "\n";
        }
        imprimirIteracoes("Iteracoes do IDA*", resultado);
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
