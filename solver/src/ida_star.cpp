#include "ida_star.hpp"

#include "movimentos.hpp"

#include <algorithm>
#include <array>
#include <chrono>

// ---------------------------------------------------------------------------
// Do A* ao IDA*
//
// O A* sempre expande o estado aberto com menor f = g + h. Funciona, mas
// guarda todos os estados abertos na memória, e no cubo isso são bilhões.
//
// O IDA* faz o mesmo raciocínio com uma DFS, que só guarda o caminho atual:
//
//   1. limite = h(estado inicial)
//   2. DFS que não passa de nenhum estado com f > limite. Ao voltar, ela diz
//      "achei" ou "o menor f que passou do limite".
//   3. Se não achou, limite = esse menor f, e repete.
//
// Cada iteração repete o trabalho das anteriores, mas como a árvore cresce
// ~13 vezes por nível, a última iteração domina o custo total.
//
// Por que a primeira solução encontrada é a menor?
//
//   Seja C* o tamanho da solução ótima. Para todo estado no caminho ótimo,
//   g é o que já andamos e C* - g é o que falta de verdade; como h nunca
//   exagera, h <= C* - g, ou seja, f = g + h <= C*.
//
//   (a) A busca nunca aceita solução maior que o limite: o teste f > limite
//       vem antes do teste "resolvido", e num estado resolvido f = g.
//   (b) O limite nunca passa de C*. Começa em h(inicial) <= C*. Se uma
//       iteração com limite < C* termina sem achar, algum estado do caminho
//       ótimo foi cortado (senão o caminho teria sido achado); esse estado
//       tem f <= C*, então o novo limite (o MENOR f cortado) também é <= C*.
//   (c) Quando limite = C*, todos os estados do caminho ótimo têm f <= limite
//       e nenhum é cortado: a solução é encontrada nesta iteração.
//
//   Pela (a), a primeira solução aceita tem tamanho <= limite; pela (b),
//   limite <= C*. Logo ela tem exatamente C* movimentos: é ótima.
//   (A poda de movimentos redundantes não atrapalha: ela só remove sequências
//   que têm uma equivalente de mesmo tamanho ou menor que continua na busca.)
//
// E no modo sub-ótimo (#23)?
//
//   h = quinas + arestas pode passar da distância real, então (b) falha: o
//   limite pode pular C* e a primeira solução aceita pode ter até `limite`
//   movimentos. O resto continua valendo: (a) garante que ela tem no máximo
//   `limite` movimentos e a busca é a mesma DFS com f = g + h. Como h vale 0
//   no resolvido, o teste de resolvido continua correto.
//
//   Exemplo: depois de "R", h = 1 + 1 = 2 e o limite começa em 2. O filho
//   "R'" tem g = 1 e está resolvido (f = 1 <= 2): aceito na 1ª iteração. Uma
//   solução de 2 movimentos para "R" precisaria de dois giros da face R
//   seguidos, que a poda corta; então a resposta é sempre o inverso.
// ---------------------------------------------------------------------------

namespace {

constexpr int ENCONTROU = -1;   // valor de retorno da DFS quando acha a solução
constexpr int INFINITO = 1000;  // maior que qualquer f possível

// Tudo que a DFS precisa fica aqui e é criado uma vez, antes da recursão.
// Dentro da recursão não há new, std::vector crescendo nem std::string: só
// variáveis locais na pilha e escrita neste array de tamanho fixo.
struct BuscaIdaStar {
    const Heuristica& heuristica;
    OpcoesBusca opcoes;
    bool somar;  // modo sub-ótimo: h = quinas + arestas
    int limite = 0;
    uint64_t nos = 0;
    int tamanhoSolucao = 0;

    // caminho[g] = movimento feito na profundidade g. Como só descemos de um
    // estado com g <= limite <= LIMITE_MAXIMO, g vai de 0 a LIMITE_MAXIMO.
    std::array<uint8_t, LIMITE_MAXIMO + 1> caminho{};

    BuscaIdaStar(const Heuristica& h, const OpcoesBusca& o)
        : heuristica(h),
          opcoes(o),
          somar(o.modo == ModoBusca::SUBOTIMO && h.separaQuinasEArestas()) {}

    int avaliar(const Cubo& cubo) const {
        if (somar) {
            return heuristica.distanciaQuinas(cubo) + heuristica.distanciaArestas(cubo);
        }
        return heuristica(cubo);
    }

    // Devolve ENCONTROU ou o menor f > limite visto abaixo deste estado.
    int dfs(Cubo& cubo, int g, int anterior) {
        ++nos;

        const int h = avaliar(cubo);
        const int f = g + h;

        // 1º) Corte pelo limite. Vem ANTES do teste de resolvido por dois
        // motivos:
        //  - a garantia de otimalidade passa a valer para qualquer heurística
        //    admissível: nunca aceitamos solução maior que o limite. (Com a
        //    tabela das quinas a ordem inversa também acertaria, porque todo
        //    giro mexe em quinas e um estado a 1 movimento do resolvido sempre
        //    tem h >= 1; mas isso é sorte desta heurística, não do algoritmo.
        //    Com h = 0, por exemplo, a ordem inversa aceitaria soluções longas.)
        //  - a maioria dos nós são folhas cortadas aqui, que assim nem chegam
        //    a comparar as peças.
        if (f > limite) {
            return f;
        }

        // 2º) Resolvido? Toda heurística admissível (e a soma do modo
        // sub-ótimo) vale 0 no resolvido, então
        // h == 0 é necessário (mas não suficiente: com a tabela das quinas,
        // h == 0 só diz que as quinas estão no lugar). O h == 0 na frente evita
        // chamar estaResolvido() em quase todos os nós.
        if (h == 0 && cubo.estaResolvido()) {
            tamanhoSolucao = g;
            return ENCONTROU;
        }

        // 3º) Expande os filhos.
        int menorExcedente = INFINITO;
        for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
            if (opcoes.podarRedundantes && !movimentoPermitido(anterior, m)) {
                continue;
            }
            caminho[g] = static_cast<uint8_t>(m);

            int resultado;
            if (opcoes.copiarEstado) {
                // Cópia: o filho é um Cubo novo (40 bytes na pilha); o pai
                // fica intacto e não há nada para desfazer.
                Cubo filho = aplicarMovimento(cubo, m);
                resultado = dfs(filho, g + 1, m);
            } else {
                // Aplicar e desfazer: um único Cubo para a busca inteira.
                // Custa dois giros por filho (ida e volta) em vez de um.
                aplicarMovimentoEm(cubo, m);
                resultado = dfs(cubo, g + 1, m);
                if (resultado != ENCONTROU) {
                    aplicarMovimentoEm(cubo, movimentoInverso(m));
                }
            }

            if (resultado == ENCONTROU) {
                return ENCONTROU;
            }
            menorExcedente = std::min(menorExcedente, resultado);
        }
        return menorExcedente;
    }
};

