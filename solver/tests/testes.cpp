#include "arestas.hpp"
#include "cubo.hpp"
#include "heuristica.hpp"
#include "ida_star.hpp"
#include "indice.hpp"
#include "movimentos.hpp"
#include "pdb.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace {

int totalTestes = 0;
int totalFalhas = 0;

void verificar(bool condicao, const std::string& nome) {
    ++totalTestes;
    if (condicao) {
        std::cout << "[OK]    " << nome << "\n";
    } else {
        ++totalFalhas;
        std::cerr << "[FALHA] " << nome << "\n";
    }
}

void testarEstadoBasico() {
    const Cubo resolvido = cuboResolvido();
    verificar(resolvido.estaResolvido(), "Cubo resolvido -> estaResolvido() e verdadeiro");
    verificar(estadoValido(resolvido), "Cubo resolvido -> estadoValido() e verdadeiro");

    Cubo quinasTrocadas = resolvido;
    std::swap(quinasTrocadas.cp[0], quinasTrocadas.cp[1]);
    verificar(!quinasTrocadas.estaResolvido(), "Trocar duas quinas -> estaResolvido() e falso");
    verificar(!estadoValido(quinasTrocadas), "Trocar apenas duas quinas -> paridade invalida");

    Cubo quinaTorcida = resolvido;
    quinaTorcida.co[0] = 1;
    verificar(!quinaTorcida.estaResolvido(), "Torcer uma quina -> estaResolvido() e falso");
    verificar(!estadoValido(quinaTorcida), "Torcer apenas uma quina -> soma de orientacoes invalida");

    Cubo arestaVirada = resolvido;
    arestaVirada.eo[0] = 1;
    verificar(!arestaVirada.estaResolvido(), "Virar uma aresta -> estaResolvido() e falso");
    verificar(!estadoValido(arestaVirada), "Virar apenas uma aresta -> soma de orientacoes invalida");
}

void testarOrdemFaces() {
    const Cubo inicial = cuboResolvido();
    for (int face = 0; face < NUM_FACES; ++face) {
        const int movCw = face * 3 + 0;
        const int mov2 = face * 3 + 1;
        const int movCcw = face * 3 + 2;
        const std::string nome = movimentoParaTexto(movCw);

        Cubo c = inicial;
        bool resolveuAntes = false;
        for (int k = 1; k <= 4; ++k) {
            aplicarMovimentoEm(c, movCw);
            if (k < 4 && c.estaResolvido()) {
                resolveuAntes = true;
            }
        }
        verificar(c.estaResolvido() && !resolveuAntes,
                  "Face " + nome + " girada 4 vezes volta ao resolvido (e nao antes)");

        Cubo c2 = aplicarMovimento(aplicarMovimento(inicial, mov2), mov2);
        verificar(c2.estaResolvido() && !aplicarMovimento(inicial, mov2).estaResolvido(),
                  "Face " + nome + "2 aplicada 2 vezes volta ao resolvido");

        Cubo ccw = inicial;
        for (int k = 0; k < 4; ++k) {
            aplicarMovimentoEm(ccw, movCcw);
        }
        verificar(ccw.estaResolvido(),
                  "Face " + nome + "' girada 4 vezes volta ao resolvido");
    }
}

void testarInversos() {
    const Cubo inicial = cuboResolvido();
    for (int face = 0; face < NUM_FACES; ++face) {
        const int movCw = face * 3 + 0;
        const int mov2 = face * 3 + 1;
        const int movCcw = face * 3 + 2;
        const std::string nome = movimentoParaTexto(movCw);

        verificar(movimentoInverso(movCw) == movCcw &&
                      movimentoInverso(movCcw) == movCw &&
                      movimentoInverso(mov2) == mov2,
                  "movimentoInverso consistente para face " + nome);

        const Cubo idaVolta = aplicarMovimento(aplicarMovimento(inicial, movCw), movCcw);
        const Cubo voltaIda = aplicarMovimento(aplicarMovimento(inicial, movCcw), movCw);
        verificar(idaVolta.estaResolvido() && voltaIda.estaResolvido(),
                  nome + " seguido de " + nome + "' (e vice-versa) volta ao resolvido");
    }
}

void testarSequenciasConhecidas() {
    std::vector<int> seq;
    std::string erro;

    // Sexy move: (R U R' U')^6 = identidade
    verificar(parsearSequencia("R U R' U'", seq, erro), "Parsear sequencia \"R U R' U'\"");
    Cubo c = cuboResolvido();
    bool resolveuAntes = false;
    for (int k = 1; k <= 6; ++k) {
        c = aplicarSequencia(c, seq);
        if (k < 6 && c.estaResolvido()) {
            resolveuAntes = true;
        }
    }
    verificar(c.estaResolvido() && !resolveuAntes,
              "(R U R' U') repetido 6 vezes volta ao resolvido");

    // Ordem 105 para pares de faces adjacentes (valida todas as 6 faces e orientacoes)
    const std::vector<std::string> paresAdjacentes = {
        "R U", "F R", "L D", "B L", "U B", "D F"
    };
    for (const std::string& par : paresAdjacentes) {
        verificar(parsearSequencia(par, seq, erro), "Parsear sequencia \"" + par + "\"");
        Cubo estado = cuboResolvido();
        bool antesDe105 = false;
        for (int k = 1; k <= 105; ++k) {
            estado = aplicarSequencia(estado, seq);
            if (k < 105 && estado.estaResolvido()) {
                antesDe105 = true;
            }
        }
        verificar(estado.estaResolvido() && !antesDe105,
                  "(" + par + ") repetido 105 vezes volta ao resolvido");
    }
}

