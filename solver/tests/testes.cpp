#include "cubo.hpp"
#include "ida_star.hpp"
#include "indice.hpp"
#include "kociemba.hpp"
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
// #19: Two-Phase de Kociemba (sub-ótimo). Não depende de data/quinas.bin.
// ---------------------------------------------------------------------------

// Em G1: todas as peças orientadas e as 4 arestas do meio na faixa do meio.
bool estaEmG1(const Cubo& c) {
    for (int i = 0; i < NUM_QUINAS; ++i) {
        if (c.co[i] != 0) {
            return false;
        }
    }
    for (int i = 0; i < NUM_ARESTAS; ++i) {
        if (c.eo[i] != 0 || (i >= FR) != (c.ep[i] >= FR)) {
            return false;
        }
    }
    return true;
}

void testarKociemba() {
    const double segundosTabelas = prepararTabelasKociemba();
    verificar(segundosTabelas < 1.0, "Kociemba: tabelas geradas em menos de 1 s (" +
                                         std::to_string(segundosTabelas) + " s)");

    int g1 = 0;
    for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
        g1 += movimentoDeG1(m) ? 1 : 0;
    }
    verificar(g1 == 10 && movimentoDeG1(MOV_U) && movimentoDeG1(MOV_R2) && !movimentoDeG1(MOV_R),
              "Kociemba: G1 tem exatamente os 10 movimentos U, U2, U', D, D2, D', R2, L2, F2, B2");

    const ResultadoBusca vazio = resolverKociemba(cuboResolvido());
    verificar(vazio.encontrou && vazio.solucao.empty(), "Kociemba: cubo resolvido -> solucao vazia");

    bool umMovimentoOk = true;
    for (int m = 0; m < NUM_MOVIMENTOS; ++m) {
        const ResultadoBusca r = resolverKociemba(aplicarMovimento(cuboResolvido(), m));
        if (!r.encontrou || r.solucao.size() != 1 || r.solucao[0] != movimentoInverso(m)) {
            umMovimentoOk = false;
        }
    }
    verificar(umMovimentoOk, "Kociemba: os 18 embaralhamentos de 1 movimento -> exatamente o inverso");

    // Embaralhamentos totalmente aleatórios (podem repetir face, como um
    // usuário digitaria), curtos e longos.
    std::mt19937 rng(19);
    std::uniform_int_distribution<int> dist(0, NUM_MOVIMENTOS - 1);
    const std::vector<int> tamanhos = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 20, 30, 50, 100};

    bool resolve = true;
    bool fase1LevaAG1 = true;
    bool fase2SoG1 = true;
    bool semFaceRepetida = true;
    bool ateTrinta = true;
    double piorSegundos = 0.0;
    int maiorSolucaoLonga = 0;
    int casos = 0;
    for (int k : tamanhos) {
        for (int rep = 0; rep < 5; ++rep) {
            ++casos;
            std::vector<int> embaralhamento;
            for (int i = 0; i < k; ++i) {
                embaralhamento.push_back(dist(rng));
            }
            const Cubo cubo = aplicarSequencia(cuboResolvido(), embaralhamento);

            int tamanhoFase1 = -1;
            const ResultadoBusca r = resolverKociemba(cubo, OpcoesKociemba{}, &tamanhoFase1);
            piorSegundos = std::max(piorSegundos, r.segundos);

            if (!r.encontrou || !aplicarSequencia(cubo, r.solucao).estaResolvido()) {
                resolve = false;
                std::cerr << "        nao resolveu \"" << sequenciaParaTexto(embaralhamento) << "\"\n";
                continue;
            }
            if (r.solucao.size() > 30) {
                ateTrinta = false;
            }
            if (k >= 20) {
                maiorSolucaoLonga = std::max(maiorSolucaoLonga, static_cast<int>(r.solucao.size()));
            }

            // Depois da fase 1 o cubo está em G1, e a fase 2 só usa movimentos de G1.
            const std::vector<int> fase1(r.solucao.begin(), r.solucao.begin() + tamanhoFase1);
            if (!estaEmG1(aplicarSequencia(cubo, fase1))) {
                fase1LevaAG1 = false;
            }
            for (std::size_t i = tamanhoFase1; i < r.solucao.size(); ++i) {
                if (!movimentoDeG1(r.solucao[i])) {
                    fase2SoG1 = false;
                }
            }
            // Nem dentro das fases nem na emenda entre elas a mesma face aparece seguida.
            for (std::size_t i = 1; i < r.solucao.size(); ++i) {
                if (faceDoMovimento(r.solucao[i]) == faceDoMovimento(r.solucao[i - 1])) {
                    semFaceRepetida = false;
                }
            }
        }
    }
    const std::string n = std::to_string(casos);
    verificar(resolve, "Kociemba: embaralhamento + solucao -> resolvido (" + n +
                           " casos de 1 a 100 movimentos)");
    verificar(fase1LevaAG1, "Kociemba: depois da fase 1 o cubo esta em G1");
    verificar(fase2SoG1, "Kociemba: todos os movimentos da fase 2 pertencem a G1");
    verificar(semFaceRepetida, "Kociemba: nenhuma face repetida em seguida (inclusive na emenda das fases)");
    verificar(ateTrinta, "Kociemba: nenhuma solucao passa de 30 movimentos (maior para 20+: " +
                             std::to_string(maiorSolucaoLonga) + ")");
    verificar(piorSegundos < 1.0, "Kociemba: cada busca leva menos de 1 s (pior: " +
                                      std::to_string(piorSegundos) + " s)");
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
    testarKociemba();
    if (completo) {
        testarIndiceCompleto();
        testarDistribuicaoPdb(argv[0]);
    }

    std::cout << "\nResumo: " << (totalTestes - totalFalhas) << "/" << totalTestes
              << " testes passaram.\n";

    return totalFalhas == 0 ? 0 : 1;
}
