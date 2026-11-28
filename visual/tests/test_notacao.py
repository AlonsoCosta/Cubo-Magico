import random

import pytest

from notacao import (
    FACES,
    MOVIMENTOS_VALIDOS,
    MovimentoInvalidoError,
    face_do_movimento,
    gerar_embaralhamento,
    inverter_movimento,
    inverter_sequencia,
    lista_para_texto,
    texto_para_lista,
    validar_movimento,
)


# ---------------------------------------------------------------------------
# Movimentos válidos
# ---------------------------------------------------------------------------
def test_existem_18_movimentos_validos():
    assert len(MOVIMENTOS_VALIDOS) == 18
    assert len(set(MOVIMENTOS_VALIDOS)) == 18


def test_ordem_canonica_igual_ao_cpp():
    # face = m // 3 (U R F D L B), tipo = m % 3 (X, X2, X')
    assert MOVIMENTOS_VALIDOS[:3] == ("U", "U2", "U'")
    assert MOVIMENTOS_VALIDOS[3] == "R"
    assert MOVIMENTOS_VALIDOS[-1] == "B'"


@pytest.mark.parametrize("movimento", MOVIMENTOS_VALIDOS)
def test_aceita_cada_movimento_valido(movimento):
    assert validar_movimento(movimento) == movimento


@pytest.mark.parametrize("token", ["Q3", "r", "R3", "U''", "", "RU", "u", "R 2", "2R"])
def test_rejeita_movimento_invalido(token):
    with pytest.raises(MovimentoInvalidoError):
        validar_movimento(token)


def test_erro_de_movimento_e_value_error():
    with pytest.raises(ValueError, match='movimento invalido "Q3"'):
        validar_movimento("Q3")


def test_face_do_movimento():
    assert face_do_movimento("R'") == "R"
    assert face_do_movimento("U2") == "U"
    assert face_do_movimento("F") == "F"


# ---------------------------------------------------------------------------
# Conversão texto <-> lista
# ---------------------------------------------------------------------------
def test_texto_para_lista():
    assert texto_para_lista("R U F' L2") == ["R", "U", "F'", "L2"]


@pytest.mark.parametrize("texto", ["", "   ", "\n", " \t "])
def test_texto_vazio_vira_lista_vazia(texto):
    assert texto_para_lista(texto) == []


def test_texto_com_espacos_extras():
    assert texto_para_lista("  R   U\tF'  ") == ["R", "U", "F'"]


@pytest.mark.parametrize("texto", ["Q3", "R Q3 U", "r", "R3", "U''", "R U F'2"])
def test_texto_com_movimento_invalido(texto):
    with pytest.raises(MovimentoInvalidoError):
        texto_para_lista(texto)


def test_lista_para_texto():
    assert lista_para_texto(["R", "U", "F'"]) == "R U F'"
    assert lista_para_texto([]) == ""


def test_lista_para_texto_rejeita_invalido():
    with pytest.raises(MovimentoInvalidoError):
        lista_para_texto(["R", "Q3"])


def test_ida_e_volta_texto_lista():
    texto = "R U F' L2 D' B2"
    assert lista_para_texto(texto_para_lista(texto)) == texto


# ---------------------------------------------------------------------------
# Inversão
# ---------------------------------------------------------------------------
@pytest.mark.parametrize(
    ("movimento", "inverso"),
    [("R", "R'"), ("R'", "R"), ("R2", "R2"), ("U", "U'"), ("B'", "B"), ("D2", "D2")],
)
def test_inverter_movimento(movimento, inverso):
    assert inverter_movimento(movimento) == inverso


def test_inverso_de_R_U_F_linha():
    assert inverter_sequencia(["R", "U", "F'"]) == ["F", "U'", "R'"]


def test_inverso_da_sequencia_vazia():
    assert inverter_sequencia([]) == []


def test_inverter_nao_altera_a_lista_original():
    original = ["R", "U", "F'"]
    inverter_sequencia(original)
    assert original == ["R", "U", "F'"]


def test_inverso_do_inverso_e_a_original():
    rng = random.Random(123)
    for _ in range(500):
        sequencia = [rng.choice(MOVIMENTOS_VALIDOS) for _ in range(rng.randint(0, 30))]
        assert inverter_sequencia(inverter_sequencia(sequencia)) == sequencia


def test_inverter_rejeita_invalido():
    with pytest.raises(MovimentoInvalidoError):
        inverter_sequencia(["R", "X"])


# ---------------------------------------------------------------------------
# Embaralhamento
# ---------------------------------------------------------------------------
@pytest.mark.parametrize("n", [0, 1, 2, 20, 100])
def test_embaralhamento_tem_n_movimentos_validos(n):
    embaralhamento = gerar_embaralhamento(n)
    assert len(embaralhamento) == n
    assert all(m in MOVIMENTOS_VALIDOS for m in embaralhamento)


def test_embaralhamento_nunca_gira_a_mesma_face_duas_vezes_seguidas():
    rng = random.Random(42)
    for _ in range(2000):
        embaralhamento = gerar_embaralhamento(25, rng)
        for anterior, atual in zip(embaralhamento, embaralhamento[1:]):
            assert anterior[0] != atual[0], embaralhamento


def test_embaralhamento_usa_todas_as_faces_e_tipos():
    embaralhamento = gerar_embaralhamento(2000, random.Random(7))
    assert {m[0] for m in embaralhamento} == set(FACES)
    assert set(embaralhamento) == set(MOVIMENTOS_VALIDOS)


def test_embaralhamento_com_semente_e_reproduzivel():
    assert gerar_embaralhamento(20, random.Random(5)) == gerar_embaralhamento(20, random.Random(5))


def test_embaralhamento_negativo_da_erro():
    with pytest.raises(ValueError):
        gerar_embaralhamento(-1)
