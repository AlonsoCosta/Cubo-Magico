// Gera as pattern databases (data/quinas.bin e data/arestas_<g>.bin).
//
// Para cada um dos 88.179.840 estados das quinas, guarda o número mínimo de
// movimentos para resolvê-las (ignorando as arestas). Um byte por estado.
// Com --arestas, faz o mesmo para os 42.577.920 estados de 6 arestas (#10).
//
// BFS "sem fila": a própria tabela controla a busca.
//   1. Tudo começa com NAO_VISITADO (255); o resolvido recebe 0.
//   2. Para d = 0, 1, 2...: percorre a tabela inteira; para cada entrada == d,
//      reconstrói o estado (índice -> estado), aplica os 18 movimentos e marca
//      com d + 1 os vizinhos ainda não visitados.
//   3. Para quando uma profundidade inteira não marca ninguém.
// A ordem de visita é a mesma de uma BFS comum, então cada entrada recebe a
// distância mínima exata.
//
// Uso: ./gerar_pdb [caminho_de_saida]                  (padrão: ../data/quinas.bin)
//      ./gerar_pdb --arestas <grupo> [caminho_de_saida] (padrão: ../data/arestas_<grupo>.bin)

#include "arestas.hpp"
#include "indice.hpp"
#include "movimentos.hpp"
#include "pdb.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace {

constexpr uint8_t NAO_VISITADO = 255;

double segundosDesde(std::chrono::steady_clock::time_point inicio) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - inicio).count();
}

// BFS sem fila, igual para quinas e arestas. `vizinhos(indice, marcar)` deve
// chamar marcar(indiceDoVizinho) para cada um dos 18 vizinhos do estado.
// Devolve quantos estados existem em cada profundidade.
template <typename Vizinhos>
std::vector<uint64_t> bfsSemFila(std::vector<uint8_t>& tabela, uint32_t inicial, Vizinhos vizinhos) {
    const auto inicio = std::chrono::steady_clock::now();
    const uint32_t numEstados = static_cast<uint32_t>(tabela.size());
    tabela[inicial] = 0;

    std::vector<uint64_t> estadosPorProfundidade = {1};
    uint64_t totalVisitados = 1;

    std::cout << std::setw(12) << "Profundidade" << std::setw(14) << "Estados"
              << std::setw(12) << "Tempo (s)" << "\n";
    std::cout << std::setw(12) << 0 << std::setw(14) << 1
              << std::setw(12) << std::fixed << std::setprecision(2) << segundosDesde(inicio) << "\n";

    for (uint8_t d = 0;; ++d) {
        const uint8_t proxima = static_cast<uint8_t>(d + 1);
        uint64_t marcados = 0;
        auto marcar = [&](uint32_t vizinho) {
            if (tabela[vizinho] == NAO_VISITADO) {
                tabela[vizinho] = proxima;
                ++marcados;
            }
        };

        for (uint32_t indice = 0; indice < numEstados; ++indice) {
            if (tabela[indice] == d) {
                vizinhos(indice, marcar);
            }
        }

        if (marcados == 0) {
            break;
        }
        estadosPorProfundidade.push_back(marcados);
        totalVisitados += marcados;
        std::cout << std::setw(12) << static_cast<int>(proxima) << std::setw(14) << marcados
                  << std::setw(12) << segundosDesde(inicio) << std::endl;
    }

    std::cout << std::setw(12) << "Total" << std::setw(14) << totalVisitados << "\n\n";
    std::cout << "Tempo total da BFS: " << segundosDesde(inicio) << " s\n";
    return estadosPorProfundidade;
}

uint64_t soma(const std::vector<uint64_t>& v) {
    uint64_t total = 0;
    for (uint64_t x : v) {
        total += x;
    }
    return total;
}

bool salvar(const std::vector<uint8_t>& tabela, const std::string& caminho) {
    const std::filesystem::path saida(caminho);
    if (saida.has_parent_path()) {
        std::error_code erro;
        std::filesystem::create_directories(saida.parent_path(), erro);
    }

    std::ofstream arquivo(saida, std::ios::binary | std::ios::trunc);
    if (!arquivo) {
        std::cerr << "ERRO: nao foi possivel abrir " << caminho << " para escrita.\n";
        return false;
    }
    arquivo.write(reinterpret_cast<const char*>(tabela.data()),
                  static_cast<std::streamsize>(tabela.size()));
    if (!arquivo) {
        std::cerr << "ERRO: falha ao escrever " << caminho << ".\n";
        return false;
    }

    std::cout << "Tabela salva em " << caminho << " (" << tabela.size() << " bytes).\n";
    return true;
}

