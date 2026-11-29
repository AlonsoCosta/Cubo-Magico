/* ============================================================================
   Cubo Mágico 3×3×3 — Controlador da Interface Web (HTML/CSS + API Python)
   ============================================================================ */

(() => {
  const STRATEGY_DESCRIPTIONS = {
    "otimo:completa":
      "Garante a <strong>menor solução possível</strong> usando as 3 Pattern Databases (quinas + 2 grupos de 6 arestas). Melhor equilíbrio entre velocidade e otimalidade.",
    "otimo:quinas":
      "Garante a <strong>menor solução possível</strong> usando apenas a Pattern Database das 8 quinas (88M estados). Ideal até ~10–11 movimentos.",
    "otimo:fora":
      "Heurística simples sem tabelas (<code>ceil(peças / 8)</code>). Garante solução ótima, recomendada para até <strong>7–8 movimentos</strong>.",
    "otimo:zero":
      "Busca cega por aprofundamento iterativo (<code>h = 0</code>). Didática para comparar crescimento exponencial; recomendada até <strong>6 movimentos</strong>.",
    "subotimo:completa":
      "Experimento #23: soma <code>quinas + max(arestas)</code> (não-admissível). A solução pode não ser a menor e tende a visitar mais nós no IDA*.",
    "subotimo:quinas":
      "Experimento #23: soma <code>quinas + ceil(arestas / 4)</code> (não-admissível). Útil para comparar comportamento com o modo ótimo.",
  };

  const ALERT_ICONS = {
    info: '<svg class="icon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="10"/><path d="M12 16v-4"/><path d="M12 8h.01"/></svg>',
    success: '<svg class="icon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="10"/><path d="m9 12 2 2 4-4"/></svg>',
    warning: '<svg class="icon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="m21.73 18-8-14a2 2 0 0 0-3.48 0l-8 14A2 2 0 0 0 4 21h16a2 2 0 0 0 1.73-3Z"/><path d="M12 9v4"/><path d="M12 17h.01"/></svg>',
    error: '<svg class="icon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="10"/><path d="m15 9-6 6"/><path d="m9 9 6 6"/></svg>',
    loading: '<div class="spinner"></div>',
  };

  const el = {
    viewport: document.querySelector(".stage-viewport"),
    frame: document.getElementById("cube-frame"),
    loader: document.getElementById("cube-loader"),
    statusPill: document.getElementById("status-pill"),
    statusPillText: document.getElementById("status-pill-text"),
    alertBanner: document.getElementById("alert-banner"),
    alertIcon: document.getElementById("alert-icon"),
    alertTitle: document.getElementById("alert-title"),
    alertDetail: document.getElementById("alert-detail"),
    selectModo: document.getElementById("select-modo"),
    selectHeuristica: document.getElementById("select-heuristica"),
    strategyDesc: document.getElementById("strategy-desc"),
    inputTamanho: document.getElementById("input-tamanho"),
    badgeTamanho: document.getElementById("badge-tamanho"),
    btnMenos: document.getElementById("btn-menos"),
    btnMais: document.getElementById("btn-mais"),
    presetBtns: Array.from(document.querySelectorAll(".preset-btn")),
    btnEmbaralhar: document.getElementById("btn-embaralhar"),
    btnResolver: document.getElementById("btn-resolver"),
    btnResetar: document.getElementById("btn-resetar"),
    manualBtns: Array.from(document.querySelectorAll(".btn-face")),
    formSequencia: document.getElementById("form-sequencia"),
    inputSequencia: document.getElementById("input-sequencia"),
    btnAplicarSeq: document.getElementById("btn-aplicar-seq"),
    btnInicio: document.getElementById("btn-inicio"),
    btnAnterior: document.getElementById("btn-anterior"),
    btnReproduzir: document.getElementById("btn-reproduzir"),
    btnProximo: document.getElementById("btn-proximo"),
    iconPlay: document.getElementById("icon-play"),
    iconPause: document.getElementById("icon-pause"),
    labelReproduzir: document.getElementById("label-reproduzir"),
    playerStepLabel: document.getElementById("player-step-label"),
    progressFill: document.getElementById("progress-fill"),
    sliderVelocidade: document.getElementById("slider-velocidade"),
    fpsBadge: document.getElementById("fps-badge"),
    seqEmbaralhamento: document.getElementById("seq-embaralhamento"),
    seqSolucao: document.getElementById("seq-solucao"),
    countEmb: document.getElementById("count-emb"),
    countSol: document.getElementById("count-sol"),
    btnCopiar: document.getElementById("btn-copiar"),
    metricNos: document.getElementById("metric-nos"),
    metricTempo: document.getElementById("metric-tempo"),
    metricProf: document.getElementById("metric-prof"),
    metricRate: document.getElementById("metric-rate"),
  };

  let ultimoEstado = null;
  let iframeIniciado = false;
  let iframeCarregado = false;
  let pollTimer = null;
  let resizeTimer = null;
  let ultimoViewport = "";

  function fmtInt(n) {
    return Number(n).toLocaleString("pt-BR");
  }

  function atualizarLoader(cenaPronta) {
    if (iframeCarregado && cenaPronta) {
      el.loader.classList.add("loaded");
    } else {
      el.loader.classList.remove("loaded");
    }
  }

  async function enviarViewport() {
    if (!el.viewport) return;
    const rect = el.viewport.getBoundingClientRect();
    const width = Math.round(rect.width);
    const height = Math.round(rect.height);
    if (width < 100 || height < 100) return;
    const chave = `${width}x${height}`;
    if (chave === ultimoViewport) return;
    ultimoViewport = chave;
    try {
      await api("/api/viewport", "POST", { width, height });
    } catch {
      /* tenta novamente no próximo resize */
      ultimoViewport = "";
    }
  }

  function agendarViewport() {
    if (resizeTimer) clearTimeout(resizeTimer);
    resizeTimer = setTimeout(enviarViewport, 140);
  }

  async function api(url, method = "GET", body = null) {
    const opts = { method, headers: {} };
    if (body !== null) {
      opts.headers["Content-Type"] = "application/json";
      opts.body = JSON.stringify(body);
    }
    const resp = await fetch(url, opts);
    const data = await resp.json();
    if (!resp.ok && !data.alerta) {
      throw new Error(data.erro || `Erro HTTP ${resp.status}`);
    }
    return data;
  }

  function renderStrategyDesc(modo, heuristica) {
    const key = `${modo}:${heuristica}`;
    el.strategyDesc.innerHTML =
      STRATEGY_DESCRIPTIONS[key] || "Configuração selecionada para o resolvedor IDA*.";
  }

  function renderAlert(alerta) {
    if (!alerta) return;
    const tipo = alerta.tipo || "info";
    el.alertBanner.className = `alert alert-${tipo}`;
    el.alertIcon.innerHTML = ALERT_ICONS[tipo] || ALERT_ICONS.info;
    el.alertTitle.textContent = alerta.titulo || "";
    el.alertDetail.textContent = alerta.detalhe || "";
  }

  function renderStatusPill(badge) {
    if (!badge) return;
    el.statusPill.className = `status-pill status-${badge.tipo || "ok"}`;
    el.statusPillText.textContent = badge.texto || "Cubo resolvido";
  }

  function renderSequences(state) {
    const emb = state.embaralhamento || [];
    const sol = state.solucao || [];
    const idx = state.indice_atual || 0;

    el.countEmb.textContent = `${emb.length} ${emb.length === 1 ? "mov" : "movs"}`;
    if (emb.length === 0) {
      el.seqEmbaralhamento.innerHTML =
        '<span class="seq-empty">Nenhum movimento aplicado ainda.</span>';
    } else {
      el.seqEmbaralhamento.innerHTML = emb
        .map((m) => `<span class="mov-chip mov-emb">${m}</span>`)
        .join("");
    }

    if (sol.length === 0) {
      el.countSol.textContent = "—";
      el.seqSolucao.innerHTML =
        '<span class="seq-empty">Clique em Resolver Cubo para calcular.</span>';
      el.btnCopiar.classList.add("hidden");
    } else {
      el.countSol.textContent = `${idx}/${sol.length} movs`;
      el.seqSolucao.innerHTML = sol
        .map((m, i) => {
          const cls = i === idx ? "mov-current" : i < idx ? "mov-done" : "mov-next";
          return `<span class="mov-chip ${cls}">${m}</span>`;
        })
        .join("");
      el.btnCopiar.classList.remove("hidden");
    }
  }

  function renderMetrics(stats) {
    if (!stats || Object.keys(stats).length === 0) {
      el.metricNos.textContent = "—";
      el.metricTempo.textContent = "—";
      el.metricProf.textContent = "—";
      el.metricRate.classList.add("hidden");
      return;
    }
    const nos = Number(stats.nos ?? 0);
    const tempo = Number(stats.tempo ?? 0);
    const prof = Number(stats.profundidade ?? 0);
    el.metricNos.textContent = fmtInt(nos);
    el.metricTempo.textContent = `${tempo.toFixed(4)} s`;
    el.metricProf.textContent = `${prof} movs`;

    if (tempo > 0 && nos > 0) {
      el.metricRate.textContent = `Desempenho: ${fmtInt(Math.round(nos / tempo))} nós/s`;
      el.metricRate.classList.remove("hidden");
    } else {
      el.metricRate.classList.add("hidden");
    }
  }

  function renderState(state) {
    const eraPronta = Boolean(ultimoEstado && ultimoEstado.cena_pronta);
    ultimoEstado = state;
    const cenaPronta = state.cena_pronta !== false;

    if (!iframeIniciado && state.vpython_url) {
      iframeIniciado = true;
      el.frame.addEventListener("load", () => {
        iframeCarregado = true;
        atualizarLoader(Boolean(ultimoEstado && ultimoEstado.cena_pronta !== false));
        agendarViewport();
      });
      el.frame.src = state.vpython_url;
    }

    atualizarLoader(cenaPronta);
    if (cenaPronta && !eraPronta) {
      agendarViewport();
    }

    renderStatusPill(state.badge);
    renderAlert(state.alerta);

    // Modo & Heurística
    if (el.selectModo.value !== state.modo_busca) {
      el.selectModo.value = state.modo_busca;
    }
    if (el.selectHeuristica.value !== state.heuristica_busca) {
      el.selectHeuristica.value = state.heuristica_busca;
    }
    renderStrategyDesc(state.modo_busca, state.heuristica_busca);

    // Tamanho do embaralhamento & presets
    const tam = state.tamanho_embaralhamento;
    if (document.activeElement !== el.inputTamanho) {
      el.inputTamanho.value = String(tam);
    }
    el.badgeTamanho.textContent = `${tam} ${tam === 1 ? "mov" : "movs"}`;
    el.presetBtns.forEach((b) => {
      b.classList.toggle("active", Number(b.dataset.n) === tam);
    });

    // Player & progresso
    const total = (state.solucao || []).length;
    const idx = state.indice_atual || 0;
    const pct = total > 0 ? Math.round((idx / total) * 100) : 0;
    el.playerStepLabel.textContent = `${idx} / ${total}`;
    el.progressFill.style.width = `${pct}%`;

    const tocando = Boolean(state.reproduzindo);
    el.iconPlay.classList.toggle("hidden", tocando);
    el.iconPause.classList.toggle("hidden", !tocando);
    el.labelReproduzir.textContent = tocando ? "Pausar" : "Reproduzir";
    el.btnReproduzir.classList.toggle("playing", tocando);

    // Velocidade
    if (document.activeElement !== el.sliderVelocidade) {
      el.sliderVelocidade.value = String(state.taxa_animacao);
    }
    el.fpsBadge.textContent = `${state.taxa_animacao} FPS`;

    // Sequências & métricas
    renderSequences(state);
    renderMetrics(state.estatisticas);

    // Estados de bloqueio durante inicialização / animação / busca
    const ocupado = Boolean(!cenaPronta || state.animando || state.resolvendo);
    const temSolucao = total > 0;
    el.btnEmbaralhar.disabled = ocupado;
    el.btnResolver.disabled = ocupado;
    el.btnResetar.disabled = ocupado;
    el.btnAplicarSeq.disabled = ocupado;
    el.manualBtns.forEach((b) => { b.disabled = ocupado; });
    el.btnInicio.disabled = ocupado || !temSolucao || idx === 0;
    el.btnAnterior.disabled = ocupado || !temSolucao || idx === 0;
    el.btnProximo.disabled = ocupado || !temSolucao || idx >= total;
    el.btnReproduzir.disabled = !cenaPronta || (!tocando && ocupado) || !temSolucao;

    // Polling rápido enquanto inicializa, anima, resolve ou reproduz; lento em repouso
    agendarPoll(!iframeIniciado || !cenaPronta || ocupado || tocando ? 180 : 1200);
  }

  function agendarPoll(ms) {
    if (pollTimer) clearTimeout(pollTimer);
    pollTimer = setTimeout(sincronizarEstado, ms);
  }

  async function sincronizarEstado() {
    try {
      const state = await api("/api/estado");
      renderState(state);
    } catch {
      renderAlert({
        tipo: "error",
        titulo: "Conexão perdida com o servidor Python",
        detalhe: "Verifique se visual/app.py ainda está em execução no terminal.",
      });
      renderStatusPill({ tipo: "error", texto: "Desconectado" });
      agendarPoll(2500);
    }
  }

  async function enviarAcao(url, body) {
    try {
      const state = await api(url, "POST", body);
      renderState(state);
      return state;
    } catch (err) {
      renderAlert({
        tipo: "error",
        titulo: "Falha ao comunicar com o servidor",
        detalhe: err.message || "Tente novamente em instantes.",
      });
      return null;
    }
  }

  async function enviarConfig(parcial) {
    return enviarAcao("/api/config", parcial);
  }

  // ── Eventos ──
  el.selectModo.addEventListener("change", () => {
    enviarConfig({ modo_busca: el.selectModo.value });
  });

  el.selectHeuristica.addEventListener("change", () => {
    enviarConfig({ heuristica_busca: el.selectHeuristica.value });
  });

  function atualizarTamanho(n) {
    const clamped = Math.max(1, Math.min(30, Number(n) || 10));
    el.inputTamanho.value = String(clamped);
    enviarConfig({ tamanho_embaralhamento: clamped });
  }

  el.btnMenos.addEventListener("click", () => {
    atualizarTamanho(Number(el.inputTamanho.value) - 1);
  });

  el.btnMais.addEventListener("click", () => {
    atualizarTamanho(Number(el.inputTamanho.value) + 1);
  });

  el.inputTamanho.addEventListener("change", () => {
    atualizarTamanho(el.inputTamanho.value);
  });

  el.presetBtns.forEach((btn) => {
    btn.addEventListener("click", () => atualizarTamanho(Number(btn.dataset.n)));
  });

  el.btnEmbaralhar.addEventListener("click", () => {
    enviarAcao("/api/embaralhar", { tamanho: Number(el.inputTamanho.value) });
  });

  el.btnResolver.addEventListener("click", () => {
    enviarAcao("/api/resolver", {
      modo_busca: el.selectModo.value,
      heuristica_busca: el.selectHeuristica.value,
    });
  });

  el.btnResetar.addEventListener("click", () => {
    enviarAcao("/api/player", { acao: "resetar" });
  });

  el.manualBtns.forEach((btn) => {
    btn.addEventListener("click", () => {
      enviarAcao("/api/girar", { movimento: btn.dataset.mov });
    });
  });

  el.formSequencia.addEventListener("submit", async (e) => {
    e.preventDefault();
    const texto = el.inputSequencia.value.trim();
    if (!texto) return;
    const state = await enviarAcao("/api/sequencia", { texto });
    if (state && state.alerta && state.alerta.tipo !== "error" && state.alerta.tipo !== "warning") {
      el.inputSequencia.value = "";
    }
  });

  el.btnInicio.addEventListener("click", () => {
    enviarAcao("/api/player", { acao: "inicio" });
  });

  el.btnAnterior.addEventListener("click", () => {
    enviarAcao("/api/player", { acao: "anterior" });
  });

  el.btnReproduzir.addEventListener("click", () => {
    enviarAcao("/api/player", { acao: "reproduzir" });
  });

  el.btnProximo.addEventListener("click", () => {
    enviarAcao("/api/player", { acao: "proximo" });
  });

  if (typeof ResizeObserver !== "undefined" && el.viewport) {
    new ResizeObserver(agendarViewport).observe(el.viewport);
  }

  el.sliderVelocidade.addEventListener("input", () => {
    el.fpsBadge.textContent = `${el.sliderVelocidade.value} FPS`;
  });

  el.sliderVelocidade.addEventListener("change", () => {
    enviarConfig({ taxa_animacao: Number(el.sliderVelocidade.value) });
  });

  el.btnCopiar.addEventListener("click", async () => {
    if (!ultimoEstado || !ultimoEstado.solucao || ultimoEstado.solucao.length === 0) return;
    try {
      await navigator.clipboard.writeText(ultimoEstado.solucao.join(" "));
      el.btnCopiar.textContent = "Copiado!";
      setTimeout(() => { el.btnCopiar.textContent = "Copiar solução"; }, 1400);
    } catch {
      /* fallback silencioso */
    }
  });

  // Atalhos de teclado (fora de campos de texto)
  document.addEventListener("keydown", (e) => {
    const tag = (e.target && e.target.tagName) || "";
    if (tag === "INPUT" || tag === "SELECT" || tag === "TEXTAREA") return;
    if (e.code === "Space") {
      e.preventDefault();
      if (!el.btnReproduzir.disabled) el.btnReproduzir.click();
    } else if (e.code === "ArrowRight") {
      e.preventDefault();
      if (!el.btnProximo.disabled) el.btnProximo.click();
    } else if (e.code === "ArrowLeft") {
      e.preventDefault();
      if (!el.btnAnterior.disabled) el.btnAnterior.click();
    }
  });

  sincronizarEstado();
})();
