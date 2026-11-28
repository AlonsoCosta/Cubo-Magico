"""Notação dos movimentos do cubo: validação, conversão, inversão e embaralhamento.

Este módulo não depende do C++ nem do VPython. Segue a notação do CONTRATO.md:

- 6 faces: U, R, F, D, L, B
- 3 tipos de giro: ``X`` (90° horário), ``X2`` (180°) e ``X'`` (90° anti-horário)

Total: 18 movimentos válidos. Qualquer outro token (``Q3``, ``r``, ``R3``,
``U''``...) é rejeitado com :class:`MovimentoInvalidoError`.
"""

from __future__ import annotations

import random
from collections.abc import Iterable

# Mesma ordem canônica do C++ (movimentos.hpp): face = m // 3, tipo = m % 3.
FACES: tuple[str, ...] = ("U", "R", "F", "D", "L", "B")
SUFIXOS: tuple[str, ...] = ("", "2", "'")

MOVIMENTOS_VALIDOS: tuple[str, ...] = tuple(face + sufixo for face in FACES for sufixo in SUFIXOS)
_CONJUNTO_VALIDOS: frozenset[str] = frozenset(MOVIMENTOS_VALIDOS)


class MovimentoInvalidoError(ValueError):
    """Um token não é um dos 18 movimentos válidos."""


# ---------------------------------------------------------------------------
# Validação e conversão texto <-> lista
# ---------------------------------------------------------------------------
def validar_movimento(movimento: str) -> str:
    """Devolve o próprio movimento se for válido; senão, levanta MovimentoInvalidoError."""
    if movimento not in _CONJUNTO_VALIDOS:
        raise MovimentoInvalidoError(f'movimento invalido "{movimento}"')
    return movimento


def texto_para_lista(texto: str) -> list[str]:
    """Converte ``"R U F'"`` em ``["R", "U", "F'"]``.

    Espaços extras são ignorados; texto vazio (ou só espaços) vira ``[]``.
    """
    return [validar_movimento(token) for token in texto.split()]


def lista_para_texto(movimentos: Iterable[str]) -> str:
    """Converte ``["R", "U", "F'"]`` em ``"R U F'"`` (um espaço entre movimentos)."""
    return " ".join(validar_movimento(m) for m in movimentos)


def face_do_movimento(movimento: str) -> str:
    """Face girada pelo movimento: ``"R'"`` -> ``"R"``."""
    return validar_movimento(movimento)[0]


# ---------------------------------------------------------------------------
# Inversão
# ---------------------------------------------------------------------------
def inverter_movimento(movimento: str) -> str:
    """Inverso de um movimento: ``X`` <-> ``X'``; ``X2`` é o inverso de si mesmo."""
    validar_movimento(movimento)
    face, sufixo = movimento[0], movimento[1:]
    if sufixo == "":
        return face + "'"
    if sufixo == "'":
        return face
    return movimento  # X2


def inverter_sequencia(movimentos: Iterable[str]) -> list[str]:
    """Sequência que desfaz ``movimentos``: de trás para frente, invertendo cada um.

    Ex.: ``["R", "U", "F'"]`` -> ``["F", "U'", "R'"]``.
    """
    return [inverter_movimento(m) for m in reversed(list(movimentos))]


# ---------------------------------------------------------------------------
# Embaralhamento
# ---------------------------------------------------------------------------
def gerar_embaralhamento(n: int, rng: random.Random | None = None) -> list[str]:
    """Gera ``n`` movimentos aleatórios sem girar a mesma face duas vezes seguidas.

    Girar a mesma face em seguida (ex.: ``R R'`` ou ``R R2``) desperdiçaria
    movimentos, pois os dois se juntam em um só (ou se anulam).

    ``rng`` permite passar um ``random.Random(semente)`` para resultados
    reproduzíveis (útil nos testes).
    """
    if n < 0:
        raise ValueError("o numero de movimentos nao pode ser negativo")
    rng = rng if rng is not None else random.Random()

    movimentos: list[str] = []
    face_anterior: str | None = None
    for _ in range(n):
        face = rng.choice([f for f in FACES if f != face_anterior])
        movimentos.append(face + rng.choice(SUFIXOS))
        face_anterior = face
    return movimentos