int gerarArestas(int grupo, const std::string& caminho) {
    std::cout << "Gerando pattern database das arestas, grupo " << grupo << " (pecas "
              << ARESTAS_POR_GRUPO * grupo << ".." << ARESTAS_POR_GRUPO * grupo + 5 << ", "
              << NUM_ESTADOS_ARESTAS << " estados, " << NUM_ESTADOS_ARESTAS / (1024 * 1024)
              << " MB)...\n\n";

    std::vector<uint8_t> tabela(NUM_ESTADOS_ARESTAS, NAO_VISITADO);
    const std::vector<uint64_t> estadosPorProfundidade =
        bfsSemFila(tabela, indiceArestas(cuboResolvido(), grupo), [](uint32_t indice, auto& marcar) {
            const EstadoArestas estado = arestasDoIndice(indice);
            for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
                marcar(indiceArestas(aplicarMovimentoArestas(estado, m)));
            }
        });

    const uint64_t total = soma(estadosPorProfundidade);
    if (total != NUM_ESTADOS_ARESTAS) {
        std::cerr << "ERRO: " << (NUM_ESTADOS_ARESTAS - total)
                  << " estados ficaram sem distancia (255). Verifique arestasDoIndice.\n";
        return 1;
    }
    return salvar(tabela, caminho) ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--arestas") {
        const int grupo = argc > 2 ? std::stoi(argv[2]) : -1;
        if (grupo < 0 || grupo >= NUM_GRUPOS_ARESTAS) {
            std::cerr << "Uso: " << argv[0] << " --arestas <0|1> [caminho_de_saida]\n";
            return 1;
        }
        const std::string caminho =
            argc > 3 ? argv[3] : "../data/arestas_" + std::to_string(grupo) + ".bin";
        return gerarArestas(grupo, caminho);
    }

    const std::string caminho = argc > 1 ? argv[1] : "../data/quinas.bin";

    std::cout << "Gerando pattern database das quinas (" << NUM_ESTADOS_QUINAS
              << " estados, " << NUM_ESTADOS_QUINAS / (1024 * 1024) << " MB)...\n\n";

    std::vector<uint8_t> tabela(NUM_ESTADOS_QUINAS, NAO_VISITADO);
    const std::vector<uint64_t> estadosPorProfundidade =
        bfsSemFila(tabela, indiceQuinas(cuboResolvido()), [](uint32_t indice, auto& marcar) {
            const EstadoQuinas estado = quinasDoIndice(indice);
            for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
                marcar(indiceQuinas(aplicarMovimentoQuinas(estado, m)));
            }
        });
    const uint64_t totalVisitados = soma(estadosPorProfundidade);

    if (totalVisitados != NUM_ESTADOS_QUINAS) {
        std::cerr << "ERRO: " << (NUM_ESTADOS_QUINAS - totalVisitados)
                  << " estados ficaram sem distancia (255). Verifique a reconstrucao da 8a "
                     "orientacao em quinasDoIndice.\n";
        return 1;
    }

    // Confere a distribuição com a esperada (issue #4).
    bool distribuicaoOk = estadosPorProfundidade.size() == DISTRIBUICAO_ESPERADA_QUINAS.size();
    for (std::size_t d = 0; d < estadosPorProfundidade.size(); ++d) {
        const uint64_t esperado = d < DISTRIBUICAO_ESPERADA_QUINAS.size() ? DISTRIBUICAO_ESPERADA_QUINAS[d] : 0;
        if (estadosPorProfundidade[d] != esperado) {
            distribuicaoOk = false;
            std::cerr << "ERRO: profundidade " << d << " tem " << estadosPorProfundidade[d]
                      << " estados, esperado " << esperado << ".\n";
        }
    }
    if (!distribuicaoOk) {
        std::cerr << "Distribuicao diferente da esperada. Profundidade 1 != 18 indica problema nos "
                     "movimentos (#3) ou indice com colisao. Tabela NAO foi salva.\n";
        return 1;
    }
    std::cout << "Distribuicao confere com a esperada (issue #4).\n";

    return salvar(tabela, caminho) ? 0 : 1;
}
