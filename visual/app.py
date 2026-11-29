"""Aplicação Web + Cena 3D do Cubo Mágico 3×3×3 (#8).

Arquitetura limpa e desacoplada:
- **Interface (HTML5/CSS3/JS puro):** arquivos estáticos em ``visual/web/``
  (``index.html``, ``styles.css``, ``app.js``), estilizados com Google Sans e
  design responsivo, servidos por um servidor HTTP local em Python.
- **Cena 3D (VPython):** ``visual/cena.py`` renderiza exclusivamente o cubo 3D
  (sem widgets nativos do VPython), embutido de forma limpa dentro de um
  ``<iframe>`` na página principal.
- **Backend & API REST:** ``ControladorApp`` coordena o estado da sessão,
  valida sequências (``notacao.py``), chama o resolvedor C++ (``ponte.py``) em
  thread dedicada (sem travar a câmera 3D) e enfileira animações para a thread
  principal do VPython.

Uso (a partir da raiz do repositório):
    .venv/bin/python visual/app.py
"""

from __future__ import annotations

import json
import mimetypes
import os
import queue
import socket
import sys
import threading
import time
import webbrowser
from collections.abc import Callable
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any
from urllib.parse import urlparse

# Garante imports locais mesmo quando executado de outra pasta.
_PASTA_VISUAL = Path(__file__).resolve().parent
if str(_PASTA_VISUAL) not in sys.path:
    sys.path.insert(0, str(_PASTA_VISUAL))

from notacao import (  # noqa: E402
    MovimentoInvalidoError,
    gerar_embaralhamento,
    inverter_movimento,
    texto_para_lista,
    validar_movimento,
)
from ponte import (  # noqa: E402
    HEURISTICAS_VALIDAS,
    MODOS_VALIDOS,
    SaidaInvalidaError,
    SolverFalhouError,
    SolverNaoEncontradoError,
    SolverTimeoutError,
    resolver,
)

PASTA_WEB = _PASTA_VISUAL / "web"

# CSS mínimo injetado apenas no iframe do VPython para remover margens/scrollbars
# e combinar o fundo com o palco 3D (#0c111d). Sem <br> (VPython converte <br> em \n).
_CSS_PALCO_VPYTHON = (
    "<style>"
    "html, body { margin: 0 !important; padding: 0 !important; width: 100%; height: 100%; "
    "overflow: hidden !important; background: #0c111d !important; }"
    "#glowscript, .glowscript { margin: 0 !important; padding: 0 !important; width: 100%; height: 100%; "
    "display: flex; flex-direction: column; align-items: center; justify-content: center; "
    "background: #0c111d !important; overflow: hidden !important; }"
    "#glowscript > div:empty, .glowscript-title, .glowscript-caption { display: none !important; }"
    "canvas { display: block !important; margin: 0 !important; }"
    "</style>"
)


def _fmt_inteiro(n: int) -> str:
    return f"{n:,}".replace(",", ".")


def _porta_livre() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return int(s.getsockname()[1])


def _criar_servidor_http(
    controlador: ControladorApp, porta_preferida: int
) -> tuple[ThreadingHTTPServer, int]:
    handler = _criar_handler(controlador)
    try:
        servidor = ThreadingHTTPServer(("127.0.0.1", porta_preferida), handler)
        return servidor, int(servidor.server_address[1])
    except OSError:
        porta = _porta_livre()
        servidor = ThreadingHTTPServer(("127.0.0.1", porta), handler)
        return servidor, int(servidor.server_address[1])


