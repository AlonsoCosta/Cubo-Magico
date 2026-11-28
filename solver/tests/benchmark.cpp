// Medições da issue #5 para o relatório (make benchmark).
//
// Uso: ./benchmark [embaralhamentos_por_grupo]   (padrão: 5)
//
// Todos os grupos usam embaralhamentos fixos (semente 2026), então os números
// são comparáveis entre execuções e entre máquinas. As tabelas saem em
// Markdown, prontas para colar na issue.

#include "cubo.hpp"
#include "ida_star.hpp"
#include "movimentos.hpp"
#include "pdb.hpp"

#include <algorithm>
#include <cstdio>
#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace {

// Quantas sequências de exatamente n movimentos sobrevivem à poda.
// Programação dinâmica: porSufixo[m] = quantas sequências válidas terminam em m.
// (Enumerar uma a uma seria exponencial: ~13^n chamadas.)
uint64_t contarSequencias(int n) {
    std::vector<uint64_t> porSufixo(NUM_MOVIMENTOS, 1);
    for (int passo = 1; passo < n; ++passo) {
        std::vector<uint64_t> proximo(NUM_MOVIMENTOS, 0);
        for (int a = 0; a < NUM_MOVIMENTOS; ++a) {
            for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
                if (movimentoPermitido(a, m)) {
                    proximo[m] += porSufixo[a];
                }
            }
        }
        porSufixo = proximo;
    }
    uint64_t total = 0;
    for (uint64_t c : porSufixo) {
        total += c;
    }
    return total;
}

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

struct Variante {
    const char* nome;
    OpcoesBusca opcoes;
};

struct Total {
    uint64_t nos = 0;
    double segundos = 0.0;
    double maiorSegundos = 0.0;  // o embaralhamento mais lento do grupo
};

void imprimirRamificacao() {
    std::cout << "## Fator de ramificacao com a poda\n\n"
              << "| n | sequencias sem poda (18^n) | sequencias com poda | razao n/(n-1) |\n"
              << "|---|---|---|---|\n";
    uint64_t semPoda = 1;
    uint64_t anterior = 1;
    for (int n = 1; n <= 10; ++n) {
        semPoda *= NUM_MOVIMENTOS;
        const uint64_t comPoda = contarSequencias(n);
        char razao[16];
        std::snprintf(razao, sizeof(razao), "%.3f", static_cast<double>(comPoda) / anterior);
        std::cout << "| " << n << " | " << semPoda << " | " << comPoda << " | " << razao << " |\n";
        anterior = comPoda;
    }
    std::cout << "\n";
}

void compararVariantes(const TabelaQuinas& tabela, int k, int quantos,
                       const std::vector<Variante>& variantes) {
    std::mt19937 rng(2026 + k);
    std::vector<Cubo> cubos;
    for (int i = 0; i < quantos; ++i) {
        cubos.push_back(aplicarSequencia(cuboResolvido(), embaralhamentoAleatorio(rng, k)));
    }

    std::cout << "## " << quantos << " embaralhamentos de " << k << " movimentos\n\n"
              << "| variante | nos (total) | tempo total (s) | pior caso (s) | nos/s | tamanhos das solucoes |\n"
              << "|---|---|---|---|---|---|\n";
    for (const Variante& v : variantes) {
        Total total;
        std::string tamanhos;
        for (const Cubo& cubo : cubos) {
            const ResultadoBusca r = resolverIdaStar(cubo, tabela, v.opcoes);
            if (!r.encontrou || !aplicarSequencia(cubo, r.solucao).estaResolvido()) {
                std::cerr << "ERRO: solucao invalida\n";
            }
            total.nos += r.nos;
            total.segundos += r.segundos;
            total.maiorSegundos = std::max(total.maiorSegundos, r.segundos);
            tamanhos += (tamanhos.empty() ? "" : " ") + std::to_string(r.solucao.size());
        }
        char tempo[32];
        std::snprintf(tempo, sizeof(tempo), "%.3f", total.segundos);
        char pior[32];
        std::snprintf(pior, sizeof(pior), "%.3f", total.maiorSegundos);
        const uint64_t nosPorSegundo =
            total.segundos > 0 ? static_cast<uint64_t>(total.nos / total.segundos) : 0;
        std::cout << "| " << v.nome << " | " << total.nos << " | " << tempo << " | " << pior << " | "
                  << nosPorSegundo << " | " << tamanhos << " |\n";
        std::cout.flush();
    }
    std::cout << "\n";
}

}  // namespace

int main(int argc, char* argv[]) {
    const int quantos = argc > 1 ? std::stoi(argv[1]) : 5;

    TabelaQuinas tabela;
    std::string erro;
    if (!tabela.carregar(caminhoPadraoTabelaQuinas(argv[0]), erro)) {
        std::cerr << erro << "\n";
        return CODIGO_ERRO_PDB;
    }

    OpcoesBusca semPoda;
    semPoda.podarRedundantes = false;
    OpcoesBusca comPoda;
    OpcoesBusca comPodaDesfazendo;
    comPodaDesfazendo.copiarEstado = false;
    OpcoesBusca semPodaDesfazendo;
    semPodaDesfazendo.podarRedundantes = false;
    semPodaDesfazendo.copiarEstado = false;

    const std::vector<Variante> todas = {
        {"sem poda, copiando", semPoda},
        {"sem poda, desfazendo", semPodaDesfazendo},
        {"com poda, copiando", comPoda},
        {"com poda, desfazendo", comPodaDesfazendo},
    };
    const std::vector<Variante> soComPoda = {
        {"com poda, copiando", comPoda},
        {"com poda, desfazendo", comPodaDesfazendo},
    };

    imprimirRamificacao();
    compararVariantes(tabela, 8, quantos, todas);
    compararVariantes(tabela, 10, quantos, todas);
    compararVariantes(tabela, 12, quantos, soComPoda);
    return 0;
}
