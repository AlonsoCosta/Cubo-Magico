"""Experimentos da issue #9: coleta métricas do IDA* para k = 6..14 e gera gráficos.

Uso (a partir da raiz do projeto):
    python3 experimentos/benchmark.py

Gera:
    - experimentos/resultados.csv
    - experimentos/nos_vs_k.png
    - experimentos/tempo_vs_k.png
"""

from __future__ import annotations

import argparse
import csv
import random
import statistics
import subprocess
import sys
from pathlib import Path

import matplotlib.pyplot as plt

PASTA_EXPERIMENTOS = Path(__file__).resolve().parent
RAIZ_PROJETO = PASTA_EXPERIMENTOS.parent
sys.path.insert(0, str(RAIZ_PROJETO / "visual"))

from ponte import CAMINHO_SOLVER, parse_saida  # noqa: E402

FACES = ("U", "D", "F", "B", "R", "L")
MOVIMENTOS = [f"{face}{sufixo}" for face in FACES for sufixo in ("", "'", "2")]

SEMENTE_PADRAO = 2026
K_MIN_PADRAO = 6
K_MAX_PADRAO = 14
CUBOS_POR_K_PADRAO = 20


def gerar_embaralhamento(rng: random.Random, k: int) -> str:
    """Gera k movimentos aleatórios sem repetir a mesma face em sequência."""
    sequencia: list[str] = []
    while len(sequencia) < k:
        mov = rng.choice(MOVIMENTOS)
        if not sequencia or mov[0] != sequencia[-1][0]:
            sequencia.append(mov)
    return " ".join(sequencia)


def executar_solver(
    embaralhamento: str,
    *,
    modo: str = "otimo",
    heuristica: str | None = None,
    timeout: float = 300.0,
) -> tuple[int, int, float]:
    """Executa o binário C++ e devolve (profundidade, nos, tempo_s)."""
    if not CAMINHO_SOLVER.is_file():
        raise FileNotFoundError(
            f"Solver não encontrado em {CAMINHO_SOLVER}. Rode 'make' na pasta solver/."
        )

    cmd = [str(CAMINHO_SOLVER), f"--modo={modo}"]
    if heuristica is not None:
        cmd.append(f"--heuristica={heuristica}")
    cmd.append(embaralhamento)

    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    if proc.returncode != 0:
        raise RuntimeError(
            f"Solver falhou (código {proc.returncode}) para '{embaralhamento}': "
            f"{proc.stderr.strip()}"
        )

    _, stats = parse_saida(proc.stdout)
    return int(stats["profundidade"]), int(stats["nos"]), float(stats["tempo"])


def rodar_experimentos(
    *,
    semente: int,
    k_min: int,
    k_max: int,
    cubos_por_k: int,
    modo: str,
    heuristica: str | None,
) -> list[dict[str, object]]:
    """Executa o benchmark para k in [k_min, k_max] com semente fixa."""
    rng = random.Random(semente)
    resultados: list[dict[str, object]] = []

    for k in range(k_min, k_max + 1):
        for indice in range(1, cubos_por_k + 1):
            embaralhamento = gerar_embaralhamento(rng, k)
            profundidade, nos, tempo_s = executar_solver(
                embaralhamento, modo=modo, heuristica=heuristica
            )
            resultados.append(
                {
                    "k": k,
                    "indice": indice,
                    "embaralhamento": embaralhamento,
                    "profundidade": profundidade,
                    "nos": nos,
                    "tempo_s": tempo_s,
                }
            )
        nos_k = [int(r["nos"]) for r in resultados if r["k"] == k]
        tempos_k = [float(r["tempo_s"]) for r in resultados if r["k"] == k]
        profs_k = [int(r["profundidade"]) for r in resultados if r["k"] == k]
        print(
            f"k={k:2d} | prof média={statistics.mean(profs_k):5.2f} | "
            f"nós média={statistics.mean(nos_k):10.1f} (mediana={statistics.median(nos_k):9.1f}) | "
            f"tempo médio={statistics.mean(tempos_k):6.4f} s",
            flush=True,
        )

    return resultados


def salvar_csv(resultados: list[dict[str, object]], destino: Path) -> None:
    """Salva os resultados individuais em CSV."""
    campos = ["k", "indice", "embaralhamento", "profundidade", "nos", "tempo_s"]
    with destino.open("w", newline="", encoding="utf-8") as arquivo:
        writer = csv.DictWriter(arquivo, fieldnames=campos)
        writer.writeheader()
        for linha in resultados:
            writer.writerow(
                {
                    **linha,
                    "tempo_s": f"{float(linha['tempo_s']):.4f}",
                }
            )