void testarMilMovimentosAleatorios() {
    std::mt19937 rng(42);
    std::uniform_int_distribution<int> dist(0, NUM_MOVIMENTOS - 1);

    Cubo c = cuboResolvido();
    std::vector<int> historico;
    historico.reserve(1000);

    bool todosValidos = true;
    for (int i = 0; i < 1000; ++i) {
        const int mov = dist(rng);
        aplicarMovimentoEm(c, mov);
        historico.push_back(mov);
        if (!estadoValido(c)) {
            todosValidos = false;
            break;
        }
    }
    verificar(todosValidos,
              "Apos 1000 movimentos aleatorios, somas de orientacao, permutacoes e paridade permanecem validas");

    for (auto it = historico.rbegin(); it != historico.rend(); ++it) {
        aplicarMovimentoEm(c, movimentoInverso(*it));
    }
    verificar(c.estaResolvido(),
              "Desfazer os 1000 movimentos aleatorios na ordem inversa volta ao resolvido");
}

void testarNotacao() {
    bool roundtripOk = true;
    for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
        const std::string texto = movimentoParaTexto(m);
        if (textoParaMovimento(texto) != m) {
            roundtripOk = false;
        }
    }
    verificar(roundtripOk, "Conversao numero <-> texto consistente para todos os 18 movimentos");

    std::vector<int> seq;
    std::string erro;

    verificar(parsearSequencia("", seq, erro) && seq.empty(),
              "Sequencia vazia e valida (0 movimentos)");

    verificar(parsearSequencia("R R'", seq, erro) &&
                  aplicarSequencia(cuboResolvido(), seq).estaResolvido(),
              "\"R R'\" aplicado ao resolvido permanece resolvido");

    verificar(parsearSequencia("R U F' L2 D' B2", seq, erro) &&
                  sequenciaParaTexto(seq) == "R U F' L2 D' B2",
              "Parsear e formatar \"R U F' L2 D' B2\" preserva a sequencia");

    const std::vector<std::string> invalidas = {"Q3", "r", "R3", "U''", "R Q3 U"};
    for (const std::string& inv : invalidas) {
        verificar(!parsearSequencia(inv, seq, erro) && !erro.empty(),
                  "Rejeita entrada invalida \"" + inv + "\"");
    }
}

bool quinasValidas(const EstadoQuinas& q) {
    std::array<bool, NUM_QUINAS> vista{};
    int soma = 0;
    for (int i = 0; i < NUM_QUINAS; ++i) {
        if (q.cp[i] >= NUM_QUINAS || vista[q.cp[i]] || q.co[i] >= 3) {
            return false;
        }
        vista[q.cp[i]] = true;
        soma += q.co[i];
    }
    return soma % 3 == 0;
}

