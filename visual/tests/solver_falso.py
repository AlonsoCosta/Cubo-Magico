#!/usr/bin/env python3
"""Solver FALSO que segue o contrato do ./solver (CONTRATO.md, seção 4).

Serve para testar visual/ponte.py antes do resolvedor real (#5) ficar pronto.
Não resolve nada de verdade: devolve o inverso do embaralhamento (que desfaz
o embaralhamento, mas não é necessariamente a menor solução) e estatísticas
fixas.

Uso: python3 solver_falso.py "<embaralhamento>"

A variável de ambiente SOLVER_FALSO_MODO simula situações de erro:
  (vazia)              resposta normal, código 0
  dormir               demora 30 s (para testar timeout)
  sem_pdb              stderr "rode make pdb" e código 2
  erro_interno         stderr "Erro interno" e código 3
  saida_invalida       código 0, mas stdout fora do contrato
  profundidade_errada  código 0, mas profundidade != número de movimentos
"""

import os
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))  # pasta visual/

from notacao import (  # noqa: E402
    MovimentoInvalidoError,
    inverter_sequencia,
    lista_para_texto,
    texto_para_lista,
)


def main() -> int:
    modo = os.environ.get("SOLVER_FALSO_MODO", "")

    entrada = None
    for arg in sys.argv[1:]:
        if arg.startswith("--modo=") or arg.startswith("--heuristica=") or arg == "--debug":
            continue
        if arg.startswith("--") or entrada is not None:
            print(f'Uso: {sys.argv[0]} [--modo=...] [--heuristica=...] "<embaralhamento>"', file=sys.stderr)
            return 1
        entrada = arg

    if entrada is None:
        print(f'Uso: {sys.argv[0]} "<embaralhamento>"', file=sys.stderr)
        return 1

    try:
        embaralhamento = texto_para_lista(entrada)
    except MovimentoInvalidoError as erro:
        print(f"Erro: {erro}.", file=sys.stderr)
        return 1

    if modo == "dormir":
        time.sleep(30)
    elif modo == "sem_pdb":
        print('Erro: arquivo data/quinas.bin nao encontrado. Rode "make pdb" na pasta solver/.',
              file=sys.stderr)
        return 2
    elif modo == "erro_interno":
        print("Erro interno: falha simulada.", file=sys.stderr)
        return 3
    elif modo == "saida_invalida":
        print("isto nao segue o contrato")
        return 0

    solucao = inverter_sequencia(embaralhamento)
    profundidade = len(solucao) + (1 if modo == "profundidade_errada" else 0)
    print(lista_para_texto(solucao))
    print(f"nos=42 tempo=0.001 profundidade={profundidade}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
