"""Ponte entre a interface Python e o resolvedor em C++ (``solver/solver``).

Este é o ÚNICO arquivo Python que sabe que existe um programa em C++. Se um dia
a forma de chamar o resolvedor mudar, só este arquivo precisa mudar.

Contrato (CONTRATO.md, seção 4):

- entrada: ``./solver "<embaralhamento>"`` (um único argumento);
- sucesso (código 0), exatamente duas linhas em stdout::

      <solucao>
      nos=<int> tempo=<float> profundidade=<int>

- erro: mensagem em stderr e código != 0 (1 = entrada inválida,
  2 = tabela data/quinas.bin ausente, > 2 = erro interno).
"""

from __future__ import annotations

import subprocess
import sys
from collections.abc import Iterable
from pathlib import Path

from notacao import MovimentoInvalidoError, lista_para_texto, texto_para_lista

# Caminho montado a partir deste arquivo (visual/ponte.py -> raiz do projeto),
# e não da pasta de onde o Python foi chamado.
RAIZ_PROJETO = Path(__file__).resolve().parent.parent
CAMINHO_SOLVER = RAIZ_PROJETO / "solver" / "solver"

TIMEOUT_PADRAO = 60.0  # segundos

MODOS_VALIDOS: tuple[str, ...] = ("otimo", "subotimo")
HEURISTICAS_VALIDAS: tuple[str, ...] = ("completa", "quinas", "fora", "zero")

Estatisticas = dict[str, int | float]
_CAMPOS_ESTATISTICAS: dict[str, type] = {"nos": int, "tempo": float, "profundidade": int}


# ---------------------------------------------------------------------------
# Erros
# ---------------------------------------------------------------------------
class SolverError(RuntimeError):
    """Erro base de qualquer falha ao obter a solução do C++."""


class SolverNaoEncontradoError(SolverError):
    """O executável do resolvedor não existe (falta compilar com ``make``)."""


class SolverTimeoutError(SolverError):
    """O resolvedor demorou mais que o tempo limite e foi encerrado."""


class SolverFalhouError(SolverError):
    """O resolvedor terminou com código de saída diferente de 0."""

    def __init__(self, mensagem: str, codigo: int, stderr: str) -> None:
        super().__init__(mensagem)
        self.codigo = codigo
        self.stderr = stderr


class SaidaInvalidaError(SolverError):
    """O resolvedor terminou com sucesso, mas a saída não segue o contrato."""


# ---------------------------------------------------------------------------
# Leitura da saída
# ---------------------------------------------------------------------------
def parse_estatisticas(linha: str) -> Estatisticas:
    """Converte ``"nos=123 tempo=0.8 profundidade=2"`` em
    ``{"nos": 123, "tempo": 0.8, "profundidade": 2}``.

    Cada par ``chave=valor`` é separado por espaço; o valor é convertido para o
    tipo esperado do campo (int ou float). Chaves desconhecidas são ignoradas.
    """
    estatisticas: Estatisticas = {}
    for par in linha.split():
        chave, sep, valor = par.partition("=")
        if not sep or not chave:
            raise SaidaInvalidaError(f'estatistica mal formada "{par}" na linha "{linha}"')
        tipo = _CAMPOS_ESTATISTICAS.get(chave)
        if tipo is None:
            continue
        try:
            estatisticas[chave] = tipo(valor)
        except ValueError:
            raise SaidaInvalidaError(
                f'valor invalido para "{chave}": "{valor}" (esperado {tipo.__name__})'
            ) from None

    faltando = [c for c in _CAMPOS_ESTATISTICAS if c not in estatisticas]
    if faltando:
        raise SaidaInvalidaError(f"faltam estatisticas {faltando} na linha \"{linha}\"")
    return estatisticas


def parse_saida(stdout: str) -> tuple[list[str], Estatisticas]:
    """Converte a saída completa do resolvedor em ``(movimentos, estatisticas)``."""
    linhas = stdout.splitlines()
    if len(linhas) < 2:
        raise SaidaInvalidaError(f"esperadas 2 linhas na saida do solver, recebido: {stdout!r}")

    try:
        movimentos = texto_para_lista(linhas[0])
    except MovimentoInvalidoError as erro:
        raise SaidaInvalidaError(f"solucao invalida na saida do solver: {erro}") from None

    estatisticas = parse_estatisticas(linhas[1])
    if estatisticas["profundidade"] != len(movimentos):
        raise SaidaInvalidaError(
            f"profundidade={estatisticas['profundidade']} mas a solucao tem "
            f"{len(movimentos)} movimentos"
        )
    return movimentos, estatisticas


