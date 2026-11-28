"""Configuração compartilhada dos testes da pasta visual/."""

import sys
from pathlib import Path

import pytest

PASTA_TESTES = Path(__file__).resolve().parent
PASTA_VISUAL = PASTA_TESTES.parent

# Permite `import notacao` e `import ponte` rodando o pytest de qualquer pasta.
if str(PASTA_VISUAL) not in sys.path:
    sys.path.insert(0, str(PASTA_VISUAL))


@pytest.fixture
def solver_falso(monkeypatch: pytest.MonkeyPatch) -> Path:
    """Caminho do solver falso, em modo normal."""
    monkeypatch.delenv("SOLVER_FALSO_MODO", raising=False)
    return PASTA_TESTES / "solver_falso.py"


@pytest.fixture
def modo_solver_falso(monkeypatch: pytest.MonkeyPatch, solver_falso: Path):
    """Troca o modo do solver falso: `modo_solver_falso("sem_pdb")`."""

    def trocar(modo: str) -> Path:
        monkeypatch.setenv("SOLVER_FALSO_MODO", modo)
        return solver_falso

    return trocar