void testarIndice() {
    // Resolvido sempre tem o mesmo índice (0), inclusive depois de voltar a ele.
    const Cubo resolvido = cuboResolvido();
    verificar(indiceQuinas(resolvido) == 0, "Indice do cubo resolvido e 0");
    std::vector<int> seq;
    std::string erro;
    parsearSequencia("R U R' U' U R U' R'", seq, erro);
    verificar(indiceQuinas(aplicarSequencia(resolvido, seq)) == indiceQuinas(resolvido),
              "Voltar ao resolvido devolve o mesmo indice");
    verificar(quinasDoIndice(0) == quinasDoCubo(resolvido),
              "quinasDoIndice(0) e o estado resolvido das quinas");

    // Extremos dos intervalos.
    verificar(indicePermutacao({7, 6, 5, 4, 3, 2, 1, 0}) == NUM_PERMUTACOES_QUINAS - 1,
              "Permutacao invertida tem o maior indice (40319)");
    verificar(indiceQuinas(quinasDoIndice(NUM_ESTADOS_QUINAS - 1)) == NUM_ESTADOS_QUINAS - 1,
              "Ultimo indice (88179839) faz ida e volta");

    // Os 18 vizinhos do resolvido têm 18 índices distintos e diferentes de 0.
    std::vector<uint32_t> vizinhos;
    for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
        vizinhos.push_back(indiceQuinas(aplicarMovimento(resolvido, m)));
    }
    std::sort(vizinhos.begin(), vizinhos.end());
    const bool distintos = std::adjacent_find(vizinhos.begin(), vizinhos.end()) == vizinhos.end();
    verificar(distintos && vizinhos.front() != 0,
              "Os 18 vizinhos do resolvido tem 18 indices distintos (e != 0)");

    // índice -> estado -> índice para milhares de valores aleatórios.
    std::mt19937 rng(1234);
    std::uniform_int_distribution<uint32_t> dist(0, NUM_ESTADOS_QUINAS - 1);
    bool idaVoltaOk = true;
    bool estadosValidos = true;
    for (int i = 0; i < 10000; ++i) {
        const uint32_t n = dist(rng);
        const EstadoQuinas q = quinasDoIndice(n);
        if (!quinasValidas(q)) {
            estadosValidos = false;
        }
        if (indiceQuinas(q) != n) {
            idaVoltaOk = false;
        }
    }
    verificar(estadosValidos, "quinasDoIndice gera estados validos (10000 indices aleatorios)");
    verificar(idaVoltaOk, "indice -> estado -> indice devolve o mesmo numero (10000 aleatorios)");

    // estado -> índice -> estado para cubos embaralhados de verdade.
    std::uniform_int_distribution<int> distMov(0, NUM_MOVIMENTOS - 1);
    Cubo c = resolvido;
    bool estadoIdaVoltaOk = true;
    for (int i = 0; i < 5000; ++i) {
        aplicarMovimentoEm(c, distMov(rng));
        const uint32_t n = indiceQuinas(c);
        if (n >= NUM_ESTADOS_QUINAS || quinasDoIndice(n) != quinasDoCubo(c)) {
            estadoIdaVoltaOk = false;
        }
    }
    verificar(estadoIdaVoltaOk, "estado -> indice -> estado devolve o mesmo estado (5000 embaralhados)");
}

void testarMovimentoQuinas() {
    // Cada um dos 18 movimentos, a partir do resolvido, bate com o Cubo inteiro.
    const Cubo resolvido = cuboResolvido();
    bool vizinhosOk = true;
    for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
        if (aplicarMovimentoQuinas(quinasDoCubo(resolvido), m) !=
            quinasDoCubo(aplicarMovimento(resolvido, m))) {
            vizinhosOk = false;
        }
    }
    verificar(vizinhosOk, "aplicarMovimentoQuinas bate com aplicarMovimento nos 18 vizinhos do resolvido");

    // Uma sequência longa aplicada só nas quinas acompanha o Cubo inteiro.
    std::mt19937 rng(99);
    std::uniform_int_distribution<int> distMov(0, NUM_MOVIMENTOS - 1);
    Cubo c = resolvido;
    EstadoQuinas q = quinasDoCubo(resolvido);
    bool sequenciaOk = true;
    for (int i = 0; i < 5000; ++i) {
        const int m = distMov(rng);
        aplicarMovimentoEm(c, m);
        q = aplicarMovimentoQuinas(q, m);
        if (q != quinasDoCubo(c)) {
            sequenciaOk = false;
            break;
        }
    }
    verificar(sequenciaOk, "5000 movimentos aleatorios so nas quinas acompanham o Cubo inteiro");

    // Partindo de estados vindos de quinasDoIndice (como na geração da PDB):
    // o índice do vizinho calculado só pelas quinas é o mesmo do Cubo inteiro,
    // e aplicar o movimento inverso volta ao índice original.
    std::uniform_int_distribution<uint32_t> distIndice(0, NUM_ESTADOS_QUINAS - 1);
    bool indiceOk = true;
    bool inversoOk = true;
    for (int i = 0; i < 2000; ++i) {
        const uint32_t n = distIndice(rng);
        const EstadoQuinas origem = quinasDoIndice(n);
        Cubo cubo = resolvido;
        cubo.cp = origem.cp;
        cubo.co = origem.co;
        for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
            const EstadoQuinas viz = aplicarMovimentoQuinas(origem, m);
            if (indiceQuinas(viz) != indiceQuinas(aplicarMovimento(cubo, m))) {
                indiceOk = false;
            }
            if (indiceQuinas(aplicarMovimentoQuinas(viz, movimentoInverso(m))) != n) {
                inversoOk = false;
            }
        }
    }
    verificar(indiceOk, "Indice do vizinho so pelas quinas = indice pelo Cubo inteiro (2000 x 18)");
    verificar(inversoOk, "Movimento seguido do inverso, so nas quinas, volta ao mesmo indice (2000 x 18)");
}

