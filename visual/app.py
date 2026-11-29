"""Interface completa do Cubo Mágico 3×3×3 (#8).

Integra a cena 3D (``cena.py``), a notação (``notacao.py``) e a ponte com o
resolvedor C++ (``ponte.py``) em uma aplicação interativa com VPython.

Layout: duas colunas — canvas 3D à esquerda (scene.align='left') e painel
lateral direito com cards em dark mode injetados via scene.title/caption.

Cards do painel:
- **Configuração / Algoritmo**: tamanho do embaralhamento + botões Embaralhar,
  Resolver e Resetar.
- **Player de Reprodução**: botões ◀ / ▶ / ⏸ e slider de velocidade de animação.
- **Sequências**: embaralhamento e solução passo a passo com destaque no
  movimento atual.
- **Métricas do Solver**: nós explorados, tempo e profundidade.

A trava ``animando`` impede que dois cliques rápidos girem camadas ao mesmo
tempo, garantindo que o estado 3D nunca se perca.
"""

from __future__ import annotations

import queue

from vpython import button, rate, slider, vector, winput, wtext

from cena import animar, criar_cena, criar_cubo
from notacao import gerar_embaralhamento, inverter_movimento, lista_para_texto
from ponte import (
    SaidaInvalidaError,
    SolverFalhouError,
    SolverNaoEncontradoError,
    SolverTimeoutError,
    resolver,
)

# ---------------------------------------------------------------------------
# CSS dark mode injetado no título da cena
# ---------------------------------------------------------------------------
_CSS = """
<style>
  /* ── Reset e base ── */
  body, .glowscript {
    background: #0d1117 !important;
    color: #c9d1d9;
    font-family: 'Inter', 'Segoe UI', system-ui, sans-serif;
    padding: 16px 20px !important;
    box-sizing: border-box;
  }

  /* ── Canvas 3D ── */
  canvas {
    margin-right: 28px !important;
    border-radius: 12px !important;
  }

  /* ── Layout duas colunas ── */
  #panel-lateral {
    display: inline-block;
    vertical-align: top;
    width: 360px;
    box-sizing: border-box;
  }

  /* ── Cards ── */
  .card {
    background: #161b22;
    border: 1px solid #30363d;
    border-radius: 10px;
    padding: 14px 16px;
    margin-bottom: 12px;
    box-shadow: 0 2px 8px rgba(0,0,0,0.4);
  }
  .card-titulo {
    font-size: 0.72em;
    font-weight: 700;
    letter-spacing: 0.08em;
    text-transform: uppercase;
    color: #8b949e;
    margin-bottom: 10px;
    border-bottom: 1px solid #21262d;
    padding-bottom: 6px;
  }

  /* ── Botões VPython (injetados via caption) ── */
  input[type=button], button {
    background: #21262d !important;
    color: #c9d1d9 !important;
    border: 1px solid #30363d !important;
    border-radius: 6px !important;
    padding: 5px 12px !important;
    cursor: pointer !important;
    font-size: 0.88em !important;
    transition: background 0.15s, border-color 0.15s;
    margin: 2px !important;
  }
  input[type=button]:hover, button:hover {
    background: #30363d !important;
    border-color: #58a6ff !important;
  }

  /* ── winput ── */
  input[type=text], input[type=number] {
    background: #0d1117 !important;
    color: #c9d1d9 !important;
    border: 1px solid #30363d !important;
    border-radius: 5px !important;
    padding: 3px 7px !important;
    font-size: 0.88em !important;
  }

  /* ── Slider ── */
  input[type=range] {
    accent-color: #58a6ff;
    width: 160px;
    vertical-align: middle;
  }

  /* ── Badge de movimento atual ── */
  .mov-atual {
    display: inline-block;
    background: #1f6feb;
    color: #fff;
    border-radius: 4px;
    padding: 1px 6px;
    font-weight: 700;
  }
  .mov-feito  { color: #484f58; }
  .mov-futuro { color: #c9d1d9; }

  /* ── Status bar ── */
  .status-bar {
    background: #0d1117;
    border: 1px solid #21262d;
    border-radius: 6px;
    padding: 6px 10px;
    font-size: 0.84em;
    margin-top: 4px;
  }

  /* ── Métricas ── */
  .metrica {
    display: inline-block;
    background: #21262d;
    border-radius: 6px;
    padding: 4px 10px;
    margin: 3px 2px;
    font-size: 0.82em;
    color: #8b949e;
  }
  .metrica b { color: #58a6ff; }
</style>
"""

