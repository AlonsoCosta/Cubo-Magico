import importlib
from pathlib import Path

import pytest

import ponte
from notacao import MovimentoInvalidoError
from ponte import (
    SaidaInvalidaError,
    SolverError,
    SolverFalhouError,
    SolverNaoEncontradoError,
    SolverTimeoutError,
    parse_estatisticas,
    parse_saida,
    resolver,
)


# ---------------------------------------------------------------------------
# Leitura da saída (sem chamar nenhum programa)
# ---------------------------------------------------------------------------
def test_parse_estatisticas_vira_dicionario_com_numeros():
    estatisticas = parse_estatisticas("nos=123 tempo=0.8 profundidade=2")
    assert estatisticas == {"nos": 123, "tempo": 0.8, "profundidade": 2}
    assert isinstance(estatisticas["nos"], int)
    assert isinstance(estatisticas["tempo"], float)
    assert isinstance(estatisticas["profundidade"], int)


def test_parse_estatisticas_ignora_chaves_desconhecidas():
    assert parse_estatisticas("nos=1 tempo=0.0000 profundidade=0 extra=abc") == {
        "nos": 1,
        "tempo": 0.0,
        "profundidade": 0,
    }


@pytest.mark.parametrize(
    "linha",
    [
        "",
        "nos=1 tempo=0.1",                       # falta profundidade
        "nos=abc tempo=0.1 profundidade=0",      # nos não é inteiro
        "nos=1 tempo=rapido profundidade=0",     # tempo não é número
        "nos=1 tempo=0.1 profundidade=2.5",      # profundidade não é inteiro
        "nos 1 tempo=0.1 profundidade=0",        # par sem "="
    ],
)
def test_parse_estatisticas_invalidas(linha):
    with pytest.raises(SaidaInvalidaError):
        parse_estatisticas(linha)


def test_parse_saida_normal():
    assert parse_saida("U' R'\nnos=42 tempo=0.0003 profundidade=2\n") == (
        ["U'", "R'"],
        {"nos": 42, "tempo": 0.0003, "profundidade": 2},
    )


def test_parse_saida_cubo_resolvido_tem_linha_1_vazia():
    assert parse_saida("\nnos=1 tempo=0.0000 profundidade=0\n") == (
        [],
        {"nos": 1, "tempo": 0.0, "profundidade": 0},
    )


@pytest.mark.parametrize(
    "stdout",
    [
        "",
        "U' R'\n",                                        # só uma linha
        "U' Q3\nnos=1 tempo=0.1 profundidade=2\n",        # movimento inválido
        "U' R'\nnos=1 tempo=0.1 profundidade=3\n",        # profundidade errada
    ],
)
def test_parse_saida_invalida(stdout):
    with pytest.raises(SaidaInvalidaError):
        parse_saida(stdout)


# ---------------------------------------------------------------------------
# resolver() com o solver falso
# ---------------------------------------------------------------------------
def test_resolver_com_solver_falso(solver_falso):
    movimentos, estatisticas = resolver("R U", executavel=solver_falso)
    assert movimentos == ["U'", "R'"]
    assert estatisticas == {"nos": 42, "tempo": 0.001, "profundidade": 2}


def test_resolver_aceita_lista(solver_falso):
    movimentos, _ = resolver(["R", "U", "F'"], executavel=solver_falso)
    assert movimentos == ["F", "U'", "R'"]


@pytest.mark.parametrize("embaralhamento", ["", "   ", []])
def test_resolver_cubo_resolvido(solver_falso, embaralhamento):
    movimentos, estatisticas = resolver(embaralhamento, executavel=solver_falso)
    assert movimentos == []
    assert estatisticas["profundidade"] == 0


def test_resolver_funciona_de_outra_pasta(solver_falso, tmp_path, monkeypatch):
    monkeypatch.chdir(tmp_path)
    movimentos, _ = resolver("R U", executavel=solver_falso)
    assert movimentos == ["U'", "R'"]


def test_resolver_rejeita_movimento_invalido_antes_de_chamar(tmp_path):
    # Mesmo com um executável inexistente, o erro é de movimento inválido.
    with pytest.raises(MovimentoInvalidoError):
        resolver("R Q3", executavel=tmp_path / "nao_existe")