void testarPdb(const char* argv0) {
    TabelaQuinas tabela;
    std::string erro;

    // Arquivo ausente -> falha com mensagem pedindo "make pdb".
    verificar(!tabela.carregar("/caminho/que/nao/existe/quinas.bin", erro) &&
                  erro.find("make pdb") != std::string::npos,
              "PDB ausente -> carregar() falha e pede \"make pdb\"");

    // Arquivo com tamanho errado -> falha.
    const std::string temporario = "/tmp/cubo_pdb_tamanho_errado.bin";
    {
        std::ofstream f(temporario, std::ios::binary | std::ios::trunc);
        f << "abc";
    }
    erro.clear();
    verificar(!tabela.carregar(temporario, erro) && erro.find("tamanho") != std::string::npos &&
                  erro.find("make pdb") != std::string::npos,
              "PDB com tamanho errado -> carregar() falha e pede \"make pdb\"");
    std::remove(temporario.c_str());

    // Tabela real (só se já foi gerada com make pdb).
    const std::string caminho = caminhoPadraoTabelaQuinas(argv0);
    std::ifstream existe(caminho, std::ios::binary);
    if (!existe) {
        std::cout << "[PULADO] Tabela real nao encontrada em " << caminho << " (rode make pdb)\n";
        return;
    }
    existe.close();

    const auto inicio = std::chrono::steady_clock::now();
    const bool carregou = tabela.carregar(caminho, erro);
    const double segundos = std::chrono::duration<double>(std::chrono::steady_clock::now() - inicio).count();
    verificar(carregou, "Carrega a tabela real de " + caminho);
    if (!carregou) {
        return;
    }
    verificar(segundos < 1.0, "Carregar a tabela leva menos de 1 s (" + std::to_string(segundos) + " s)");

    const Cubo resolvido = cuboResolvido();
    verificar(tabela.distancia(resolvido) == 0, "Heuristica do resolvido e 0");

    bool vizinhosOk = true;
    for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
        if (tabela.distancia(aplicarMovimento(resolvido, m)) != 1) {
            vizinhosOk = false;
        }
    }
    verificar(vizinhosOk, "Heuristica dos 18 vizinhos do resolvido e 1");

    // Admissível e consistente: após k movimentos, h <= k; e um movimento
    // muda h em no máximo 1.
    std::mt19937 rng(7);
    std::uniform_int_distribution<int> distMov(0, NUM_MOVIMENTOS - 1);
    Cubo c = resolvido;
    bool admissivel = true;
    bool consistente = true;
    int hAnterior = 0;
    for (int k = 1; k <= 30; ++k) {
        aplicarMovimentoEm(c, distMov(rng));
        const int h = tabela.distancia(c);
        if (h > k || h > 11) {
            admissivel = false;
        }
        if (h - hAnterior > 1 || hAnterior - h > 1) {
            consistente = false;
        }
        hAnterior = h;
    }
    verificar(admissivel, "Heuristica nunca passa do numero de movimentos aplicados (30 movimentos)");
    verificar(consistente, "Um movimento muda a heuristica em no maximo 1");
}

void testarDistribuicaoPdb(const char* argv0) {
    const std::string caminho = caminhoPadraoTabelaQuinas(argv0);
    TabelaQuinas tabela;
    std::string erro;
    if (!tabela.carregar(caminho, erro)) {
        std::cout << "[PULADO] Distribuicao da PDB: " << erro << "\n";
        return;
    }

    std::array<uint64_t, 256> contagem{};
    for (uint32_t n = 0; n < NUM_ESTADOS_QUINAS; ++n) {
        ++contagem[tabela.distancia(n)];
    }

    bool ok = true;
    for (int d = 0; d < 256; ++d) {
        const uint64_t esperado =
            d <= PROFUNDIDADE_MAXIMA_QUINAS ? DISTRIBUICAO_ESPERADA_QUINAS[d] : 0;
        if (contagem[d] != esperado) {
            ok = false;
            std::cerr << "        profundidade " << d << ": " << contagem[d]
                      << " estados, esperado " << esperado << "\n";
        }
    }
    verificar(contagem[255] == 0, "Arquivo da PDB nao tem entradas 255 (todas visitadas)");
    verificar(ok, "Distribuicao do arquivo da PDB confere com a tabela da issue #4");
}

void testarIndiceCompleto() {
    std::cout << "Testando todos os " << NUM_ESTADOS_QUINAS << " indices...\n";
    const auto inicio = std::chrono::steady_clock::now();
    bool ok = true;
    uint32_t primeiraFalha = 0;
    for (uint32_t n = 0; n < NUM_ESTADOS_QUINAS; ++n) {
        const EstadoQuinas q = quinasDoIndice(n);
        if (indiceQuinas(q) != n || !quinasValidas(q)) {
            ok = false;
            primeiraFalha = n;
            break;
        }
    }
    const double segundos = std::chrono::duration<double>(std::chrono::steady_clock::now() - inicio).count();
    std::cout << "Tempo: " << segundos << " s\n";
    verificar(ok, ok ? "indice -> estado -> indice para TODOS os n de 0 a 88179839"
                     : "indice -> estado -> indice falhou em n = " + std::to_string(primeiraFalha));
}

// ---------------------------------------------------------------------------
// #5: poda e IDA*
// ---------------------------------------------------------------------------

