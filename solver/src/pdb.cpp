#include "pdb.hpp"

#include <filesystem>
#include <fstream>
#include <system_error>

namespace fs = std::filesystem;

namespace {

std::string mensagemRodeMakePdb(const std::string& caminho, const std::string& problema) {
    return "Erro: arquivo " + caminho + " " + problema +
           ". Rode \"make pdb\" na pasta solver/.";
}

}  // namespace

bool TabelaQuinas::carregar(const std::string& caminho, std::string& erro) {
    dados_.clear();

    std::error_code ec;
    if (!fs::is_regular_file(caminho, ec)) {
        erro = mensagemRodeMakePdb(caminho, "nao encontrado");
        return false;
    }

    const std::uintmax_t tamanho = fs::file_size(caminho, ec);
    if (ec || tamanho != NUM_ESTADOS_QUINAS) {
        erro = mensagemRodeMakePdb(
            caminho, "com tamanho incorreto (" + (ec ? std::string("?") : std::to_string(tamanho)) +
                         " bytes, esperado " + std::to_string(NUM_ESTADOS_QUINAS) + ")");
        return false;
    }

    std::ifstream arquivo(caminho, std::ios::binary);
    if (!arquivo) {
        erro = mensagemRodeMakePdb(caminho, "ilegivel");
        return false;
    }

    std::vector<uint8_t> dados(NUM_ESTADOS_QUINAS);
    arquivo.read(reinterpret_cast<char*>(dados.data()), static_cast<std::streamsize>(dados.size()));
    if (arquivo.gcount() != static_cast<std::streamsize>(dados.size())) {
        erro = mensagemRodeMakePdb(caminho, "ilegivel (leitura incompleta)");
        return false;
    }

    dados_ = std::move(dados);
    return true;
}

std::string caminhoPadraoTabelaQuinas(const char* argv0) {
    std::error_code ec;
    fs::path executavel = fs::read_symlink("/proc/self/exe", ec);
    if (ec || executavel.empty()) {
        // Alternativa: caminho usado para chamar o programa.
        executavel = (argv0 != nullptr) ? fs::absolute(argv0, ec) : fs::path();
    }

    fs::path pastaSolver = executavel.has_parent_path() ? executavel.parent_path() : fs::path(".");
    fs::path caminho = pastaSolver / ".." / "data" / "quinas.bin";
    return caminho.lexically_normal().string();
}