def gerar_grafico_nos(resultados: list[dict[str, object]], destino: Path) -> None:
    """Gera o gráfico de nós expandidos × k com eixo Y em escala logarítmica."""
    ks = sorted({int(r["k"]) for r in resultados})
    medias = []
    medianas = []
    pontos_x = []
    pontos_y = []

    for k in ks:
        nos_k = [int(r["nos"]) for r in resultados if int(r["k"]) == k]
        medias.append(statistics.mean(nos_k))
        medianas.append(statistics.median(nos_k))
        pontos_x.extend([k] * len(nos_k))
        pontos_y.extend(nos_k)

    fig, ax = plt.subplots(figsize=(8.5, 5.2), dpi=150)
    ax.scatter(
        pontos_x,
        pontos_y,
        color="#4c72b0",
        alpha=0.28,
        s=24,
        label="Execuções individuais (20 por k)",
        zorder=2,
    )
    ax.plot(
        ks,
        medias,
        marker="o",
        linewidth=2.2,
        color="#c44e52",
        label="Média de nós expandidos",
        zorder=4,
    )
    ax.plot(
        ks,
        medianas,
        marker="s",
        linestyle="--",
        linewidth=1.8,
        color="#55a868",
        label="Mediana de nós expandidos",
        zorder=3,
    )

    ax.set_yscale("log")
    ax.set_xticks(ks)
    ax.set_xlabel("Tamanho do embaralhamento (k movimentos)")
    ax.set_ylabel("Nós expandidos (escala logarítmica)")
    ax.set_title("IDA* no Cubo 3×3×3: Nós Expandidos × Tamanho do Embaralhamento")
    ax.grid(True, which="major", linestyle="-", alpha=0.35)
    ax.grid(True, which="minor", linestyle=":", alpha=0.2)
    ax.legend(loc="upper left")

    fig.tight_layout()
    fig.savefig(destino)
    plt.close(fig)


def gerar_grafico_tempo(resultados: list[dict[str, object]], destino: Path) -> None:
    """Gera o gráfico de tempo de busca × k em escala logarítmica."""
    ks = sorted({int(r["k"]) for r in resultados})
    medias = []
    medianas = []

    for k in ks:
        tempos_k = [max(float(r["tempo_s"]), 1e-4) for r in resultados if int(r["k"]) == k]
        medias.append(statistics.mean(tempos_k))
        medianas.append(statistics.median(tempos_k))

    fig, ax = plt.subplots(figsize=(8.5, 5.0), dpi=150)
    ax.plot(ks, medias, marker="o", linewidth=2.2, color="#c44e52", label="Tempo médio (s)")
    ax.plot(
        ks,
        medianas,
        marker="s",
        linestyle="--",
        linewidth=1.8,
        color="#55a868",
        label="Tempo mediano (s)",
    )
    ax.set_yscale("log")
    ax.set_xticks(ks)
    ax.set_xlabel("Tamanho do embaralhamento (k movimentos)")
    ax.set_ylabel("Tempo de busca em segundos (escala log)")
    ax.set_title("IDA* no Cubo 3×3×3: Tempo de Busca × Tamanho do Embaralhamento")
    ax.grid(True, which="major", linestyle="-", alpha=0.35)
    ax.grid(True, which="minor", linestyle=":", alpha=0.2)
    ax.legend(loc="upper left")

    fig.tight_layout()
    fig.savefig(destino)
    plt.close(fig)


def main() -> None:
    parser = argparse.ArgumentParser(description="Benchmark IDA* (issue #9)")
    parser.add_argument("--semente", type=int, default=SEMENTE_PADRAO)
    parser.add_argument("--k-min", type=int, default=K_MIN_PADRAO)
    parser.add_argument("--k-max", type=int, default=K_MAX_PADRAO)
    parser.add_argument("--cubos", type=int, default=CUBOS_POR_K_PADRAO)
    parser.add_argument("--modo", choices=("otimo", "subotimo"), default="otimo")
    parser.add_argument(
        "--heuristica",
        choices=("completa", "quinas", "fora", "zero"),
        default=None,
    )
    args = parser.parse_args()

    resultados = rodar_experimentos(
        semente=args.semente,
        k_min=args.k_min,
        k_max=args.k_max,
        cubos_por_k=args.cubos,
        modo=args.modo,
        heuristica=args.heuristica,
    )

    caminho_csv = PASTA_EXPERIMENTOS / "resultados.csv"
    caminho_nos = PASTA_EXPERIMENTOS / "nos_vs_k.png"
    caminho_tempo = PASTA_EXPERIMENTOS / "tempo_vs_k.png"

    salvar_csv(resultados, caminho_csv)
    gerar_grafico_nos(resultados, caminho_nos)
    gerar_grafico_tempo(resultados, caminho_tempo)

    print(f"\nArquivos gerados:\n- {caminho_csv}\n- {caminho_nos}\n- {caminho_tempo}")


if __name__ == "__main__":
    main()