void testarPoda() {
    // Pares (anterior, movimento) permitidos: depois de U/R/F sobram 15
    // movimentos, depois de D/L/B sobram 12 -> 9*15 + 9*12 = 243.
    int permitidos = 0;
    for (int a = 0; a < NUM_MOVIMENTOS; ++a) {
        for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
            permitidos += movimentoPermitido(a, m) ? 1 : 0;
        }
    }
    verificar(permitidos == 243, "Poda: 243 pares de movimentos permitidos (" +
                                     std::to_string(permitidos) + ")");

    bool primeiroLivre = true;
    for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
        primeiroLivre = primeiroLivre && movimentoPermitido(-1, m);
    }
    verificar(primeiroLivre, "Poda: qualquer movimento e permitido no inicio do caminho");

    verificar(!movimentoPermitido(MOV_R, MOV_R_LINHA) && !movimentoPermitido(MOV_R, MOV_R2),
              "Poda: mesma face duas vezes seguidas e proibida (R R', R R2)");
    verificar(movimentoPermitido(MOV_R, MOV_L) && !movimentoPermitido(MOV_L, MOV_R),
              "Poda: faces opostas so numa ordem (R L permitido, L R proibido)");
}

// Embaralhamento aleatório de k movimentos sem a mesma face seguida, para que
// k não seja "falso" (ex.: R R' tem 2 movimentos mas não embaralha nada).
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

void testarForcaBruta() {
    // A força bruta não precisa da tabela: dá para testá-la sempre.
    const ResultadoBusca vazio = resolverForcaBruta(cuboResolvido(), 3);
    verificar(vazio.encontrou && vazio.solucao.empty(), "Forca bruta: cubo resolvido -> solucao vazia");

    std::vector<int> seq;
    std::string erro;
    parsearSequencia("R U F", seq, erro);
    const Cubo c = aplicarSequencia(cuboResolvido(), seq);
    const ResultadoBusca r = resolverForcaBruta(c, 4);
    verificar(r.encontrou && r.solucao.size() == 3 && aplicarSequencia(c, r.solucao).estaResolvido(),
              "Forca bruta: \"R U F\" -> solucao de 3 movimentos que resolve");
}

void testarIdaStar(const char* argv0) {
    TabelaQuinas tabela;
    std::string erro;
    if (!tabela.carregar(caminhoPadraoTabelaQuinas(argv0), erro)) {
        std::cout << "[PULADO] Testes do IDA*: " << erro << "\n";
        return;
    }

    // Cubo resolvido -> solução vazia.
    const ResultadoBusca vazio = resolverIdaStar(cuboResolvido(), tabela);
    verificar(vazio.encontrou && vazio.solucao.empty(), "IDA*: cubo resolvido -> solucao vazia");

    // Cada um dos 18 embaralhamentos de 1 movimento -> exatamente o inverso.
    bool umMovimentoOk = true;
    for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
        const ResultadoBusca r = resolverIdaStar(aplicarMovimento(cuboResolvido(), m), tabela);
        if (!r.encontrou || r.solucao.size() != 1 || r.solucao[0] != movimentoInverso(m)) {
            umMovimentoOk = false;
            std::cerr << "        " << movimentoParaTexto(m) << " -> \""
                      << sequenciaParaTexto(r.solucao) << "\"\n";
        }
    }
    verificar(umMovimentoOk, "IDA*: os 18 embaralhamentos de 1 movimento -> exatamente o inverso");

    // Embaralhamentos aleatórios de k movimentos.
    std::mt19937 rng(2026);
    bool resolve = true;          // embaralhamento + solução = resolvido
    bool noMaximoK = true;        // |solução| <= k
    bool igualForcaBruta = true;  // k <= 5: |solução| = |força bruta|
    bool variantesIguais = true;  // sem poda / desfazendo dão o mesmo tamanho
    int casos = 0;
    for (int k = 1; k <= 9; ++k) {
        for (int rep = 0; rep < 6; ++rep) {
            ++casos;
            const std::vector<int> embaralhamento = embaralhamentoAleatorio(rng, k);
            const Cubo cubo = aplicarSequencia(cuboResolvido(), embaralhamento);
            const ResultadoBusca r = resolverIdaStar(cubo, tabela);

            if (!r.encontrou || !aplicarSequencia(cubo, r.solucao).estaResolvido()) {
                resolve = false;
                std::cerr << "        nao resolveu \"" << sequenciaParaTexto(embaralhamento) << "\"\n";
            }
            if (static_cast<int>(r.solucao.size()) > k) {
                noMaximoK = false;
            }
            if (k <= 5) {
                const ResultadoBusca gabarito = resolverForcaBruta(cubo, k);
                if (!gabarito.encontrou || gabarito.solucao.size() != r.solucao.size()) {
                    igualForcaBruta = false;
                    std::cerr << "        \"" << sequenciaParaTexto(embaralhamento) << "\": IDA* "
                              << r.solucao.size() << ", forca bruta " << gabarito.solucao.size()
                              << "\n";
                }
            }
            if (k <= 6) {
                OpcoesBusca semPoda;
                semPoda.podarRedundantes = false;
                OpcoesBusca desfazendo;
                desfazendo.copiarEstado = false;
                const ResultadoBusca a = resolverIdaStar(cubo, tabela, semPoda);
                const ResultadoBusca b = resolverIdaStar(cubo, tabela, desfazendo);
                if (a.solucao.size() != r.solucao.size() || b.solucao != r.solucao ||
                    !aplicarSequencia(cubo, a.solucao).estaResolvido()) {
                    variantesIguais = false;
                }
            }
        }
    }
    const std::string n = std::to_string(casos);
    verificar(resolve, "IDA*: embaralhamento + solucao -> cubo resolvido (" + n + " casos, k = 1..9)");
    verificar(noMaximoK, "IDA*: embaralhamento de k movimentos -> solucao com no maximo k");
    verificar(igualForcaBruta, "IDA*: para k <= 5, tamanho da solucao = tamanho da forca bruta");
    verificar(variantesIguais,
              "IDA*: sem poda e aplicando/desfazendo acham solucao do mesmo tamanho (k <= 6)");
}