# ---------------------------------------------------------------------------
# Estado global da interface
# ---------------------------------------------------------------------------
cubinhos: list = []
_estado_inicial: list[tuple[vector, vector, vector]] = []
embaralhamento: list[str] = []
solucao: list[str] = []
estatisticas: dict = {}
indice_atual: int = 0
animando: bool = False
reproduzindo: bool = False
tamanho_embaralhamento: int = 10
taxa_animacao: int = 60          # FPS da animação (controlado pelo slider)

# Fila de ações para executar animações e atualizações apenas na thread principal
# (evita bloquear o handler WebSocket do VPython e disputar o rate() global).
_fila_acoes: queue.Queue[tuple[str, int | None]] = queue.Queue()

# Widgets (inicializados em ``main``).
wt_embaralhamento: wtext | None = None
wt_solucao: wtext | None = None
wt_estatisticas: wtext | None = None
wt_status: wtext | None = None
btn_reproduzir: button | None = None
wi_tamanho: winput | None = None
wt_tamanho_valor: wtext | None = None
wt_velocidade: wtext | None = None


# ---------------------------------------------------------------------------
# Helpers de exibição
# ---------------------------------------------------------------------------
def _html_embaralhamento() -> str:
    if not embaralhamento:
        return "<span style='color:#484f58'>—</span>"
    return " ".join(
        f"<span class='mov-futuro'>{m}</span>" for m in embaralhamento
    )


def _html_solucao() -> str:
    """Monta o texto da solução com o movimento atual em destaque."""
    if not solucao:
        return "<span style='color:#484f58'>—</span>"
    partes: list[str] = []
    for i, mov in enumerate(solucao):
        if i == indice_atual:
            partes.append(f"<span class='mov-atual'>{mov}</span>")
        elif i < indice_atual:
            partes.append(f"<span class='mov-feito'>{mov}</span>")
        else:
            partes.append(f"<span class='mov-futuro'>{mov}</span>")
    return " ".join(partes)


def _html_metricas() -> str:
    if not estatisticas:
        return "<span style='color:#484f58'>—</span>"
    nos = estatisticas.get("nos", "?")
    tempo = estatisticas.get("tempo", 0)
    prof = estatisticas.get("profundidade", "?")
    tempo_str = f"{tempo:.4f}" if isinstance(tempo, float) else str(tempo)
    return (
        f"<span class='metrica'>Nós: <b>{nos}</b></span>"
        f"<span class='metrica'>Tempo: <b>{tempo_str} s</b></span>"
        f"<span class='metrica'>Profundidade: <b>{prof}</b></span>"
    )


def _atualizar_textos() -> None:
    """Atualiza todos os ``wtext`` da interface."""
    if wt_embaralhamento is not None:
        wt_embaralhamento.text = _html_embaralhamento()
    if wt_solucao is not None:
        progresso = f" <span style='color:#8b949e;font-size:0.85em'>({indice_atual}/{len(solucao)})</span>" if solucao else ""
        wt_solucao.text = progresso + " " + _html_solucao()
    if wt_estatisticas is not None:
        wt_estatisticas.text = _html_metricas()


def _definir_status(msg: str, cor: str = "#8b949e") -> None:
    if wt_status is not None:
        wt_status.text = f"<span style='color:{cor}'>{msg}</span>"


# ---------------------------------------------------------------------------
# Resetar cubo 3D (restaurar posição e orientação iniciais)
# ---------------------------------------------------------------------------
def _resetar_cubo() -> None:
    """Restaura todos os cubinhos para o estado inicial resolvido sem recriar objetos."""
    for c, (pos0, axis0, up0) in zip(cubinhos, _estado_inicial):
        c.pos = vector(pos0)
        c.axis = vector(axis0)
        c.up = vector(up0)


