// Gera a pattern database das quinas (data/quinas.bin).
//
// Para cada um dos 88.179.840 estados das quinas, guarda o número mínimo de
// movimentos para resolvê-las (ignorando as arestas). Um byte por estado.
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
// Uso: ./gerar_pdb [caminho_de_saida]   (padrão: ../data/quinas.bin)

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

}  // namespace

int main(int argc, char** argv) {
    const std::string caminho = argc > 1 ? argv[1] : "../data/quinas.bin";

    std::cout << "Gerando pattern database das quinas (" << NUM_ESTADOS_QUINAS
              << " estados, " << NUM_ESTADOS_QUINAS / (1024 * 1024) << " MB)...\n\n";

    const auto inicio = std::chrono::steady_clock::now();

    std::vector<uint8_t> tabela(NUM_ESTADOS_QUINAS, NAO_VISITADO);
    tabela[indiceQuinas(cuboResolvido())] = 0;

    std::vector<uint64_t> estadosPorProfundidade = {1};
    uint64_t totalVisitados = 1;

    std::cout << std::setw(12) << "Profundidade" << std::setw(14) << "Estados"
              << std::setw(12) << "Tempo (s)" << "\n";
    std::cout << std::setw(12) << 0 << std::setw(14) << 1
              << std::setw(12) << std::fixed << std::setprecision(2) << segundosDesde(inicio) << "\n";

    for (uint8_t d = 0;; ++d) {
        const uint8_t proxima = static_cast<uint8_t>(d + 1);
        uint64_t marcados = 0;

        for (uint32_t indice = 0; indice < NUM_ESTADOS_QUINAS; ++indice) {
            if (tabela[indice] != d) {
                continue;
            }
            const EstadoQuinas estado = quinasDoIndice(indice);
            for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
                const uint32_t vizinho = indiceQuinas(aplicarMovimentoQuinas(estado, m));
                if (tabela[vizinho] == NAO_VISITADO) {
                    tabela[vizinho] = proxima;
                    ++marcados;
                }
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

    const double tempoTotal = segundosDesde(inicio);
    std::cout << std::setw(12) << "Total" << std::setw(14) << totalVisitados << "\n\n";
    std::cout << "Tempo total da BFS: " << tempoTotal << " s\n";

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

    const std::filesystem::path saida(caminho);
    if (saida.has_parent_path()) {
        std::error_code erro;
        std::filesystem::create_directories(saida.parent_path(), erro);
    }

    std::ofstream arquivo(saida, std::ios::binary | std::ios::trunc);
    if (!arquivo) {
        std::cerr << "ERRO: nao foi possivel abrir " << caminho << " para escrita.\n";
        return 1;
    }
    arquivo.write(reinterpret_cast<const char*>(tabela.data()),
                  static_cast<std::streamsize>(tabela.size()));
    if (!arquivo) {
        std::cerr << "ERRO: falha ao escrever " << caminho << ".\n";
        return 1;
    }

    std::cout << "Tabela salva em " << caminho << " (" << tabela.size() << " bytes).\n";
    return 0;
}
