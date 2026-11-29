#include "pdb.hpp"

#include <filesystem>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;

namespace {

// `alvo` é o alvo do Makefile que gera o arquivo ("pdb" ou "pdb-arestas").
std::string mensagemRodeMakePdb(const std::string& caminho, const std::string& problema,
                                const std::string& alvo) {
    return "Erro: arquivo " + caminho + " " + problema + ". Rode \"make " + alvo +
           "\" na pasta solver/.";
}

// Lê um arquivo de exatamente `tamanho` bytes para `dados`. Usado pelas duas
// tabelas (quinas e arestas).
bool carregarArquivo(const std::string& caminho, std::uintmax_t tamanhoEsperado,
                     const std::string& alvo, std::vector<uint8_t>& dados, std::string& erro) {
    dados.clear();

    std::error_code ec;
    if (!fs::is_regular_file(caminho, ec)) {
        erro = mensagemRodeMakePdb(caminho, "nao encontrado", alvo);
        return false;
    }

    const std::uintmax_t tamanho = fs::file_size(caminho, ec);
    if (ec || tamanho != tamanhoEsperado) {
        erro = mensagemRodeMakePdb(
            caminho, "com tamanho incorreto (" + (ec ? std::string("?") : std::to_string(tamanho)) +
                         " bytes, esperado " + std::to_string(tamanhoEsperado) + ")",
            alvo);
        return false;
    }

    std::ifstream arquivo(caminho, std::ios::binary);
    if (!arquivo) {
        erro = mensagemRodeMakePdb(caminho, "ilegivel", alvo);
        return false;
    }

    std::vector<uint8_t> lidos(tamanhoEsperado);
    arquivo.read(reinterpret_cast<char*>(lidos.data()), static_cast<std::streamsize>(lidos.size()));
    if (arquivo.gcount() != static_cast<std::streamsize>(lidos.size())) {
        erro = mensagemRodeMakePdb(caminho, "ilegivel (leitura incompleta)", alvo);
        return false;
    }

    dados = std::move(lidos);
    return true;
}

fs::path pastaDoExecutavel(const char* argv0) {
    std::error_code ec;
    fs::path executavel = fs::read_symlink("/proc/self/exe", ec);
    if (ec || executavel.empty()) {
        // Alternativa: caminho usado para chamar o programa.
        executavel = (argv0 != nullptr) ? fs::absolute(argv0, ec) : fs::path();
    }
    return executavel.has_parent_path() ? executavel.parent_path() : fs::path(".");
}

}  // namespace

bool TabelaQuinas::carregar(const std::string& caminho, std::string& erro) {
    return carregarArquivo(caminho, NUM_ESTADOS_QUINAS, "pdb", dados_, erro);
}

bool TabelaArestas::carregar(const std::string& caminho, std::string& erro) {
    return carregarArquivo(caminho, NUM_ESTADOS_ARESTAS, "pdb-arestas", dados_, erro);
}

std::string caminhoPadraoTabelaQuinas(const char* argv0) {
    const fs::path caminho = pastaDoExecutavel(argv0) / ".." / "data" / "quinas.bin";
    return caminho.lexically_normal().string();
}

std::string caminhoPadraoTabelaArestas(int grupo, const char* argv0) {
    const fs::path caminho =
        pastaDoExecutavel(argv0) / ".." / "data" / ("arestas_" + std::to_string(grupo) + ".bin");
    return caminho.lexically_normal().string();
}