def _executar_resetar() -> None:
    """Reseta o cubo para o estado resolvido e limpa toda a sessão."""
    global embaralhamento, solucao, estatisticas, indice_atual, animando, reproduzindo

    if animando:
        return

    reproduzindo = False
    if btn_reproduzir is not None:
        btn_reproduzir.text = "▶ Reproduzir"

    _resetar_cubo()
    embaralhamento = []
    solucao = []
    estatisticas = {}
    indice_atual = 0
    _atualizar_textos()
    _definir_status("Cubo resetado para o estado resolvido.", "#81c784")


# ---------------------------------------------------------------------------
# Execução das ações (sempre na thread principal)
# ---------------------------------------------------------------------------
def _executar_embaralhar() -> None:
    global embaralhamento, solucao, estatisticas, indice_atual, animando, reproduzindo

    if animando:
        return

    reproduzindo = False
    if btn_reproduzir is not None:
        btn_reproduzir.text = "▶ Reproduzir"
    animando = True
    _definir_status("Embaralhando…", "#ffb74d")

    # Sempre parte de um cubo resolvido para manter consistência.
    _resetar_cubo()

    embaralhamento = gerar_embaralhamento(tamanho_embaralhamento)
    solucao = []
    estatisticas = {}
    indice_atual = 0
    _atualizar_textos()

    for mov in embaralhamento:
        animar(mov, cubinhos, taxa=120)

    animando = False
    _definir_status(
        f"Embaralhado com {len(embaralhamento)} movimentos. Clique em Resolver.",
        "#81c784",
    )
    _atualizar_textos()


def _executar_resolver() -> None:
    global solucao, estatisticas, indice_atual, animando

    if animando:
        return
    if not embaralhamento:
        _definir_status("Embaralhe o cubo primeiro.", "#ef5350")
        return

    animando = True
    _definir_status("Resolvendo… aguarde.", "#ffb74d")

    try:
        sol, stats = resolver(embaralhamento)
    except SolverTimeoutError:
        _definir_status(
            "⏱ O resolvedor excedeu o tempo limite. "
            "Tente um embaralhamento menor (8–10 movimentos).",
            "#ef5350",
        )
        animando = False
        return
    except SolverNaoEncontradoError:
        _definir_status(
            '❌ Resolvedor não encontrado. Compile com "make" na pasta solver/.',
            "#ef5350",
        )
        animando = False
        return
    except (SolverFalhouError, SaidaInvalidaError) as e:
        _definir_status(f"❌ Erro do resolvedor: {e}", "#ef5350")
        animando = False
        return

    solucao = sol
    estatisticas = stats
    indice_atual = 0
    animando = False

    _definir_status(
        f"Solução encontrada: {len(solucao)} movimentos. "
        "Use ▶ Reproduzir ou navegue passo a passo.",
        "#81c784",
    )
    _atualizar_textos()


def _executar_proximo() -> None:
    global indice_atual, animando

    if animando:
        return
    if not solucao or indice_atual >= len(solucao):
        return

    animando = True
    animar(solucao[indice_atual], cubinhos, taxa=taxa_animacao)
    indice_atual += 1
    animando = False

    if indice_atual == len(solucao):
        _definir_status("✅ Cubo resolvido!", "#81c784")
    _atualizar_textos()


def _executar_anterior() -> None:
    global indice_atual, animando

    if animando:
        return
    if not solucao or indice_atual <= 0:
        return

    animando = True
    indice_atual -= 1
    animar(inverter_movimento(solucao[indice_atual]), cubinhos, taxa=taxa_animacao)
    animando = False
    _atualizar_textos()


def _alternar_reproducao() -> None:
    global reproduzindo

    if animando and not reproduzindo:
        return

    reproduzindo = not reproduzindo
    if btn_reproduzir is not None:
        btn_reproduzir.text = "⏸ Pausar" if reproduzindo else "▶ Reproduzir"


