"""Testes automatizados da interface Web (HTML/CSS/JS) e da API REST em visual/app.py."""

from __future__ import annotations

import json
import threading
import urllib.request

import app
from app import PASTA_WEB, ControladorApp, _criar_servidor_http
from ponte import SolverTimeoutError, resolver


def test_arquivos_estaticos_web_existem_e_usam_google_sans():
    html = (PASTA_WEB / "index.html").read_text(encoding="utf-8")
    css = (PASTA_WEB / "styles.css").read_text(encoding="utf-8")
    js = (PASTA_WEB / "app.js").read_text(encoding="utf-8")

    assert "Google+Sans" in html
    assert "'Google Sans'" in css
    assert 'id="select-modo"' in html
    assert 'id="select-heuristica"' in html
    assert 'id="cube-frame"' in html
    assert "@media (max-width: 1060px)" in css
    assert "/api/resolver" in js


def test_controlador_modo_heuristica_e_auto_ajuste():
    ctrl = ControladorApp(async_resolver=False)
    assert ctrl.modo_busca == "otimo"
    assert ctrl.heuristica_busca == "completa"

    # Selecionar sub-ótimo + busca cega ajusta o modo para ótimo com alerta de aviso
    ctrl.configurar({"modo_busca": "subotimo"})
    assert ctrl.modo_busca == "subotimo"
    snap = ctrl.configurar({"heuristica_busca": "zero"})
    assert snap["heuristica_busca"] == "zero"
    assert snap["modo_busca"] == "otimo"
    assert snap["alerta"]["tipo"] == "warning"

    # Selecionar sub-ótimo estando em busca cega ajusta a heurística para completa
    snap2 = ctrl.configurar({"modo_busca": "subotimo"})
    assert snap2["modo_busca"] == "subotimo"
    assert snap2["heuristica_busca"] == "completa"
    assert snap2["alerta"]["tipo"] == "warning"


def test_controlador_embaralha_gira_resolve_e_reproduz(solver_falso):
    giros_3d: list[str] = []
    resets = 0

    def animar_mock(mov: str, _taxa: int) -> None:
        giros_3d.append(mov)

    def reset_mock() -> None:
        nonlocal resets
        resets += 1

    ctrl = ControladorApp(
        resolver_fn=lambda seq, **kw: resolver(seq, executavel=solver_falso, **kw),
        animar_fn=animar_mock,
        resetar_3d_fn=reset_mock,
        async_resolver=False,
    )

    # Aplica sequência personalizada e valida erro em sequência inválida
    bad = ctrl.solicitar_sequencia("R Q3 U")
    assert bad["alerta"]["tipo"] == "error"

    ctrl.solicitar_sequencia("R U")
    ctrl.processar_passo_principal()
    assert ctrl.embaralhamento == ["R", "U"]
    assert giros_3d == ["R", "U"]

    # Gira manualmente F'
    ctrl.solicitar_giro("F'")
    ctrl.processar_passo_principal()
    assert ctrl.embaralhamento == ["R", "U", "F'"]

    # Resolve e confere solução e alerta de sucesso
    snap = ctrl.solicitar_resolver(modo="otimo", heuristica="completa")
    assert snap["solucao"] == ["F", "U'", "R'"]
    assert snap["alerta"]["tipo"] == "success"
    assert snap["estatisticas"]["profundidade"] == 3

    # Avança um passo, volta um passo e reseta
    ctrl.solicitar_player("proximo")
    ctrl.processar_passo_principal()
    assert ctrl.indice_atual == 1

    ctrl.solicitar_player("anterior")
    ctrl.processar_passo_principal()
    assert ctrl.indice_atual == 0

    ctrl.solicitar_player("resetar")
    ctrl.processar_passo_principal()
    assert resets == 1
    assert ctrl.embaralhamento == []
    assert ctrl.solucao == []
    assert ctrl.alerta["tipo"] == "info"
    assert "restaurado" in ctrl.alerta["titulo"].lower()