# ---------------------------------------------------------------------------
# Controlador de Estado e Fila de Ações (100% testável sem VPython)
# ---------------------------------------------------------------------------
class ControladorApp:
    """Mantém o estado da interface, valida entradas e coordena C++ + cena 3D."""

    def __init__(
        self,
        *,
        vpython_url: str = "",
        resolver_fn: Callable[..., tuple[list[str], dict[str, int | float]]] = resolver,
        animar_fn: Callable[[str, int], None] | None = None,
        resetar_3d_fn: Callable[[], None] | None = None,
        redimensionar_3d_fn: Callable[[int, int], None] | None = None,
        async_resolver: bool = True,
        cena_pronta: bool = True,
    ) -> None:
        self._lock = threading.Lock()
        self._fila: queue.Queue[tuple[str, Any]] = queue.Queue()
        self._resolver_fn = resolver_fn
        self._animar_fn = animar_fn or (lambda _mov, _taxa: None)
        self._resetar_3d_fn = resetar_3d_fn or (lambda: None)
        self._redimensionar_3d_fn = redimensionar_3d_fn or (lambda _w, _h: None)
        self._async_resolver = async_resolver
        self._viewport_atual: tuple[int, int] | None = None

        self.vpython_url: str = vpython_url
        self.cena_pronta: bool = cena_pronta
        self.embaralhamento: list[str] = []
        self.solucao: list[str] = []
        self.estatisticas: dict[str, int | float] = {}
        self.indice_atual: int = 0
        self.tamanho_embaralhamento: int = 10
        self.taxa_animacao: int = 70
        self.modo_busca: str = "otimo"
        self.heuristica_busca: str = "completa"
        self.animando: bool = False
        self.resolvendo: bool = False
        self.reproduzindo: bool = False
        self.badge: dict[str, str] = (
            {"tipo": "ok", "texto": "Cubo resolvido"}
            if cena_pronta
            else {"tipo": "busy", "texto": "Conectando cena 3D…"}
        )
        self.alerta: dict[str, str] = {
            "tipo": "info",
            "titulo": "Pronto para começar",
            "detalhe": (
                "Escolha o modo de busca, clique em Embaralhar (ou gire faces manualmente) "
                "e depois em Resolver Cubo."
            ),
        }

    def definir_vpython_url(self, url: str) -> None:
        with self._lock:
            self.vpython_url = url

    def vincular_cena_3d(
        self,
        animar_fn: Callable[[str, int], None],
        resetar_3d_fn: Callable[[], None],
        redimensionar_3d_fn: Callable[[int, int], None] | None = None,
    ) -> None:
        pendente: tuple[int, int] | None = None
        with self._lock:
            self._animar_fn = animar_fn
            self._resetar_3d_fn = resetar_3d_fn
            if redimensionar_3d_fn is not None:
                self._redimensionar_3d_fn = redimensionar_3d_fn
            self.cena_pronta = True
            if not self.embaralhamento and not self.animando and not self.resolvendo:
                self._set_badge("ok", "Cubo resolvido")
            pendente = self._viewport_atual
        if pendente is not None:
            self._redimensionar_3d_fn(pendente[0], pendente[1])

    def snapshot(self) -> dict[str, Any]:
        with self._lock:
            return self._snapshot_locked()

    def _set_alerta(self, tipo: str, titulo: str, detalhe: str) -> None:
        self.alerta = {"tipo": tipo, "titulo": titulo, "detalhe": detalhe}

    def _set_badge(self, tipo: str, texto: str) -> None:
        self.badge = {"tipo": tipo, "texto": texto}

    # --- Endpoints lógicos (chamados pela API HTTP) ---
    def configurar(self, payload: dict[str, Any]) -> dict[str, Any]:
        with self._lock:
            modo_novo = payload.get("modo_busca")
            heur_nova = payload.get("heuristica_busca")
            tam_novo = payload.get("tamanho_embaralhamento")
            taxa_nova = payload.get("taxa_animacao")

            if modo_novo is not None:
                if modo_novo not in MODOS_VALIDOS:
                    self._set_alerta("error", "Modo de busca inválido", f'Modo "{modo_novo}" não reconhecido.')
                else:
                    self.modo_busca = modo_novo
                    if self.modo_busca == "subotimo" and self.heuristica_busca in ("fora", "zero"):
                        self.heuristica_busca = "completa"
                        self._set_alerta(
                            "warning",
                            "Heurística ajustada para Completa",
                            "O modo Sub-ótimo (soma) requer uma heurística que separe quinas e arestas (Completa ou Quinas).",
                        )
                    else:
                        rotulo = "Ótimo (IDA*)" if self.modo_busca == "otimo" else "Sub-ótimo (Soma)"
                        self._set_alerta(
                            "info",
                            f"Modo alterado para {rotulo}",
                            "Clique em Resolver Cubo para rodar a busca com a nova configuração.",
                        )

            if heur_nova is not None:
                if heur_nova not in HEURISTICAS_VALIDAS:
                    self._set_alerta("error", "Heurística inválida", f'Heurística "{heur_nova}" não reconhecida.')
                else:
                    self.heuristica_busca = heur_nova
                    if self.modo_busca == "subotimo" and self.heuristica_busca in ("fora", "zero"):
                        self.modo_busca = "otimo"
                        self._set_alerta(
                            "warning",
                            "Modo ajustado para Ótimo",
                            "As heurísticas Peças fora do lugar e Busca cega funcionam exclusivamente no modo Ótimo (IDA*).",
                        )
                    else:
                        self._set_alerta(
                            "info",
                            f"Heurística alterada para {self.heuristica_busca}",
                            "Clique em Resolver Cubo para comparar nós explorados e tempo de busca.",
                        )

            if tam_novo is not None:
                try:
                    n = int(tam_novo)
                except (TypeError, ValueError):
                    self._set_alerta("warning", "Valor inválido", "Informe um número inteiro entre 1 e 30.")
                else:
                    if 1 <= n <= 30:
                        self.tamanho_embaralhamento = n
                    else:
                        self._set_alerta(
                            "warning",
                            "Tamanho fora do intervalo",
                            "Escolha entre 1 e 30 movimentos (recomendado: 6 a 12).",
                        )

            if taxa_nova is not None:
                try:
                    fps = int(taxa_nova)
                except (TypeError, ValueError):
                    pass
                else:
                    self.taxa_animacao = max(20, min(240, fps))

        return self.snapshot()

    def solicitar_embaralhar(self, tamanho: int | None = None) -> dict[str, Any]:
        with self._lock:
            if not self.cena_pronta or self.animando or self.resolvendo:
                return self._snapshot_locked()
            if tamanho is not None:
                try:
                    n = int(tamanho)
                except (TypeError, ValueError):
                    self._set_alerta("warning", "Valor inválido", "Informe um número inteiro entre 1 e 30.")
                    return self._snapshot_locked()
                if not (1 <= n <= 30):
                    self._set_alerta("warning", "Tamanho fora do intervalo", "Escolha entre 1 e 30 movimentos.")
                    return self._snapshot_locked()
                self.tamanho_embaralhamento = n

            self.reproduzindo = False
            self.animando = True
            self._set_badge("busy", "Embaralhando…")
            self._set_alerta(
                "loading",
                "Embaralhando o cubo…",
                f"Aplicando {self.tamanho_embaralhamento} movimentos aleatórios sem repetir faces.",
            )
            self._fila.put(("embaralhar", self.tamanho_embaralhamento))
            return self._snapshot_locked()

    def solicitar_giro(self, movimento: str) -> dict[str, Any]:
        with self._lock:
            if not self.cena_pronta or self.animando or self.resolvendo:
                return self._snapshot_locked()
            try:
                mov = validar_movimento(movimento.strip())
            except MovimentoInvalidoError as err:
                self._set_alerta("error", "Movimento inválido", str(err))
                return self._snapshot_locked()

            self.reproduzindo = False
            self.animando = True
            self._set_badge("busy", f"Girando {mov}…")
            self._fila.put(("giro", mov))
            return self._snapshot_locked()

    def solicitar_sequencia(self, texto: str) -> dict[str, Any]:
        with self._lock:
            if not self.cena_pronta or self.animando or self.resolvendo:
                return self._snapshot_locked()
            try:
                movs = texto_para_lista(texto)
            except MovimentoInvalidoError as err:
                self._set_alerta(
                    "error",
                    "Sequência inválida",
                    f"{err}. Use apenas os 18 símbolos oficiais: U, R, F, D, L, B (com ' ou 2).",
                )
                return self._snapshot_locked()

            if not movs:
                self._set_alerta("warning", "Sequência vazia", "Digite ao menos um movimento (ex.: R U F' L2).")
                return self._snapshot_locked()

            self.reproduzindo = False
            self.animando = True
            self._set_badge("busy", f"Aplicando {len(movs)} movs…")
            self._set_alerta(
                "loading",
                "Aplicando sequência manual…",
                f"Executando {' '.join(movs)} na cena 3D.",
            )
            self._fila.put(("sequencia", movs))
            return self._snapshot_locked()

    def solicitar_resolver(
        self, modo: str | None = None, heuristica: str | None = None
    ) -> dict[str, Any]:
        with self._lock:
            if self.animando or self.resolvendo:
                return self._snapshot_locked()

            if modo in MODOS_VALIDOS:
                self.modo_busca = modo
            if heuristica in HEURISTICAS_VALIDAS:
                self.heuristica_busca = heuristica

            if self.modo_busca == "subotimo" and self.heuristica_busca in ("fora", "zero"):
                self.modo_busca = "otimo"

            if not self.embaralhamento:
                self._set_alerta(
                    "warning",
                    "O cubo já está resolvido",
                    "Embaralhe o cubo ou gire algumas faces manualmente antes de clicar em Resolver.",
                )
                return self._snapshot_locked()

            seq = (
                self.embaralhamento + self.solucao[: self.indice_atual]
                if (self.solucao and self.indice_atual > 0)
                else list(self.embaralhamento)
            )
            modo_exec = self.modo_busca
            heur_exec = self.heuristica_busca

            self.reproduzindo = False
            self.resolvendo = True
            rotulo = "Ótimo" if modo_exec == "otimo" else "Sub-ótimo"
            self._set_badge("busy", "Calculando solução…")
            self._set_alerta(
                "loading",
                "Buscando solução no motor C++…",
                f"Executando IDA* ({rotulo} • heurística {heur_exec}) para {len(seq)} movimentos.",
            )
            snap = self._snapshot_locked()

        if self._async_resolver:
            threading.Thread(
                target=self._executar_resolver_worker,
                args=(seq, modo_exec, heur_exec),
                daemon=True,
            ).start()
            return snap

        self._executar_resolver_worker(seq, modo_exec, heur_exec)
        return self.snapshot()

    def _executar_resolver_worker(
        self, seq: list[str], modo_exec: str, heur_exec: str
    ) -> None:
        rotulo = "Ótimo" if modo_exec == "otimo" else "Sub-ótimo"
        try:
            sol, stats = self._resolver_fn(seq, modo=modo_exec, heuristica=heur_exec)
        except ValueError as err:
            with self._lock:
                self.resolvendo = False
                self._set_badge("warn", f"Embaralhado ({len(self.embaralhamento)} movs)")
                self._set_alerta("warning", "Configuração incompatível", str(err))
            return
        except SolverTimeoutError:
            with self._lock:
                self.resolvendo = False
                self._set_badge("error", "Tempo excedido")
                self._set_alerta(
                    "error",
                    "Tempo limite excedido (60 s)",
                    "A árvore de busca excedeu 60 segundos. Reduza para 6–12 movimentos ou use o modo Ótimo com a heurística Completa.",
                )
            return
        except SolverNaoEncontradoError:
            with self._lock:
                self.resolvendo = False
                self._set_badge("error", "Solver ausente")
                self._set_alerta(
                    "error",
                    "Executável C++ não encontrado",
                    "Compile o motor executando 'make solver' dentro da pasta solver/.",
                )
            return
        except SolverFalhouError as err:
            with self._lock:
                self.resolvendo = False
                self._set_badge("error", "Erro no solver")
                if err.codigo == 2:
                    self._set_alerta(
                        "error",
                        "Pattern Database ausente",
                        "Gere as tabelas na pasta solver/ rodando 'make pdb' e 'make pdb-arestas'.",
                    )
                else:
                    self._set_alerta("error", "Erro retornado pelo resolvedor", str(err))
            return
        except SaidaInvalidaError as err:
            with self._lock:
                self.resolvendo = False
                self._set_badge("error", "Saída inválida")
                self._set_alerta("error", "Resposta fora do contrato", str(err))
            return

        with self._lock:
            self.embaralhamento = list(seq)
            self.solucao = list(sol)
            self.estatisticas = dict(stats)
            self.indice_atual = 0
            self.resolvendo = False

            if not self.solucao:
                self._set_badge("ok", "Cubo resolvido")
                self._set_alerta(
                    "success",
                    "O cubo já está resolvido!",
                    "Os movimentos aplicados se anularam (0 movimentos necessários).",
                )
            else:
                tempo_s = float(stats.get("tempo", 0.0))
                nos_n = _fmt_inteiro(int(stats.get("nos", 0)))
                self._set_badge("ok", f"Solução pronta ({len(self.solucao)} movs)")
                self._set_alerta(
                    "success",
                    f"Solução encontrada: {len(self.solucao)} movimentos",
                    f"Modo {rotulo} ({heur_exec}) em {tempo_s:.4f} s explorando {nos_n} nós. "
                    "Clique em Reproduzir ou use as setas do teclado.",
                )

    def solicitar_player(self, acao: str) -> dict[str, Any]:
        with self._lock:
            if not self.cena_pronta:
                return self._snapshot_locked()
            if acao == "reproduzir":
                if not self.solucao:
                    self._set_alerta(
                        "warning",
                        "Nenhuma solução disponível",
                        "Clique em Resolver Cubo antes de reproduzir.",
                    )
                    return self._snapshot_locked()
                if self.resolvendo or (self.animando and not self.reproduzindo):
                    return self._snapshot_locked()
                if not self.reproduzindo and self.indice_atual >= len(self.solucao):
                    self.animando = True
                    self._fila.put(("inicio_e_tocar", None))
                    self._set_badge("busy", "Reiniciando reprodução…")
                    return self._snapshot_locked()
                self.reproduzindo = not self.reproduzindo
                if self.reproduzindo:
                    self._set_badge("busy", "Reproduzindo solução…")
                else:
                    self._set_badge("warn", f"Pausado ({self.indice_atual}/{len(self.solucao)})")
                return self._snapshot_locked()

            if self.animando or self.resolvendo:
                return self._snapshot_locked()

            if acao == "resetar":
                self.reproduzindo = False
                self.animando = True
                self._fila.put(("resetar", None))
            elif acao == "proximo" and self.solucao and self.indice_atual < len(self.solucao):
                self.reproduzindo = False
                self.animando = True
                self._fila.put(("proximo", None))
            elif acao == "anterior" and self.solucao and self.indice_atual > 0:
                self.reproduzindo = False
                self.animando = True
                self._fila.put(("anterior", None))
            elif acao == "inicio" and self.solucao and self.indice_atual > 0:
                self.reproduzindo = False
                self.animando = True
                self._fila.put(("inicio", None))

            return self._snapshot_locked()

    def solicitar_viewport(self, width: Any, height: Any) -> dict[str, Any]:
        try:
            w = max(260, min(1600, int(round(float(width)))))
            h = max(240, min(1200, int(round(float(height)))))
        except (TypeError, ValueError):
            return self.snapshot()

        with self._lock:
            if self._viewport_atual != (w, h):
                self._viewport_atual = (w, h)
                if self.cena_pronta:
                    self._fila.put(("viewport", (w, h)))
            return self._snapshot_locked()

    def _snapshot_locked(self) -> dict[str, Any]:
        return {
            "vpython_url": self.vpython_url,
            "cena_pronta": self.cena_pronta,
            "embaralhamento": list(self.embaralhamento),
            "solucao": list(self.solucao),
            "estatisticas": dict(self.estatisticas),
            "indice_atual": self.indice_atual,
            "tamanho_embaralhamento": self.tamanho_embaralhamento,
            "taxa_animacao": self.taxa_animacao,
            "modo_busca": self.modo_busca,
            "heuristica_busca": self.heuristica_busca,
            "animando": self.animando,
            "resolvendo": self.resolvendo,
            "reproduzindo": self.reproduzindo,
            "badge": dict(self.badge),
            "alerta": dict(self.alerta),
        }

    # --- Execução na thread principal (dona da cena VPython) ---
    def processar_passo_principal(self) -> None:
        while not self._fila.empty():
            acao, valor = self._fila.get_nowait()
            if acao == "viewport":
                w, h = valor
                self._redimensionar_3d_fn(int(w), int(h))
            elif acao == "embaralhar":
                self._exec_embaralhar(int(valor))
            elif acao == "giro":
                self._exec_giro(str(valor))
            elif acao == "sequencia":
                self._exec_sequencia(list(valor))
            elif acao == "resetar":
                self._exec_resetar()
            elif acao == "proximo":
                self._exec_proximo()
            elif acao == "anterior":
                self._exec_anterior()
            elif acao == "inicio":
                self._exec_inicio(tocar_depois=False)
            elif acao == "inicio_e_tocar":
                self._exec_inicio(tocar_depois=True)

        # Reprodução contínua
        precisa_proximo = False
        with self._lock:
            if self.reproduzindo and not self.animando and not self.resolvendo:
                if self.solucao and self.indice_atual < len(self.solucao):
                    self.animando = True
                    precisa_proximo = True
                else:
                    self.reproduzindo = False
        if precisa_proximo:
            self._exec_proximo()

    def _exec_resetar(self) -> None:
        self._resetar_3d_fn()
        with self._lock:
            self.embaralhamento = []
            self.solucao = []
            self.estatisticas = {}
            self.indice_atual = 0
            self.reproduzindo = False
            self.animando = False
            self._set_badge("ok", "Cubo resolvido")
            self._set_alerta(
                "info",
                "Cubo restaurado",
                "Todas as peças voltaram ao estado resolvido. Embaralhe ou gire faces manualmente.",
            )

    def _exec_embaralhar(self, n: int) -> None:
        movs = gerar_embaralhamento(n)
        self._resetar_3d_fn()
        with self._lock:
            self.embaralhamento = list(movs)
            self.solucao = []
            self.estatisticas = {}
            self.indice_atual = 0

        for mov in movs:
            self._animar_fn(mov, 140)

        with self._lock:
            self.animando = False
            self._set_badge("warn", f"Embaralhado ({len(movs)} movs)")
            extra = (
                " Acima de 13 movimentos a busca ótima pode demorar mais."
                if len(movs) >= 14
                else ""
            )
            self._set_alerta(
                "success",
                f"Cubo embaralhado ({len(movs)} movimentos)",
                "Pronto! Selecione o modo/heurística desejado e clique em Resolver Cubo." + extra,
            )

    def _exec_giro(self, mov: str) -> None:
        with self._lock:
            if self.solucao and self.indice_atual > 0:
                self.embaralhamento = self.embaralhamento + self.solucao[: self.indice_atual]
            self.solucao = []
            self.estatisticas = {}
            self.indice_atual = 0
            taxa = max(self.taxa_animacao, 90)

        self._animar_fn(mov, taxa)

        with self._lock:
            self.embaralhamento.append(mov)
            total = len(self.embaralhamento)
            self.animando = False
            self._set_badge("warn", f"Embaralhado ({total} movs)")
            self._set_alerta(
                "info",
                f"Movimento {mov} aplicado",
                f"Sequência atual com {total} movimento(s). Continue girando ou clique em Resolver Cubo.",
            )

    def _exec_sequencia(self, movs: list[str]) -> None:
        with self._lock:
            if self.solucao and self.indice_atual > 0:
                self.embaralhamento = self.embaralhamento + self.solucao[: self.indice_atual]
            self.solucao = []
            self.estatisticas = {}
            self.indice_atual = 0

        for mov in movs:
            self._animar_fn(mov, 130)

        with self._lock:
            self.embaralhamento.extend(movs)
            total = len(self.embaralhamento)
            self.animando = False
            self._set_badge("warn", f"Embaralhado ({total} movs)")
            self._set_alerta(
                "success",
                f"{len(movs)} movimento(s) aplicado(s)",
                f"Total acumulado: {total} movimento(s). Clique em Resolver Cubo para encontrar a solução.",
            )

    def _exec_proximo(self) -> None:
        with self._lock:
            if not self.solucao or self.indice_atual >= len(self.solucao):
                self.animando = False
                self.reproduzindo = False
                return
            mov = self.solucao[self.indice_atual]
            passo = self.indice_atual + 1
            total = len(self.solucao)
            taxa = self.taxa_animacao
            self._set_badge("busy", f"Passo {passo}/{total}: {mov}")

        self._animar_fn(mov, taxa)

        with self._lock:
            self.indice_atual += 1
            self.animando = False
            if self.indice_atual >= len(self.solucao):
                self.reproduzindo = False
                self._set_badge("ok", "Cubo resolvido!")
                self._set_alerta(
                    "success",
                    "Cubo resolvido com sucesso!",
                    f"Todos os {len(self.solucao)} movimentos da solução foram concluídos. "
                    "Use o botão ⏮ para assistir novamente.",
                )
            elif not self.reproduzindo:
                self._set_badge("warn", f"Passo {self.indice_atual}/{len(self.solucao)}")

    def _exec_anterior(self) -> None:
        with self._lock:
            if not self.solucao or self.indice_atual <= 0:
                self.animando = False
                return
            self.indice_atual -= 1
            inv = inverter_movimento(self.solucao[self.indice_atual])
            taxa = self.taxa_animacao
            self._set_badge("busy", f"Desfazendo ({inv})…")

        self._animar_fn(inv, taxa)

        with self._lock:
            self.animando = False
            self._set_badge("warn", f"Passo {self.indice_atual}/{len(self.solucao)}")

    def _exec_inicio(self, *, tocar_depois: bool) -> None:
        with self._lock:
            passos = list(reversed(self.solucao[: self.indice_atual]))
            self._set_badge("busy", "Rebobinando…")

        for mov in passos:
            self._animar_fn(inverter_movimento(mov), 220)

        with self._lock:
            self.indice_atual = 0
            self.animando = False
            if tocar_depois:
                self.reproduzindo = True
                self._set_badge("busy", "Reproduzindo solução…")
            else:
                self._set_badge("ok", f"Solução pronta ({len(self.solucao)} movs)")
                self._set_alerta(
                    "info",
                    "Animação reiniciada",
                    "O cubo voltou ao início da solução. Clique em Reproduzir para assistir novamente.",
                )