def _atualizar_tamanho_embaralhamento(valor: int) -> None:
    global tamanho_embaralhamento
    if valor < 1:
        _definir_status("Informe um número de movimentos maior ou igual a 1.", "#ef5350")
        if wi_tamanho is not None:
            wi_tamanho.text = str(tamanho_embaralhamento)
        return
    tamanho_embaralhamento = valor
    if wt_tamanho_valor is not None:
        wt_tamanho_valor.text = f"<b style='color:#58a6ff'>{tamanho_embaralhamento}</b>"


# ---------------------------------------------------------------------------
# Callbacks dos botões (apenas enfileiram para não bloquear o VPython)
# ---------------------------------------------------------------------------
def _cb_embaralhar(_evt: object = None) -> None:
    if not animando:
        _fila_acoes.put(("embaralhar", None))


def _cb_resolver(_evt: object = None) -> None:
    if not animando:
        _fila_acoes.put(("resolver", None))


def _cb_proximo(_evt: object = None) -> None:
    if not animando:
        _fila_acoes.put(("proximo", None))


def _cb_anterior(_evt: object = None) -> None:
    if not animando:
        _fila_acoes.put(("anterior", None))


def _cb_reproduzir(_evt: object = None) -> None:
    _fila_acoes.put(("reproduzir", None))


def _cb_resetar(_evt: object = None) -> None:
    if not animando:
        _fila_acoes.put(("resetar", None))


def _cb_tamanho(evt: object) -> None:
    bruto = getattr(evt, "number", None)
    if bruto is None:
        try:
            bruto = int(str(getattr(evt, "text", "")).strip())
        except ValueError:
            _fila_acoes.put(("tamanho_invalido", None))
            return
    _fila_acoes.put(("tamanho", int(bruto)))


def _cb_velocidade(evt: object) -> None:
    """Atualiza a taxa de animação via slider (20–240 FPS)."""
    global taxa_animacao
    taxa_animacao = int(getattr(evt, "value", taxa_animacao))
    if wt_velocidade is not None:
        wt_velocidade.text = f" <b style='color:#58a6ff'>{taxa_animacao}</b> FPS"


def _processar_fila_acoes() -> None:
    """Executa ações pendentes na thread principal."""
    while not _fila_acoes.empty():
        acao, valor = _fila_acoes.get_nowait()
        if acao == "embaralhar":
            _executar_embaralhar()
        elif acao == "resolver":
            _executar_resolver()
        elif acao == "proximo":
            _executar_proximo()
        elif acao == "anterior":
            _executar_anterior()
        elif acao == "reproduzir":
            _alternar_reproducao()
        elif acao == "resetar":
            _executar_resetar()
        elif acao == "tamanho" and valor is not None:
            _atualizar_tamanho_embaralhamento(valor)
        elif acao == "tamanho_invalido":
            _definir_status("Digite um número inteiro válido para o embaralhamento.", "#ef5350")
            if wi_tamanho is not None:
                wi_tamanho.text = str(tamanho_embaralhamento)


# ---------------------------------------------------------------------------
# Montagem da interface
# ---------------------------------------------------------------------------

# Separador de seção (linha horizontal dentro dos cards)
_HR = "<hr style='border:none;border-top:1px solid #21262d;margin:8px 0'>"


