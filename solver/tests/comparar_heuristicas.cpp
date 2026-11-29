// Comparação das heurísticas da issue #10 (make heuristicas).
//
// Uso: ./comparar_heuristicas [embaralhamentos_por_tamanho]   (padrão: 5)
//
// 1. Valor médio de cada heurística em estados aleatórios: quanto maior,
//    mais perto da distância real e menos nós o IDA* visita.
// 2. Nós visitados e tempo do IDA* com cada heurística, nos mesmos
//    embaralhamentos (semente fixa). Heurísticas fracas só rodam nos tamanhos
//    em que terminam em tempo razoável. As colunas "+soma" são o modo
//    sub-ótimo da #23 (h = quinas + arestas).
// As tabelas saem em Markdown, prontas para o relatório.

#include "arestas.hpp"
#include "cubo.hpp"
#include "heuristica.hpp"
#include "ida_star.hpp"
#include "movimentos.hpp"
#include "pdb.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace {

std::vector<int> embaralhamentoAleatorio(std::mt19937& rng, int k) {
    std::uniform_int_distribution<int> dist(0, NUM_MOVIMENTOS - 1);
    std::vector<int> seq;
    while (static_cast<int>(seq.size()) < k) {
        const int m = dist(rng);
        if (seq.empty() || faceDoMovimento(seq.back()) != faceDoMovimento(m)) {
            seq.push_back(m);
        }
    }
    return seq;
}

// Estado sorteado uniformemente entre todos os estados válidos do cubo.
Cubo estadoAleatorio(std::mt19937& rng) {
    Cubo c = cuboResolvido();
    std::shuffle(c.cp.begin(), c.cp.end(), rng);
    std::shuffle(c.ep.begin(), c.ep.end(), rng);
    std::uniform_int_distribution<int> d3(0, 2);
    std::uniform_int_distribution<int> d2(0, 1);
    int somaCo = 0;
    int somaEo = 0;
    for (int i = 0; i < NUM_QUINAS - 1; ++i) {
        c.co[i] = static_cast<uint8_t>(d3(rng));
        somaCo += c.co[i];
    }
    c.co[NUM_QUINAS - 1] = static_cast<uint8_t>((3 - somaCo % 3) % 3);
    for (int i = 0; i < NUM_ARESTAS - 1; ++i) {
        c.eo[i] = static_cast<uint8_t>(d2(rng));
        somaEo += c.eo[i];
    }
    c.eo[NUM_ARESTAS - 1] = static_cast<uint8_t>(somaEo % 2);
    if (!estadoValido(c)) {
        std::swap(c.ep[0], c.ep[1]);  // corrige a paridade
    }
    return c;
}

std::string formatar(double valor, const char* formato) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), formato, valor);
    return buffer;
}

}  // namespace