// Força bruta: mesma ideia de aprofundamento iterativo, mas sem h. Só aceita
// "resolvido" exatamente na profundidade `limite`; profundidades menores já
// foram testadas nas iterações anteriores.
struct BuscaForcaBruta {
    int limite = 0;
    uint64_t nos = 0;
    std::array<uint8_t, PROFUNDIDADE_MAXIMA + 1> caminho{};

    bool dfs(const Cubo& cubo, int g) {
        ++nos;
        if (g == limite) {
            return cubo.estaResolvido();
        }
        for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
            caminho[g] = static_cast<uint8_t>(m);
            if (dfs(aplicarMovimento(cubo, m), g + 1)) {
                return true;
            }
        }
        return false;
    }
};

double segundosDesde(std::chrono::steady_clock::time_point inicio) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - inicio).count();
}

}  // namespace

// ---------------------------------------------------------------------------
// Poda de movimentos redundantes
//
// Faces: 0=U 1=R 2=F 3=D 4=L 5=B, então a face oposta de f é f+3 (ou f-3).
//
//  - Mesma face duas vezes seguidas nunca é ótimo: R R' se desfaz e R R = R2,
//    que já é um movimento só.
//  - Faces opostas comutam: R L dá o mesmo cubo que L R. Testar as duas ordens
//    é trabalho dobrado, então fixamos uma: U, R, F podem vir antes de D, L, B,
//    mas nunca logo depois (permitimos "R L", proibimos "L R").
//
// Resultado: depois de U/R/F sobram 15 filhos; depois de D/L/B, 12. O fator
// de ramificação médio cai de 18 para ~13,35, e como a árvore cresce
// exponencialmente, a diferença em 12 níveis é de (18/13,35)^12 ≈ 36 vezes.
// ---------------------------------------------------------------------------
bool movimentoPermitido(int anterior, int movimento) {
    if (anterior < 0) {
        return true;
    }
    const int faceAnterior = anterior / 3;
    const int face = movimento / 3;
    if (face == faceAnterior) {
        return false;
    }
    if (faceAnterior == face + 3) {
        return false;
    }
    return true;
}

ResultadoBusca resolverIdaStar(const Cubo& cubo, const TabelaQuinas& tabela,
                               const OpcoesBusca& opcoes) {
    Heuristica heuristica;
    heuristica.tipo = TipoHeuristica::QUINAS;
    heuristica.quinas = &tabela;
    return resolverIdaStar(cubo, heuristica, opcoes);
}

ResultadoBusca resolverIdaStar(const Cubo& cubo, const Heuristica& heuristica,
                               const OpcoesBusca& opcoes) {
    const auto inicio = std::chrono::steady_clock::now();

    ResultadoBusca resultado;
    BuscaIdaStar busca(heuristica, opcoes);
    Cubo atual = cubo;  // no modo "desfazer", a DFS altera e restaura este cubo

    busca.limite = busca.avaliar(atual);
    while (busca.limite <= LIMITE_MAXIMO) {
        const uint64_t nosAntes = busca.nos;
        const int retorno = busca.dfs(atual, 0, -1);

        resultado.limites.push_back(busca.limite);
        resultado.nosPorIteracao.push_back(busca.nos - nosAntes);

        if (retorno == ENCONTROU) {
            resultado.encontrou = true;
            resultado.solucao.assign(busca.caminho.begin(),
                                     busca.caminho.begin() + busca.tamanhoSolucao);
            break;
        }
        busca.limite = retorno;
    }

    resultado.nos = busca.nos;
    resultado.segundos = segundosDesde(inicio);
    return resultado;
}

ResultadoBusca resolverForcaBruta(const Cubo& cubo, int profundidadeMaxima) {
    const auto inicio = std::chrono::steady_clock::now();

    ResultadoBusca resultado;
    BuscaForcaBruta busca;
    profundidadeMaxima = std::min(profundidadeMaxima, PROFUNDIDADE_MAXIMA);

    for (busca.limite = 0; busca.limite <= profundidadeMaxima; ++busca.limite) {
        const uint64_t nosAntes = busca.nos;
        const bool achou = busca.dfs(cubo, 0);

        resultado.limites.push_back(busca.limite);
        resultado.nosPorIteracao.push_back(busca.nos - nosAntes);

        if (achou) {
            resultado.encontrou = true;
            resultado.solucao.assign(busca.caminho.begin(), busca.caminho.begin() + busca.limite);
            break;
        }
    }

    resultado.nos = busca.nos;
    resultado.segundos = segundosDesde(inicio);
    return resultado;
}