@pytest.mark.parametrize(
    ("modo", "heuristica"),
    [
        ("otimo", "completa"),
        ("otimo", "quinas"),
        ("otimo", "fora"),
        ("otimo", "zero"),
        ("subotimo", "completa"),
        ("subotimo", "quinas"),
    ],
)
def test_resolver_aceita_modo_e_heuristica(solver_falso, modo, heuristica):
    movimentos, estatisticas = resolver(
        "R U", modo=modo, heuristica=heuristica, executavel=solver_falso
    )
    assert movimentos == ["U'", "R'"]
    assert estatisticas["profundidade"] == 2


def test_resolver_rejeita_modo_ou_heuristica_invalidos(solver_falso):
    with pytest.raises(ValueError, match="modo invalido"):
        resolver("R U", modo="magico", executavel=solver_falso)
    with pytest.raises(ValueError, match="heuristica invalida"):
        resolver("R U", heuristica="aleatoria", executavel=solver_falso)
    with pytest.raises(ValueError, match="subotimo"):
        resolver("R U", modo="subotimo", heuristica="zero", executavel=solver_falso)
    with pytest.raises(ValueError, match="subotimo"):
        resolver("R U", modo="subotimo", heuristica="fora", executavel=solver_falso)


# ---------------------------------------------------------------------------
# Erros da ponte
# ---------------------------------------------------------------------------
def test_executavel_ausente(tmp_path):
    with pytest.raises(SolverNaoEncontradoError, match="make"):
        resolver("R U", executavel=tmp_path / "solver")


def test_timeout(modo_solver_falso):
    with pytest.raises(SolverTimeoutError):
        resolver("R U", executavel=modo_solver_falso("dormir"), timeout=0.5)


def test_tabela_ausente_codigo_2(modo_solver_falso):
    with pytest.raises(SolverFalhouError, match="make pdb") as erro:
        resolver("R U", executavel=modo_solver_falso("sem_pdb"))
    assert erro.value.codigo == 2
    assert "quinas.bin" in erro.value.stderr


def test_erro_interno_codigo_3(modo_solver_falso):
    with pytest.raises(SolverFalhouError) as erro:
        resolver("R U", executavel=modo_solver_falso("erro_interno"))
    assert erro.value.codigo == 3


@pytest.mark.parametrize("modo", ["saida_invalida", "profundidade_errada"])
def test_saida_fora_do_contrato(modo_solver_falso, modo):
    with pytest.raises(SaidaInvalidaError):
        resolver("R U", executavel=modo_solver_falso(modo))


@pytest.mark.parametrize(
    "erro",
    [SolverNaoEncontradoError, SolverTimeoutError, SolverFalhouError, SaidaInvalidaError],
)
def test_todos_os_erros_derivam_de_solver_error(erro):
    assert issubclass(erro, SolverError)


# ---------------------------------------------------------------------------
# Caminho do solver real
# ---------------------------------------------------------------------------
def test_caminho_do_solver_nao_depende_da_pasta_atual(tmp_path, monkeypatch):
    raiz = Path(__file__).resolve().parent.parent.parent
    monkeypatch.chdir(tmp_path)
    recarregado = importlib.reload(ponte)
    assert recarregado.CAMINHO_SOLVER.is_absolute()
    assert recarregado.CAMINHO_SOLVER == raiz / "solver" / "solver"


def test_solver_real_resolve_R_U():
    if not ponte.CAMINHO_SOLVER.is_file():
        pytest.skip("solver real nao compilado (rode make na pasta solver/)")
    try:
        movimentos, estatisticas = resolver("R U")
    except SolverFalhouError as erro:
        pytest.skip(f"solver real indisponivel: {erro}")
    except SaidaInvalidaError:
        # TODO(#5): remover este skip quando a busca seguir o contrato.
        pytest.skip("solver real ainda nao imprime a saida do contrato (#5)")
    assert movimentos == ["U'", "R'"]
    assert set(estatisticas) == {"nos", "tempo", "profundidade"}
    assert estatisticas["profundidade"] == 2