def main() -> None:
    global cubinhos, _estado_inicial
    global wt_embaralhamento, wt_solucao, wt_estatisticas, wt_status
    global btn_reproduzir, wi_tamanho, wt_tamanho_valor, wt_velocidade

    # ── Cena 3D alinhada à esquerda ──────────────────────────────────────────
    scene = criar_cena()
    scene.align = "left"

    # Injeta o CSS dark-mode no título da cena
    scene.title = _CSS

    cubinhos = criar_cubo()
    _estado_inicial = [
        (vector(c.pos), vector(c.axis), vector(c.up))
        for c in cubinhos
    ]

    # Início do painel lateral de controles (à direita da cena 3D)
    scene.append_to_caption("<div id='panel-lateral'>")

    # ── CARD 1 — Configuração / Algoritmo ────────────────────────────────────
    scene.append_to_caption('<div class="card">')
    scene.append_to_caption(
        "<div class='card-titulo'>⚙️ Configuração / Algoritmo</div>"
        "<span style='font-size:0.85em;color:#8b949e'>Movimentos do embaralhamento: </span>"
    )
    wi_tamanho = winput(text=str(tamanho_embaralhamento), width=55, bind=_cb_tamanho)
    wt_tamanho_valor = wtext(
        text=f"<b style='color:#58a6ff'>{tamanho_embaralhamento}</b>"
    )
    scene.append_to_caption("<br><br>")
    button(text="🔀 Embaralhar", bind=_cb_embaralhar)
    scene.append_to_caption(" ")
    button(text="🧩 Resolver", bind=_cb_resolver)
    scene.append_to_caption(" ")
    button(text="🔄 Resetar", bind=_cb_resetar)
    scene.append_to_caption('</div>')

    # ── CARD 2 — Player de Reprodução ────────────────────────────────────────
    scene.append_to_caption('<div class="card">')
    scene.append_to_caption("<div class='card-titulo'>▶ Player de Reprodução</div>")
    button(text="◀ Anterior", bind=_cb_anterior)
    scene.append_to_caption(" ")
    btn_reproduzir = button(text="▶ Reproduzir", bind=_cb_reproduzir)
    scene.append_to_caption(" ")
    button(text="Próximo ▶", bind=_cb_proximo)
    scene.append_to_caption(
        _HR
        + "<span style='font-size:0.82em;color:#8b949e'>Velocidade: </span>"
    )
    slider(
        min=20, max=240, value=taxa_animacao, step=10,
        length=160, bind=_cb_velocidade,
    )
    wt_velocidade = wtext(
        text=f" <b style='color:#58a6ff'>{taxa_animacao}</b> FPS"
    )
    scene.append_to_caption('</div>')

    # ── CARD 3 — Sequências ───────────────────────────────────────────────────
    scene.append_to_caption('<div class="card">')
    scene.append_to_caption(
        "<div class='card-titulo'>🔢 Sequências</div>"
        "<div style='font-size:0.78em;color:#8b949e;margin-bottom:4px'>"
        "Embaralhamento</div>"
        "<div style='font-size:0.84em;line-height:1.6;word-break:break-all'>"
    )
    wt_embaralhamento = wtext(text=_html_embaralhamento())
    scene.append_to_caption(
        "</div>"
        + _HR
        + "<div style='font-size:0.78em;color:#8b949e;margin-bottom:4px'>"
        + "Solução</div>"
        + "<div style='font-size:0.84em;line-height:1.6;word-break:break-all'>"
    )
    wt_solucao = wtext(text=_html_solucao())
    scene.append_to_caption("</div>")
    scene.append_to_caption('</div>')

    # ── CARD 4 — Métricas do Solver ───────────────────────────────────────────
    scene.append_to_caption('<div class="card">')
    scene.append_to_caption("<div class='card-titulo'>📊 Métricas do Solver</div>")
    wt_estatisticas = wtext(text=_html_metricas())
    scene.append_to_caption('</div>')

    # ── Barra de status ───────────────────────────────────────────────────────
    scene.append_to_caption("<div class='status-bar'>")
    wt_status = wtext(text="")
    scene.append_to_caption("</div>")

    # Fecha o painel lateral
    scene.append_to_caption("</div>")

    _definir_status("Pronto. Clique em 🔀 Embaralhar para começar.", "#81c784")

    print("Interface aberta no navegador. Pressione Ctrl+C para encerrar.")

    # ── Loop principal ────────────────────────────────────────────────────────
    try:
        while True:
            rate(30)
            _processar_fila_acoes()

            # Reprodução automática
            if reproduzindo and not animando:
                if solucao and indice_atual < len(solucao):
                    _executar_proximo()
                else:
                    # Chegou ao fim — para a reprodução
                    _alternar_reproducao()
                    if indice_atual == len(solucao) and solucao:
                        _definir_status("✅ Cubo resolvido!", "#81c784")

    except KeyboardInterrupt:
        print("\nVisualizador encerrado.")


if __name__ == "__main__":
    main()