// ---------------------------------------------------------------------------
// #10: índice das arestas, heurísticas e tabelas de arestas
// ---------------------------------------------------------------------------

void testarIndiceArestas() {
    verificar(indiceArestas(cuboResolvido(), 0) == 0, "Arestas: resolvido tem indice 0 no grupo 0");

    std::mt19937 rng(10);
    std::uniform_int_distribution<uint32_t> distIndice(0, NUM_ESTADOS_ARESTAS - 1);
    bool idaVolta = true;
    bool estadoValidoOk = true;
    for (int i = 0; i < 5000; ++i) {
        const uint32_t n = distIndice(rng);
        const EstadoArestas e = arestasDoIndice(n);
        if (indiceArestas(e) != n) {
            idaVolta = false;
        }
        std::array<bool, NUM_ARESTAS> vista{};
        for (int k = 0; k < ARESTAS_POR_GRUPO; ++k) {
            if (e.pos[k] >= NUM_ARESTAS || vista[e.pos[k]] || e.ori[k] > 1) {
                estadoValidoOk = false;
            } else {
                vista[e.pos[k]] = true;
            }
        }
    }
    verificar(idaVolta, "Arestas: indice -> estado -> indice devolve o mesmo numero (5000 aleatorios)");
    verificar(estadoValidoOk, "Arestas: indice -> estado da 6 posicoes distintas e orientacoes 0/1");

    // Mover só as 6 arestas = mover o cubo inteiro e depois olhar as 6 arestas.
    std::uniform_int_distribution<int> distMov(0, NUM_MOVIMENTOS - 1);
    bool movimentoOk = true;
    bool inversoOk = true;
    Cubo c = cuboResolvido();
    for (int i = 0; i < 2000; ++i) {
        for (int g = 0; g < NUM_GRUPOS_ARESTAS; ++g) {
            for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
                const EstadoArestas antes = arestasDoCubo(c, g);
                const EstadoArestas depois = aplicarMovimentoArestas(antes, m);
                if (depois != arestasDoCubo(aplicarMovimento(c, m), g)) {
                    movimentoOk = false;
                }
                if (aplicarMovimentoArestas(depois, movimentoInverso(m)) != antes) {
                    inversoOk = false;
                }
            }
        }
        aplicarMovimentoEm(c, distMov(rng));
    }
    verificar(movimentoOk, "Arestas: mover so as 6 arestas = mover o cubo inteiro (2000 x 2 x 18)");
    verificar(inversoOk, "Arestas: movimento seguido do inverso volta ao mesmo estado");
}

void testarHeuristicasSimples() {
    verificar(pecasForaDoLugar(cuboResolvido()) == 0, "Fora do lugar: resolvido tem 0 pecas fora");
    bool oitoPecas = true;
    for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
        if (pecasForaDoLugar(aplicarMovimento(cuboResolvido(), m)) != 8) {
            oitoPecas = false;
        }
    }
    verificar(oitoPecas, "Fora do lugar: cada um dos 18 movimentos tira exatamente 8 pecas do lugar");

    // h = 0 e "fora do lugar / 8" também são admissíveis: dão a mesma solução
    // ótima que a força bruta.
    Heuristica zero;
    zero.tipo = TipoHeuristica::ZERO;
    Heuristica fora;
    fora.tipo = TipoHeuristica::FORA_DO_LUGAR;
    std::mt19937 rng(100);
    bool iguais = true;
    for (int k = 1; k <= 5; ++k) {
        for (int rep = 0; rep < 3; ++rep) {
            const Cubo c = aplicarSequencia(cuboResolvido(), embaralhamentoAleatorio(rng, k));
            const std::size_t gabarito = resolverForcaBruta(c, k).solucao.size();
            const ResultadoBusca rz = resolverIdaStar(c, zero);
            const ResultadoBusca rf = resolverIdaStar(c, fora);
            if (rz.solucao.size() != gabarito || rf.solucao.size() != gabarito ||
                !aplicarSequencia(c, rz.solucao).estaResolvido() ||
                !aplicarSequencia(c, rf.solucao).estaResolvido()) {
                iguais = false;
            }
        }
    }
    verificar(iguais, "IDA* com h = 0 e com fora/8: mesmo tamanho da forca bruta (k <= 5)");
}