# ---------------------------------------------------------------------------
# Servidor HTTP (HTML/CSS/JS estáticos + API JSON)
# ---------------------------------------------------------------------------
def _criar_handler(controlador: ControladorApp) -> type[BaseHTTPRequestHandler]:
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, format: str, *args: object) -> None:  # noqa: A002
            return  # mantém o terminal limpo

        def _enviar_json(self, dados: dict[str, Any], status: int = HTTPStatus.OK) -> None:
            corpo = json.dumps(dados, ensure_ascii=False).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(corpo)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(corpo)

        def _enviar_arquivo(self, caminho: Path) -> None:
            if not caminho.is_file():
                self.send_error(HTTPStatus.NOT_FOUND)
                return
            mime, _ = mimetypes.guess_type(str(caminho))
            tipo = mime or "application/octet-stream"
            if tipo.startswith(("text/", "application/javascript")):
                tipo += "; charset=utf-8"
            conteudo = caminho.read_bytes()
            self.send_response(HTTPStatus.OK)
            self.send_header("Content-Type", tipo)
            self.send_header("Content-Length", str(len(conteudo)))
            self.send_header("Cache-Control", "no-cache")
            self.end_headers()
            self.wfile.write(conteudo)

        def _ler_json(self) -> dict[str, Any]:
            tamanho = int(self.headers.get("Content-Length", "0"))
            if tamanho <= 0:
                return {}
            bruto = self.rfile.read(tamanho)
            try:
                dado = json.loads(bruto.decode("utf-8"))
                return dado if isinstance(dado, dict) else {}
            except (UnicodeDecodeError, json.JSONDecodeError):
                return {}

        def do_GET(self) -> None:
            rota = urlparse(self.path).path
            if rota == "/" or rota == "/index.html":
                self._enviar_arquivo(PASTA_WEB / "index.html")
            elif rota.startswith("/static/"):
                rel = rota.removeprefix("/static/")
                alvo = (PASTA_WEB / rel).resolve()
                if PASTA_WEB.resolve() not in alvo.parents:
                    self.send_error(HTTPStatus.FORBIDDEN)
                    return
                self._enviar_arquivo(alvo)
            elif rota == "/api/estado":
                self._enviar_json(controlador.snapshot())
            else:
                self.send_error(HTTPStatus.NOT_FOUND)

        def do_POST(self) -> None:
            rota = urlparse(self.path).path
            payload = self._ler_json()

            if rota == "/api/config":
                self._enviar_json(controlador.configurar(payload))
            elif rota == "/api/embaralhar":
                self._enviar_json(controlador.solicitar_embaralhar(payload.get("tamanho")))
            elif rota == "/api/resolver":
                self._enviar_json(
                    controlador.solicitar_resolver(
                        modo=payload.get("modo_busca"),
                        heuristica=payload.get("heuristica_busca"),
                    )
                )
            elif rota == "/api/girar":
                self._enviar_json(controlador.solicitar_giro(str(payload.get("movimento", ""))))
            elif rota == "/api/sequencia":
                self._enviar_json(controlador.solicitar_sequencia(str(payload.get("texto", ""))))
            elif rota == "/api/player":
                self._enviar_json(controlador.solicitar_player(str(payload.get("acao", ""))))
            elif rota == "/api/viewport":
                self._enviar_json(
                    controlador.solicitar_viewport(payload.get("width"), payload.get("height"))
                )
            else:
                self._enviar_json({"erro": "rota nao encontrada"}, status=HTTPStatus.NOT_FOUND)

    return Handler