# ---------------------------------------------------------------------------
# Chamada do resolvedor
# ---------------------------------------------------------------------------
def _comando(
    executavel: Path,
    argumento: str,
    *,
    modo: str | None = None,
    heuristica: str | None = None,
) -> list[str]:
    # Scripts Python (ex.: o solver falso dos testes) rodam com o mesmo
    # interpretador atual, sem depender de permissão de execução ou shebang.
    cmd = [sys.executable, str(executavel)] if executavel.suffix == ".py" else [str(executavel)]
    if modo is not None:
        cmd.append(f"--modo={modo}")
    if heuristica is not None:
        cmd.append(f"--heuristica={heuristica}")
    cmd.append(argumento)
    return cmd


def resolver(
    embaralhamento: str | Iterable[str],
    *,
    modo: str | None = None,
    heuristica: str | None = None,
    timeout: float = TIMEOUT_PADRAO,
    executavel: str | Path | None = None,
) -> tuple[list[str], Estatisticas]:
    """Pede ao C++ a solução de um embaralhamento.

    ``embaralhamento`` pode ser texto (``"R U"``) ou lista (``["R", "U"]``).
    ``modo`` aceita ``"otimo"`` ou ``"subotimo"``; ``heuristica`` aceita
    ``"completa"``, ``"quinas"``, ``"fora"`` ou ``"zero"``.
    Devolve ``(lista_de_movimentos, {"nos": int, "tempo": float, "profundidade": int})``.

    Erros (todos derivados de :class:`SolverError`, exceto os de validação):

    - :class:`notacao.MovimentoInvalidoError` - embaralhamento com movimento inválido;
    - :class:`ValueError` - modo ou heurística inválidos / incompatíveis;
    - :class:`SolverNaoEncontradoError` - executável ausente;
    - :class:`SolverTimeoutError` - passou de ``timeout`` segundos;
    - :class:`SolverFalhouError` - código de saída != 0 (mensagem do stderr);
    - :class:`SaidaInvalidaError` - saída fora do contrato.
    """
    if modo is not None and modo not in MODOS_VALIDOS:
        raise ValueError(f'modo invalido "{modo}" (esperado: {", ".join(MODOS_VALIDOS)})')
    if heuristica is not None and heuristica not in HEURISTICAS_VALIDAS:
        raise ValueError(
            f'heuristica invalida "{heuristica}" (esperado: {", ".join(HEURISTICAS_VALIDAS)})'
        )
    if modo == "subotimo" and heuristica in ("fora", "zero"):
        raise ValueError("o modo subotimo precisa da heuristica quinas ou completa")

    if isinstance(embaralhamento, str):
        movimentos = texto_para_lista(embaralhamento)
    else:
        movimentos = list(embaralhamento)
    argumento = lista_para_texto(movimentos)  # também valida cada movimento

    caminho = Path(executavel) if executavel is not None else CAMINHO_SOLVER
    if not caminho.is_file():
        raise SolverNaoEncontradoError(
            f"resolvedor nao encontrado em {caminho}. Compile com \"make\" na pasta solver/."
        )

    try:
        processo = subprocess.run(
            _comando(caminho, argumento, modo=modo, heuristica=heuristica),
            capture_output=True,
            text=True,
            timeout=timeout,
        )
    except subprocess.TimeoutExpired:
        raise SolverTimeoutError(
            f'o resolvedor passou de {timeout:g} s para "{argumento}" e foi interrompido'
        ) from None
    except OSError as erro:  # ex.: arquivo sem permissão de execução
        raise SolverNaoEncontradoError(f"nao foi possivel executar {caminho}: {erro}") from None

    if processo.returncode != 0:
        detalhe = processo.stderr.strip() or "(sem mensagem em stderr)"
        raise SolverFalhouError(
            f"resolvedor terminou com codigo {processo.returncode}: {detalhe}",
            processo.returncode,
            processo.stderr,
        )

    return parse_saida(processo.stdout)