void testarTabelasArestas(const char* argv0) {
    TabelaQuinas quinas;
    std::array<TabelaArestas, NUM_GRUPOS_ARESTAS> arestas;
    std::string erro;
    if (!quinas.carregar(caminhoPadraoTabelaQuinas(argv0), erro) ||
        !arestas[0].carregar(caminhoPadraoTabelaArestas(0, argv0), erro) ||
        !arestas[1].carregar(caminhoPadraoTabelaArestas(1, argv0), erro)) {
        std::cout << "[PULADO] Tabelas de arestas: " << erro << "\n";
        return;
    }

    verificar(arestas[0].distancia(indiceArestas(cuboResolvido(), 0)) == 0 &&
                  arestas[1].distancia(indiceArestas(cuboResolvido(), 1)) == 0,
              "Tabelas de arestas: resolvido tem distancia 0 nos dois grupos");

    // Consistente: um movimento muda cada tabela em no máximo 1.
    std::mt19937 rng(1010);
    std::uniform_int_distribution<int> distMov(0, NUM_MOVIMENTOS - 1);
    bool consistente = true;
    Cubo c = cuboResolvido();
    for (int i = 0; i < 3000; ++i) {
        const Cubo prox = aplicarMovimento(c, distMov(rng));
        for (int g = 0; g < NUM_GRUPOS_ARESTAS; ++g) {
            const int a = arestas[g].distancia(indiceArestas(c, g));
            const int b = arestas[g].distancia(indiceArestas(prox, g));
            if (a - b > 1 || b - a > 1) {
                consistente = false;
            }
        }
        c = prox;
    }
    verificar(consistente, "Tabelas de arestas: um movimento muda a distancia em no maximo 1");

    Heuristica completa;
    completa.tipo = TipoHeuristica::QUINAS_E_ARESTAS;
    completa.quinas = &quinas;
    completa.arestas = {&arestas[0], &arestas[1]};

    // Admissível e ótima: mesma solução (em tamanho) que só com as quinas.
    bool admissivel = true;
    bool mesmoTamanho = true;
    bool menosNos = true;
    for (int k = 1; k <= 10; ++k) {
        for (int rep = 0; rep < 4; ++rep) {
            const Cubo cubo = aplicarSequencia(cuboResolvido(), embaralhamentoAleatorio(rng, k));
            if (completa(cubo) > k) {
                admissivel = false;
            }
            const ResultadoBusca rq = resolverIdaStar(cubo, quinas);
            const ResultadoBusca rc = resolverIdaStar(cubo, completa);
            if (rq.solucao.size() != rc.solucao.size() ||
                !aplicarSequencia(cubo, rc.solucao).estaResolvido()) {
                mesmoTamanho = false;
            }
            if (rc.nos > rq.nos) {
                menosNos = false;
            }
        }
    }
    verificar(admissivel, "Heuristica completa nunca passa do numero de movimentos aplicados");
    verificar(mesmoTamanho, "IDA* com max(quinas, arestas): mesmo tamanho que so com quinas (k <= 10)");
    verificar(menosNos, "IDA* com max(quinas, arestas) nunca visita mais nos que so com quinas");
}

// ---------------------------------------------------------------------------
// #23: modo sub-ótimo (h = quinas + arestas)
// ---------------------------------------------------------------------------

// Confere o modo sub-ótimo com uma heurística que separa quinas e arestas.
void conferirSubotimo(const Heuristica& heuristica, const std::string& nome, int maiorK) {
    OpcoesBusca subotimo;
    subotimo.modo = ModoBusca::SUBOTIMO;

    const ResultadoBusca vazio = resolverIdaStar(cuboResolvido(), heuristica, subotimo);
    verificar(vazio.encontrou && vazio.solucao.empty(),
              "Sub-otimo (" + nome + "): cubo resolvido -> solucao vazia");

    bool umMovimentoOk = true;
    for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
        const ResultadoBusca r =
            resolverIdaStar(aplicarMovimento(cuboResolvido(), m), heuristica, subotimo);
        if (!r.encontrou || r.solucao.size() != 1 || r.solucao[0] != movimentoInverso(m)) {
            umMovimentoOk = false;
            std::cerr << "        " << movimentoParaTexto(m) << " -> \""
                      << sequenciaParaTexto(r.solucao) << "\"\n";
        }
    }
    verificar(umMovimentoOk,
              "Sub-otimo (" + nome + "): os 18 embaralhamentos de 1 movimento -> o inverso");

    std::mt19937 rng(2323);
    bool resolve = true;
    bool somaExata = true;  // h da raiz = quinas + arestas
    for (int k = 1; k <= maiorK; ++k) {
        for (int rep = 0; rep < 4; ++rep) {
            const Cubo cubo = aplicarSequencia(cuboResolvido(), embaralhamentoAleatorio(rng, k));
            const ResultadoBusca r = resolverIdaStar(cubo, heuristica, subotimo);
            if (!r.encontrou || !aplicarSequencia(cubo, r.solucao).estaResolvido()) {
                resolve = false;
            }
            const int soma = heuristica.distanciaQuinas(cubo) + heuristica.distanciaArestas(cubo);
            if (r.limites.empty() || r.limites[0] != soma) {
                somaExata = false;
            }
        }
    }
    verificar(resolve, "Sub-otimo (" + nome + "): embaralhamento + solucao -> cubo resolvido (k = 1.." +
                           std::to_string(maiorK) + ")");
    verificar(somaExata, "Sub-otimo (" + nome + "): limite inicial = quinas + arestas");
}