def _aguardar_vpython_pronto(
    porta_vpython: int,
    controlador: ControladorApp,
    url_ui: str,
    abrir_navegador: bool,
) -> None:
    """Aguarda o servidor HTTP/WS do VPython aceitar conexões antes de expor o iframe."""
    for _ in range(400):  # até ~20s
        try:
            with socket.create_connection(("127.0.0.1", porta_vpython), timeout=0.15):
                break
        except OSError:
            time.sleep(0.05)
    # Pequena folga para a thread do WebSocket iniciar logo após o HTTPServer.
    time.sleep(0.15)
    controlador.definir_vpython_url(f"http://localhost:{porta_vpython}/")
    if abrir_navegador:
        webbrowser.open(url_ui)


# ---------------------------------------------------------------------------
# Ponto de entrada principal (sobe servidor web + cena 3D VPython)
# ---------------------------------------------------------------------------
def main() -> None:
    porta_vpython = _porta_livre()
    porta_ui_desejada = int(os.environ.get("CUBO_UI_PORT", "8000"))

    # Impede o VPython de abrir uma aba separada com o canvas cru
    os.environ["VPYTHON_NO_LAUNCH_BROWSER"] = "1"
    os.environ["VPYTHON_HTTP_PORT"] = str(porta_vpython)

    controlador = ControladorApp(vpython_url="", cena_pronta=False)
    servidor_ui, porta_ui = _criar_servidor_http(controlador, porta_ui_desejada)
    thread_ui = threading.Thread(target=servidor_ui.serve_forever, daemon=True)
    thread_ui.start()

    url_ui = f"http://localhost:{porta_ui}/"
    print("=" * 62)
    print("  Cubo Mágico 3×3×3 — Interface Web (HTML/CSS) + VPython 3D")
    print(f"  Abra no navegador: {url_ui}")
    print("  Pressione Ctrl+C para encerrar.")
    print("=" * 62, flush=True)

    abrir_navegador = os.environ.get("CUBO_NO_BROWSER", "0") != "1"
    threading.Thread(
        target=_aguardar_vpython_pronto,
        args=(porta_vpython, controlador, url_ui, abrir_navegador),
        daemon=True,
    ).start()

    # Import tardio do VPython (só depois de configurar VPYTHON_HTTP_PORT).
    from vpython import rate, vector  # noqa: E402
    from cena import animar, criar_cena, criar_cubo  # noqa: E402

    cena_3d = criar_cena(
        width=760,
        height=570,
        background=vector(0.047, 0.067, 0.114),  # #0c111d (igual ao palco CSS)
        title=_CSS_PALCO_VPYTHON,
    )
    cubinhos = criar_cubo()
    estado_inicial = [(vector(c.pos), vector(c.axis), vector(c.up)) for c in cubinhos]

    def animar_3d(mov: str, taxa: int) -> None:
        animar(mov, cubinhos, taxa=taxa)

    def resetar_3d() -> None:
        for c, (pos0, axis0, up0) in zip(cubinhos, estado_inicial):
            c.pos = vector(pos0)
            c.axis = vector(axis0)
            c.up = vector(up0)

    def redimensionar_3d(w: int, h: int) -> None:
        cena_3d.width = w
        cena_3d.height = h

    controlador.vincular_cena_3d(animar_3d, resetar_3d, redimensionar_3d)

    try:
        while True:
            rate(30)
            controlador.processar_passo_principal()
    except KeyboardInterrupt:
        print("\nVisualizador encerrado.")
    finally:
        servidor_ui.shutdown()
        servidor_ui.server_close()


if __name__ == "__main__":
    main()