def test_controlador_aguarda_cena_3d_e_aplica_viewport():
    redimensionamentos: list[tuple[int, int]] = []
    ctrl = ControladorApp(cena_pronta=False, async_resolver=False)

    # Ações 3D ficam bloqueadas até vincular a cena 3D
    ctrl.solicitar_giro("R")
    ctrl.processar_passo_principal()
    assert ctrl.embaralhamento == []

    # Viewport enviado antes da cena ficar pronta é aplicado ao vincular
    ctrl.solicitar_viewport(820, 615)
    assert redimensionamentos == []

    ctrl.vincular_cena_3d(
        lambda _mov, _taxa: None,
        lambda: None,
        lambda w, h: redimensionamentos.append((w, h)),
    )
    assert ctrl.cena_pronta is True
    assert redimensionamentos == [(820, 615)]

    # Novos redimensionamentos passam pela fila da thread principal
    ctrl.solicitar_viewport(640, 480)
    ctrl.processar_passo_principal()
    assert redimensionamentos == [(820, 615), (640, 480)]


def test_controlador_alerta_timeout():
    def resolver_lento(_seq, **_kw):
        raise SolverTimeoutError("timeout simulado")

    ctrl = ControladorApp(resolver_fn=resolver_lento, async_resolver=False)
    ctrl.solicitar_sequencia("R U")
    ctrl.processar_passo_principal()

    snap = ctrl.solicitar_resolver()
    assert snap["alerta"]["tipo"] == "error"
    assert "Tempo limite" in snap["alerta"]["titulo"]


def test_servidor_http_serve_html_css_js_e_api(solver_falso):
    ctrl = ControladorApp(
        vpython_url="http://localhost:9999/",
        resolver_fn=lambda seq, **kw: resolver(seq, executavel=solver_falso, **kw),
        async_resolver=False,
    )
    servidor, porta = _criar_servidor_http(ctrl, 0)
    thread = threading.Thread(target=servidor.serve_forever, daemon=True)
    thread.start()
    try:
        base = f"http://127.0.0.1:{porta}"

        with urllib.request.urlopen(f"{base}/") as r:
            assert r.status == 200
            assert "text/html" in r.headers["Content-Type"]
            assert "Cubo Mágico 3×3×3" in r.read().decode("utf-8")

        with urllib.request.urlopen(f"{base}/static/styles.css") as r:
            assert r.status == 200
            assert "Google Sans" in r.read().decode("utf-8")

        with urllib.request.urlopen(f"{base}/static/app.js") as r:
            assert r.status == 200
            assert "/api/viewport" in r.read().decode("utf-8")

        with urllib.request.urlopen(f"{base}/api/estado") as r:
            estado = json.loads(r.read().decode("utf-8"))
            assert estado["vpython_url"] == "http://localhost:9999/"
            assert estado["modo_busca"] == "otimo"
            assert estado["cena_pronta"] is True

        req = urllib.request.Request(
            f"{base}/api/config",
            data=json.dumps({"tamanho_embaralhamento": 8, "taxa_animacao": 120}).encode("utf-8"),
            headers={"Content-Type": "application/json"},
            method="POST",
        )
        with urllib.request.urlopen(req) as r:
            atualizado = json.loads(r.read().decode("utf-8"))
            assert atualizado["tamanho_embaralhamento"] == 8
            assert atualizado["taxa_animacao"] == 120

        req_vp = urllib.request.Request(
            f"{base}/api/viewport",
            data=json.dumps({"width": 720, "height": 540}).encode("utf-8"),
            headers={"Content-Type": "application/json"},
            method="POST",
        )
        with urllib.request.urlopen(req_vp) as r:
            assert r.status == 200
            assert json.loads(r.read().decode("utf-8"))["cena_pronta"] is True

        req_seq = urllib.request.Request(
            f"{base}/api/sequencia",
            data=json.dumps({"texto": "R U"}).encode("utf-8"),
            headers={"Content-Type": "application/json"},
            method="POST",
        )
        with urllib.request.urlopen(req_seq) as r:
            assert r.status == 200
        ctrl.processar_passo_principal()

        req_sol = urllib.request.Request(
            f"{base}/api/resolver",
            data=json.dumps({"modo_busca": "otimo", "heuristica_busca": "completa"}).encode("utf-8"),
            headers={"Content-Type": "application/json"},
            method="POST",
        )
        with urllib.request.urlopen(req_sol) as r:
            resolvido = json.loads(r.read().decode("utf-8"))
            assert resolvido["solucao"] == ["U'", "R'"]
            assert resolvido["alerta"]["tipo"] == "success"
    finally:
        servidor.shutdown()
        servidor.server_close()