void testarModoSubotimo(const char* argv0) {
    verificar(OpcoesBusca{}.modo == ModoBusca::OTIMO, "OpcoesBusca: o modo padrao da busca e otimo");

    // ceil(arestas fora / 4) sozinho é admissível: cada giro mexe em 4 arestas.
    Heuristica semTabela;
    semTabela.tipo = TipoHeuristica::QUINAS;
    bool quatroArestas = true;
    for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
        if (arestasForaDoLugar(aplicarMovimento(cuboResolvido(), m)) != 4) {
            quatroArestas = false;
        }
    }
    verificar(quatroArestas, "Arestas fora do lugar: cada movimento tira exatamente 4 do lugar");
    std::mt19937 rng(23);
    bool admissivel = true;
    for (int k = 0; k <= 20; ++k) {
        for (int rep = 0; rep < 20; ++rep) {
            const Cubo c = aplicarSequencia(cuboResolvido(), embaralhamentoAleatorio(rng, k));
            if (semTabela.distanciaArestas(c) > k) {
                admissivel = false;
            }
        }
    }
    verificar(admissivel, "ceil(arestas fora / 4) nunca passa do numero de movimentos aplicados");

    // Sem quinas para somar, o modo sub-ótimo não muda nada: h = 0 continua ótima.
    Heuristica zero;
    zero.tipo = TipoHeuristica::ZERO;
    OpcoesBusca subotimo;
    subotimo.modo = ModoBusca::SUBOTIMO;
    const Cubo rUF = aplicarSequencia(cuboResolvido(), {3, 0, 6});
    const ResultadoBusca rz = resolverIdaStar(rUF, zero, subotimo);
    verificar(rz.encontrou && rz.solucao.size() == 3 && rz.limites == std::vector<int>{0, 1, 2, 3},
              "Sub-otimo com h = 0: mesma busca do modo otimo (\"R U F\" -> 3 movimentos)");

    TabelaQuinas quinas;
    std::array<TabelaArestas, NUM_GRUPOS_ARESTAS> arestas;
    std::string erro;
    if (!quinas.carregar(caminhoPadraoTabelaQuinas(argv0), erro)) {
        std::cout << "[PULADO] Modo sub-otimo: " << erro << "\n";
        return;
    }
    semTabela.quinas = &quinas;
    conferirSubotimo(semTabela, "quinas + ceil(arestas / 4)", 9);

    if (!arestas[0].carregar(caminhoPadraoTabelaArestas(0, argv0), erro) ||
        !arestas[1].carregar(caminhoPadraoTabelaArestas(1, argv0), erro)) {
        std::cout << "[PULADO] Modo sub-otimo com tabelas de arestas: " << erro << "\n";
        return;
    }
    Heuristica completa;
    completa.tipo = TipoHeuristica::QUINAS_E_ARESTAS;
    completa.quinas = &quinas;
    completa.arestas = {&arestas[0], &arestas[1]};
    conferirSubotimo(completa, "quinas + max(arestas)", 10);
}

}  // namespace

int main(int argc, char** argv) {
    const bool completo = argc > 1 && std::string(argv[1]) == "--completo";

    testarEstadoBasico();
    testarOrdemFaces();
    testarInversos();
    testarSequenciasConhecidas();
    testarMilMovimentosAleatorios();
    testarNotacao();
    testarIndice();
    testarMovimentoQuinas();
    testarPdb(argv[0]);
    testarPoda();
    testarForcaBruta();
    testarIdaStar(argv[0]);
    testarIndiceArestas();
    testarHeuristicasSimples();
    testarTabelasArestas(argv[0]);
    testarModoSubotimo(argv[0]);
    if (completo) {
        testarIndiceCompleto();
        testarDistribuicaoPdb(argv[0]);
    }

    std::cout << "\nResumo: " << (totalTestes - totalFalhas) << "/" << totalTestes
              << " testes passaram.\n";

    return totalFalhas == 0 ? 0 : 1;
}