int main(int argc, char* argv[]) {
    const int quantos = argc > 1 ? std::stoi(argv[1]) : 5;

    TabelaQuinas quinas;
    std::array<TabelaArestas, NUM_GRUPOS_ARESTAS> arestas;
    std::string erro;
    if (!quinas.carregar(caminhoPadraoTabelaQuinas(argv[0]), erro) ||
        !arestas[0].carregar(caminhoPadraoTabelaArestas(0, argv[0]), erro) ||
        !arestas[1].carregar(caminhoPadraoTabelaArestas(1, argv[0]), erro)) {
        std::cerr << erro << "\n";
        return CODIGO_ERRO_PDB;
    }

    struct Opcao {
        TipoHeuristica tipo;
        int maiorK;  // maior embaralhamento em que essa heurística ainda roda
        ModoBusca modo = ModoBusca::OTIMO;
    };
    const std::vector<Opcao> opcoes = {
        {TipoHeuristica::ZERO, 7},
        {TipoHeuristica::FORA_DO_LUGAR, 8},
        {TipoHeuristica::QUINAS, 12},
        {TipoHeuristica::QUINAS, 12, ModoBusca::SUBOTIMO},
        {TipoHeuristica::QUINAS_E_ARESTAS, 14},
        {TipoHeuristica::QUINAS_E_ARESTAS, 14, ModoBusca::SUBOTIMO},
    };
    auto montar = [&](TipoHeuristica tipo) {
        Heuristica h;
        h.tipo = tipo;
        h.quinas = &quinas;
        h.arestas = {&arestas[0], &arestas[1]};
        return h;
    };

    // 1. Valor médio das heurísticas em estados aleatórios.
    {
        std::mt19937 rng(2026);
        const int amostras = 100000;
        double somaFora = 0, somaQuinas = 0, somaA0 = 0, somaA1 = 0, somaCompleta = 0;
        for (int i = 0; i < amostras; ++i) {
            const Cubo c = estadoAleatorio(rng);
            somaFora += (pecasForaDoLugar(c) + 7) / 8;
            const int q = quinas.distancia(c);
            const int a0 = arestas[0].distancia(indiceArestas(c, 0));
            const int a1 = arestas[1].distancia(indiceArestas(c, 1));
            somaQuinas += q;
            somaA0 += a0;
            somaA1 += a1;
            somaCompleta += std::max({q, a0, a1});
        }
        std::cout << "## Valor medio da heuristica em " << amostras << " estados aleatorios\n\n"
                  << "(a distancia real media de um estado aleatorio e ~17.7)\n\n"
                  << "| heuristica | h medio |\n|---|---|\n"
                  << "| zero | 0.00 |\n"
                  << "| fora do lugar / 8 | " << formatar(somaFora / amostras, "%.2f") << " |\n"
                  << "| quinas | " << formatar(somaQuinas / amostras, "%.2f") << " |\n"
                  << "| arestas grupo 0 | " << formatar(somaA0 / amostras, "%.2f") << " |\n"
                  << "| arestas grupo 1 | " << formatar(somaA1 / amostras, "%.2f") << " |\n"
                  << "| max(quinas, arestas 0, arestas 1) | "
                  << formatar(somaCompleta / amostras, "%.2f") << " |\n\n";
    }

    // 2. Nós e tempo, nos mesmos embaralhamentos.
    std::cout << "## Nos visitados (soma de " << quantos << " embaralhamentos por tamanho)\n\n"
              << "| k | solucao media (otima) |";
    for (const Opcao& o : opcoes) {
        std::cout << " " << nomeHeuristica(o.tipo)
                  << (o.modo == ModoBusca::SUBOTIMO ? "+soma" : "") << ": nos | tempo (s) |";
    }
    std::cout << "\n|---|---|";
    for (std::size_t i = 0; i < opcoes.size(); ++i) {
        std::cout << "---|---|";
    }
    std::cout << "\n";

    for (int k = 4; k <= 14; ++k) {
        std::mt19937 rng(1000 + k);
        std::vector<Cubo> cubos;
        for (int i = 0; i < quantos; ++i) {
            cubos.push_back(aplicarSequencia(cuboResolvido(), embaralhamentoAleatorio(rng, k)));
        }

        std::string linha;
        double somaSolucao = -1;
        for (const Opcao& o : opcoes) {
            if (k > o.maiorK) {
                linha += " - | - |";
                continue;
            }
            const Heuristica h = montar(o.tipo);
            OpcoesBusca busca;
            busca.modo = o.modo;
            uint64_t nos = 0;
            double segundos = 0;
            double solucoes = 0;
            for (const Cubo& c : cubos) {
                const ResultadoBusca r = resolverIdaStar(c, h, busca);
                if (!r.encontrou || !aplicarSequencia(c, r.solucao).estaResolvido()) {
                    std::cerr << "ERRO: solucao invalida\n";
                    return 1;
                }
                nos += r.nos;
                segundos += r.segundos;
                solucoes += static_cast<double>(r.solucao.size());
            }
            // O modo sub-ótimo pode dar soluções maiores: fica fora da conferência.
            if (o.modo == ModoBusca::SUBOTIMO) {
                linha += " " + std::to_string(nos) + " | " + formatar(segundos, "%.3f") + " |";
                continue;
            }
            if (somaSolucao < 0) {
                somaSolucao = solucoes;
            } else if (solucoes != somaSolucao) {
                std::cerr << "ERRO: heuristicas deram solucoes de tamanhos diferentes\n";
                return 1;
            }
            linha += " " + std::to_string(nos) + " | " + formatar(segundos, "%.3f") + " |";
        }
        std::cout << "| " << k << " | " << formatar(somaSolucao / quantos, "%.1f") << " |" << linha
                  << std::endl;
    }
    return 0;
}
