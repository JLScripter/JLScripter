/* JLShell AI Studio v3.0 | JavaScript puro, sem dependências de interface */
(() => {
  "use strict";
  const $ = (id) => document.getElementById(id);
  const ui = {
    layout: $("appLayout"),
    sidebar: $("sidebar"),
    chatList: $("chatList"),
    search: $("searchChats"),
    chatTitle: $("chatTitle"),
    messages: $("messages"),
    welcome: $("welcome"),
    scroll: $("chatScroll"),
    prompt: $("prompt"),
    form: $("chatForm"),
    send: $("sendButton"),
    stop: $("stopButton"),
    model: $("model"),
    customModel: $("customModel"),
    customModelWrap: $("customModelWrap"),
    provider: $("provider"),
    key: $("apiKey"),
    test: $("testConnection"),
    testMessage: $("testMessage"),
    mode: $("modeSelect"),
    tone: $("tone"),
    instructions: $("customInstructions"),
    temperature: $("temperature"),
    maxTokens: $("maxTokens"),
    historySize: $("historySize"),
    theme: $("theme"),
    accent: $("accentList"),
    revealSpeed: $("revealSpeed"),
    animations: $("animations"),
    autoScroll: $("autoScroll"),
    compactCode: $("compactCode"),
    modePill: $("focusMode"),
    modeLabel: $("modeLabel"),
    selectedModel: $("selectedModelLabel"),
    dialog: $("settingsDialog"),
    backdrop: $("settingsBackdrop"),
    toast: $("toastStack"),
    attached: $("attachedFile"),
    attachedName: $("attachedFileName"),
    fileInput: $("fileInput"),
    serverDot: $("serverDot"),
    serverStatus: $("serverStatus"),
  };
  const STORAGE = "jlshell-ai-studio:v3:chats";
  const SETTINGS = "jlshell-ai-studio:v3:settings";
  const defaultSettings = {
    provider: "ollama-cloud",
    model: "custom",
    customModel: "",
    mode: "general",
    tone: "calm",
    instructions: "",
    docs: "",
    temperature: 0.5,
    maxTokens: 2048,
    historySize: 12,
    theme: "dark",
    accent: "violet",
    revealSpeed: "instant",
    animations: true,
    autoScroll: true,
    compactCode: true,
  };
  const $md = window.JLSMarkdown;
  let chats = [],
    activeId = null,
    settings = { ...defaultSettings };
  let controller = null,
    busy = false,
    fileAttachment = null,
    testRunning = false;
  let activeStreamToken = 0;
  function uid() {
    return (
      globalThis.crypto?.randomUUID?.() ||
      String(Date.now()) + "-" + Math.random().toString(36).slice(2)
    );
  }
  function readJSON(key, fallback) {
    try {
      let s = localStorage.getItem(key);
      return s ? JSON.parse(s) : fallback;
    } catch {
      return fallback;
    }
  }
  function save(key, value) {
    try {
      localStorage.setItem(key, JSON.stringify(value));
      return true;
    } catch {
      notify(
        "Armazenamento local cheio ou indisponível. Exporte suas conversas.",
        true,
      );
      return false;
    }
  }
  function sanitizeChat(chat) {
    if (!chat || typeof chat !== "object") return null;
    const id =
      typeof chat.id === "string" && chat.id.length < 120 ? chat.id : uid();
    const title =
      typeof chat.title === "string" ? chat.title.slice(0, 110) : "Conversa";
    const messages = Array.isArray(chat.messages)
      ? chat.messages
          .slice(-200)
          .filter(
            (m) =>
              m &&
              ["user", "assistant"].includes(m.role) &&
              typeof m.content === "string",
          )
          .map((m) => ({
            id: typeof m.id === "string" && m.id.length < 120 ? m.id : uid(),
            role: m.role,
            content: m.content.slice(0, 40000),
            created: Math.max(0, Number(m.created) || Date.now()),
            model: typeof m.model === "string" ? m.model.slice(0, 130) : "",
            partial: !!m.partial,
          }))
      : [];
    return {
      id,
      title,
      messages,
      created: Number(chat.created) || Date.now(),
      updated: Number(chat.updated) || Date.now(),
    };
  }
  function persist() {
    save(
      STORAGE,
      chats
        .slice(0, 45)
        .map((c) => ({ ...c, messages: c.messages.slice(-200) })),
    );
  }
  function current() {
    return chats.find((c) => c.id === activeId) || null;
  }
  function newConversation() {
    if (busy) {
      notify(
        "Interrompa a resposta atual antes de abrir outra conversa.",
        true,
      );
      return;
    }
    const chat = {
      id: uid(),
      title: "Nova conversa",
      created: Date.now(),
      updated: Date.now(),
      messages: [],
    };
    chats.unshift(chat);
    activeId = chat.id;
    persist();
    renderSidebar();
    renderConversation();
    closeSidebar();
    ui.prompt.focus();
  }
  function openConversation(id) {
    if (busy) {
      notify("Interrompa a resposta antes de trocar de conversa.", true);
      return;
    }
    if (!chats.some((c) => c.id === id)) return;
    activeId = id;
    renderSidebar();
    renderConversation();
    closeSidebar();
  }
  function removeConversation(id) {
    if (busy) return notify("Pare a resposta antes de excluir.", true);
    const c = chats.find((x) => x.id === id);
    if (!c) return;
    if (
      !confirm(
        `Excluir a conversa "${c.title}"? Essa ação não pode ser desfeita.`,
      )
    )
      return;
    chats = chats.filter((x) => x.id !== id);
    if (activeId === id) activeId = chats[0]?.id || null;
    if (!activeId) return newConversation();
    persist();
    renderSidebar();
    renderConversation();
    notify("Conversa excluída.");
  }
  function renderSidebar() {
    ui.chatList.replaceChildren();
    const q = ui.search.value.toLowerCase().trim();
    const found = [...chats]
      .sort((a, b) => b.updated - a.updated)
      .filter(
        (c) =>
          !q ||
          c.title.toLowerCase().includes(q) ||
          c.messages.some((m) => m.content.toLowerCase().includes(q)),
      );
    if (!found.length) {
      const el = document.createElement("div");
      el.className = "chat-empty";
      el.textContent = "Nenhuma conversa encontrada.";
      ui.chatList.append(el);
      return;
    }
    for (const c of found) {
      const row = document.createElement("div");
      row.className = "chat-item" + (c.id === activeId ? " active" : "");
      const select = document.createElement("button");
      select.className = "chat-select";
      select.title = c.title;
      select.innerHTML = '<svg><use href="#i-message"/></svg>';
      const txt = document.createElement("span");
      txt.textContent = c.title;
      select.append(txt);
      select.onclick = () => openConversation(c.id);
      const actions = document.createElement("div");
      actions.className = "chat-actions";
      const rename = document.createElement("button");
      rename.className = "chat-delete";
      rename.title = "Renomear";
      rename.innerHTML = '<svg><use href="#i-edit"/></svg>';
      rename.onclick = () => {
        if (busy) return;
        const name = prompt("Novo nome da conversa:", c.title);
        if (name && name.trim()) {
          c.title = name.trim().slice(0, 90);
          c.updated = Date.now();
          persist();
          renderSidebar();
          renderConversation();
        }
      };
      const del = document.createElement("button");
      del.className = "chat-delete";
      del.title = "Excluir conversa";
      del.innerHTML = '<svg><use href="#i-trash"/></svg>';
      del.onclick = () => removeConversation(c.id);
      actions.append(rename, del);
      row.append(select, actions);
      ui.chatList.append(row);
    }
  }
  function icon(name) {
    return `<svg><use href="#i-${name}"/></svg>`;
  }
  function messageNode(m) {
    const item = document.createElement("article");
    item.className = `message ${m.role}`;
    item.dataset.messageId = m.id;
    const avatar = document.createElement("span");
    avatar.className = "msg-avatar";
    avatar.textContent = m.role === "user" ? "EU" : "JL";
    const column = document.createElement("div");
    column.className = "msg-column";
    const label = document.createElement("div");
    label.className = "msg-label";
    label.textContent = m.role === "user" ? "Você" : "JLShell AI";
    const bubble = document.createElement("div");
    bubble.className = "msg-bubble" + (m.role === "assistant" ? " md" : "");
    if (m.role === "assistant") bubble.innerHTML = $md.render(m.content || "");
    else bubble.textContent = m.content;
    if (m.partial) {
      const note = document.createElement("span");
      note.className = "msg-note";
      note.textContent = "Resposta interrompida ou incompleta.";
      bubble.append(note);
    }
    const actions = document.createElement("div");
    actions.className = "msg-actions";
    const copy = document.createElement("button");
    copy.type = "button";
    copy.dataset.action = "copy";
    copy.innerHTML = icon("copy") + " Copiar";
    actions.append(copy);
    if (m.role === "assistant") {
      const again = document.createElement("button");
      again.type = "button";
      again.dataset.action = "again";
      again.innerHTML = icon("rotate") + " Gerar novamente";
      actions.append(again);
    } else {
      const edit = document.createElement("button");
      edit.type = "button";
      edit.dataset.action = "edit";
      edit.innerHTML = icon("edit") + " Editar";
      actions.append(edit);
    }
    const info = document.createElement("span");
    info.className = "msg-meta";
    info.textContent =
      new Date(m.created).toLocaleTimeString("pt-BR", {
        hour: "2-digit",
        minute: "2-digit",
      }) + (m.model ? " · " + m.model : "");
    column.append(label, bubble, actions, info);
    item.append(avatar, column);
    return item;
  }
  function scrollBottom(force = false) {
    if (force || settings.autoScroll)
      ui.scroll.scrollTop = ui.scroll.scrollHeight;
  }
  function renderConversation() {
    const c = current();
    if (!c) return;
    ui.chatTitle.textContent = c.title;
    ui.messages.replaceChildren();
    ui.welcome.hidden = c.messages.length > 0;
    for (const m of c.messages) ui.messages.append(messageNode(m));
    requestAnimationFrame(() => scrollBottom(true));
  }
  function updateMessage(m) {
    const node = [...ui.messages.children].find(
      (n) => n.dataset.messageId === m.id,
    );
    if (!node) return;
    const bubble = node.querySelector(".msg-bubble");
    if (m.role === "assistant") {
      bubble.innerHTML = $md.render(m.content || "");
      if (m.partial) {
        const n = document.createElement("span");
        n.className = "msg-note";
        n.textContent = "Resposta interrompida ou incompleta.";
        bubble.append(n);
      }
    } else bubble.textContent = m.content;
    scrollBottom();
  }
  function notify(message, error = false) {
    const el = document.createElement("div");
    el.className = "toast" + (error ? " error" : "");
    el.textContent = message;
    ui.toast.append(el);
    setTimeout(() => el.remove(), 5500);
  }
  function startLoading(m) {
    const n = [...ui.messages.children].find(
      (n) => n.dataset.messageId === m.id,
    );
    if (n) {
      const b = n.querySelector(".msg-bubble");
      b.innerHTML =
        '<div class="typing-bubble" aria-label="IA pensando"><i></i><i></i><i></i></div>';
    }
  }
  function setBusy(on) {
    busy = on;
    ui.send.hidden = on;
    ui.stop.hidden = !on;
    ui.prompt.disabled = on;
    ui.fileInput.disabled = on;
    ui.test.disabled = on;
  }
  function modelName() {
    const v =
      settings.model === "custom"
        ? settings.customModel.trim()
        : settings.model;
    return v;
  }
  function requireAPI() {
    
    const model = modelName();
    if (!/^[a-zA-Z0-9._:/-]{1,130}$/.test(model)) {
      openSettings("connection");
      notify(
        "Informe um modelo real ou consulte os modelos disponíveis.",
        true,
      );
      return false;
    }
    return true;
  }
  function requestBody(messages, session) {
    return {
      provider: ui.provider.value,
      model: modelName(),
      messages,
      session,
      approved: true,
      temperature: Number(settings.temperature),
      maxTokens: Number(settings.maxTokens),
      persona: settings.mode === "jlscript" ? "programmer" : "documentation",
      instructions: String(settings.instructions || "").slice(0, 2000),
      response_style:
        settings.tone === "deep"
          ? "detailed"
          : settings.tone === "calm"
            ? "step-by-step"
            : "short",
      history_turns: Math.min(
        12,
        Math.max(1, Math.floor(Number(settings.historySize) / 2)),
      ),
    };
  }
  async function refreshModels() {
    try {
      const res = await fetch("/api/models", {
        method: "POST",
        headers: {
          "Content-Type": "application/json",
          "x-ollama-api-key": ui.key.value.trim(),
        },
        body: JSON.stringify({ provider: ui.provider.value }),
      });
      const data = await res.json();
      if (data.error) throw Error(data.error);
      ui.model.replaceChildren(
        new Option("Nome personalizado", "custom"),
        ...(data.models || []).map((name) => new Option(name, name)),
      );
      ui.model.value = "custom";
      ui.customModelWrap.hidden = false;
      notify(
        data.models?.length
          ? "Catálogo consultado."
          : "Provedor sem catálogo de modelos. Use o nome personalizado.",
      );
    } catch (e) {
      notify(e.message, true);
    }
  }
  async function readStream(res, onDelta) {
    if (!res.ok) {
      const raw = await res.text();
      let obj;
      try {
        obj = JSON.parse(raw);
      } catch {}
      throw new Error(obj?.error || `HTTP ${res.status}: ${raw.slice(0, 240)}`);
    }
    if (!res.body)
      throw new Error("Navegador não suporta streaming neste ambiente.");
    const reader = res.body.getReader(),
      decoder = new TextDecoder();
    let buffer = "",
      done = false,
      stats = {};
    while (true) {
      const r = await reader.read();
      if (r.done) break;
      buffer += decoder.decode(r.value, { stream: true });
      const lines = buffer.split("\n");
      buffer = lines.pop() || "";
      for (const line of lines) {
        if (!line.trim()) continue;
        let msg;
        try {
          msg = JSON.parse(line);
        } catch {
          continue;
        }
        if (msg.type === "error")
          throw new Error(msg.error || "Erro no streaming remoto.");
        if (msg.type === "delta" && typeof msg.content === "string")
          onDelta(msg.content);
        if (msg.type === "done") {
          done = true;
          stats = msg.stats || {};
        }
      }
    }
    if (buffer.trim()) {
      try {
        const m = JSON.parse(buffer);
        if (m.type === "delta") onDelta(m.content || "");
        else if (m.type === "error") throw new Error(m.error);
      } catch (e) {
        if (e instanceof SyntaxError) {
        } else throw e;
      }
    }
    return { done, stats };
  }
  function paintQueue(m) {
    let pending = "",
      interval = null,
      lastDraw = 0;
    const speed = settings.revealSpeed;
    const limit = speed === "slow" ? 24 : speed === "normal" ? 110 : Infinity;
    let idleResolver = null;
    const frame = () => {
      if (!pending.length) {
        interval = null;
        if (idleResolver) {
          idleResolver();
          idleResolver = null;
        }
        return;
      }
      m.content += pending.slice(0, limit);
      pending = pending.slice(limit);
      const now = Date.now();
      if (now - lastDraw > 55 || !pending.length) {
        updateMessage(m);
        lastDraw = now;
      }
      interval = setTimeout(
        frame,
        speed === "slow" ? 52 : speed === "normal" ? 18 : 0,
      );
    };
    return {
      push(s) {
        pending += s;
        if (!interval) interval = setTimeout(frame, 0);
      },
      drain() {
        return !pending
          ? Promise.resolve()
          : new Promise((r) => (idleResolver = r));
      },
      flush() {
        if (interval) {
          clearTimeout(interval);
          interval = null;
        }
        m.content += pending;
        pending = "";
        updateMessage(m);
        if (idleResolver) {
          idleResolver();
          idleResolver = null;
        }
      },
      stop() {
        if (interval) clearTimeout(interval);
        interval = null;
        pending = "";
        if (idleResolver) {
          idleResolver();
          idleResolver = null;
        }
      },
    };
  }
  async function sendMessage(text, regenerate = false) {
    if (busy || !requireAPI()) return;
    if (
      
      !confirm(
        "Enviar esta mensagem, as instruções personalizadas e o histórico limitado para " +
          ui.provider.value +
          "? Cancele se houver dados que não deseja enviar.",
      )
    )
      return;
    const c = current();
    if (!c) return;
    const query = text.trim();
    if (!regenerate && !query) return;
    if (!regenerate) {
      c.messages.push({
        id: uid(),
        role: "user",
        content: query,
        created: Date.now(),
      });
      if (c.title === "Nova conversa")
        c.title =
          query.split("\n")[0].slice(0, 63) + (query.length > 63 ? "…" : "");
    }
    let lastUser = c.messages.findLast((m) => m.role === "user");
    if (!lastUser) return;
    const history = c.messages.filter(
      (m) => m.role === "user" || m.role === "assistant",
    );
    const payload = history
      .slice(-Number(settings.historySize))
      .filter((m) => m.content.trim() && !m.partial)
      .map((m) => ({ role: m.role, content: m.content }));
    while (payload[0]?.role === "assistant") payload.shift();
    // When regenerating, do not resend the previous assistant response.
    if (regenerate) {
      while (payload.at(-1)?.role === "assistant") payload.pop();
    }
    const reply = {
      id: uid(),
      role: "assistant",
      content: "",
      created: Date.now(),
      model: modelName(),
    };
    c.messages.push(reply);
    c.updated = Date.now();
    ui.prompt.value = "";
    resizeComposer();
    removeAttachment();
    persist();
    renderSidebar();
    renderConversation();
    startLoading(reply);
    controller = new AbortController();
    const thisController = controller;
    const thisToken = ++activeStreamToken;
    setBusy(true);
    let received = false;
    let painter = null;
    try {
      const res = await fetch("/api/chat", {
        method: "POST",
        headers: {
          "Content-Type": "application/json",
          "x-ollama-api-key": ui.key.value.trim(),
        },
        body: JSON.stringify(requestBody(payload, c.id)),
        signal: thisController.signal,
      });
      painter = paintQueue(reply);
      const result = await readStream(res, (delta) => {
        received = true;
        painter.push(delta);
      });
      await painter.drain();
      painter.flush();
      if (!result.done || result.stats?.partial) {
        reply.partial = true;
        notify(
          "O servidor encerrou o fluxo antes de concluir a resposta.",
          true,
        );
      }
      if (!received) {
        reply.partial = true;
        reply.content =
          "A API não enviou texto. Tente outro modelo ou confira a cota.";
      }
      if (result.stats?.eval_count) {
        const el = [...ui.messages.children]
          .find((n) => n.dataset.messageId === reply.id)
          ?.querySelector(".msg-meta");
        if (el)
          el.textContent += ` · ${result.stats.eval_count} tokens gerados`;
      }
    } catch (e) {
      painter?.flush();
      const aborted = e.name === "AbortError" || thisController.signal.aborted;
      reply.partial = true;
      if (!reply.content)
        reply.content = aborted
          ? "Geração interrompida."
          : "Não foi possível responder: " +
            (e.message || "Erro desconhecido.");
      if (!aborted) notify(String(e.message || e), true);
    } finally {
      if (thisToken === activeStreamToken) {
        painter?.stop();
        controller = null;
        setBusy(false);
        c.updated = Date.now();
        persist();
        renderSidebar();
        renderConversation();
        ui.prompt.focus();
      }
    }
  }
  async function testConnection() {
    if (busy || testRunning || !requireAPI()) return;
    if (
      
      !confirm("Enviar uma mensagem curta ao provedor para testar a conexão?")
    )
      return;
    testRunning = true;
    ui.test.disabled = true;
    ui.testMessage.textContent = "Consultando o provedor selecionado...";
    ui.testMessage.className = "";
    try {
      const res = await fetch("/api/chat", {
        method: "POST",
        headers: {
          "Content-Type": "application/json",
          "x-ollama-api-key": ui.key.value.trim(),
        },
        body: JSON.stringify({
          ...requestBody(
            [{ role: "user", content: "Responda apenas com OK." }],
            uid(),
          ),
          maxTokens: 70,
          temperature: 0,
        }),
      });
      let output = "";
      await readStream(res, (s) => (output += s));
      if (!output.trim())
        throw new Error("Conexão estabelecida, mas o modelo não enviou texto.");
      ui.testMessage.textContent = `Conexão OK! Modelo respondeu: ${output.trim().slice(0, 70)}`;
      ui.testMessage.className = "success";
      notify("Conexão com a IA confirmada!");
    } catch (e) {
      ui.testMessage.className = "error";
      ui.testMessage.textContent = "Falhou: " + (e.message || String(e));
      notify("Falha no teste: " + (e.message || String(e)), true);
    } finally {
      testRunning = false;
      ui.test.disabled = false;
    }
  }
  function removeAttachment() {
    fileAttachment = null;
    ui.fileInput.value = "";
    ui.attached.hidden = true;
    ui.attachedName.textContent = "";
  }
  function resizeComposer() {
    ui.prompt.style.height = "auto";
    ui.prompt.style.height =
      Math.min(190, Math.max(48, ui.prompt.scrollHeight)) + "px";
    $("charCount").textContent =
      ui.prompt.value.length >= 200
        ? " " + ui.prompt.value.length + "/18000"
        : "";
  }
  function updateSettings() {
    $("providerStatus").textContent = ui.provider.value;
    settings.provider = ui.provider.value;
    settings.model = ui.model.value;
    settings.customModel = ui.customModel.value;
    settings.mode = ui.mode.value;
    settings.tone = ui.tone.value;
    settings.instructions = ui.instructions.value;
    settings.temperature = Number(ui.temperature.value);
    settings.maxTokens = Number(ui.maxTokens.value);
    settings.historySize = Number(ui.historySize.value);
    settings.theme = ui.theme.value;
    settings.revealSpeed = ui.revealSpeed.value;
    settings.animations = ui.animations.checked;
    settings.autoScroll = ui.autoScroll.checked;
    settings.compactCode = ui.compactCode.checked;
    $("temperatureValue").textContent = String(settings.temperature.toFixed(1));
    $("maxTokensValue").textContent = String(settings.maxTokens);
    ui.customModelWrap.hidden = settings.model !== "custom";
    const pretty =
      settings.model === "custom"
        ? settings.customModel
        : ui.model.options[ui.model.selectedIndex]?.textContent;
    ui.selectedModel.textContent = pretty || "Escolha um modelo";
    ui.modeLabel.textContent =
      settings.mode === "jlscript" ? "Copilot JLScript" : "Suporte JLScript";
    ui.modePill.classList.toggle("mode-jls", settings.mode === "jlscript");
    document.documentElement.dataset.theme = settings.theme;
    document.documentElement.dataset.accent = settings.accent;
    document.documentElement.classList.toggle(
      "no-animations",
      !settings.animations,
    );
    document.documentElement.classList.toggle(
      "compact-code",
      settings.compactCode,
    );
    save(SETTINGS, settings);
  }
  function setInputs() {
    ui.provider.value = "ollama-cloud";
    if (![...ui.model.options].some((o) => o.value === settings.model))
      settings.model = "custom";
    ui.model.value = settings.model;
    ui.customModel.value = settings.customModel;
    ui.mode.value = settings.mode;
    ui.tone.value = settings.tone;
    ui.instructions.value = settings.instructions;
    ui.temperature.value = settings.temperature;
    ui.maxTokens.value = settings.maxTokens;
    ui.historySize.value = settings.historySize;
    ui.theme.value = settings.theme;
    ui.revealSpeed.value = settings.revealSpeed;
    ui.animations.checked = settings.animations;
    ui.autoScroll.checked = settings.autoScroll;
    ui.compactCode.checked = settings.compactCode;
    for (const dot of ui.accent.querySelectorAll("[data-accent]"))
      dot.classList.toggle("active", dot.dataset.accent === settings.accent);
    updateSettings();
  }
  function openSettings(tab = "connection") {
    ui.dialog.hidden = false;
    ui.backdrop.hidden = false;
    document
      .querySelectorAll(".settings-tab")
      .forEach((b) => b.classList.toggle("active", b.dataset.tab === tab));
    document
      .querySelectorAll(".tab-panel")
      .forEach((p) => (p.hidden = p.id !== "tab-" + tab));
    if (tab === "connection") ui.key.focus();
  }
  function closeSettings() {
    ui.dialog.hidden = true;
    ui.backdrop.hidden = true;
    ui.prompt.focus();
  }
  function closeSidebar() {
    ui.layout.classList.remove("mobile-sidebar");
  }
  function exportData(all = true) {
    const c = current();
    const data = all ? chats : c ? [c] : [];
    const filename = all
      ? "jlshell-ai-historico.json"
      : "jlshell-ai-conversa.json";
    const blob = new Blob(
      [
        JSON.stringify(
          {
            format: "JLShell-AI-Studio",
            version: 3,
            exported: new Date().toISOString(),
            chats: data,
          },
          null,
          2,
        ),
      ],
      { type: "application/json" },
    );
    const url = URL.createObjectURL(blob);
    const a = document.createElement("a");
    a.href = url;
    a.download = filename;
    document.body.append(a);
    a.click();
    a.remove();
    setTimeout(() => URL.revokeObjectURL(url), 4000);
    notify("Arquivo exportado com sucesso.");
  }
  async function importData(file) {
    if (!file) return;
    if (file.size > 4_000_000) return notify("Arquivo maior que 4 MB.", true);
    try {
      const obj = JSON.parse(await file.text());
      if (obj?.format !== "JLShell-AI-Studio" || !Array.isArray(obj.chats))
        throw new Error("Este não é um histórico exportado pelo JLShell AI.");
      const imported = obj.chats.slice(0, 45).map(sanitizeChat).filter(Boolean);
      const ids = new Set(chats.map((c) => c.id));
      for (const c of imported) {
        if (ids.has(c.id)) c.id = uid();
        ids.add(c.id);
        chats.unshift(c);
      }
      chats = chats.slice(0, 45);
      activeId = chats[0]?.id || activeId;
      persist();
      renderSidebar();
      renderConversation();
      closeSettings();
      notify(`${imported.length} conversa(s) importada(s).`);
    } catch (e) {
      notify("Falha ao importar: " + e.message, true);
    }
  }
  async function health() {
    try {
      const res = await fetch("/health", { cache: "no-store" });
      const body = await res.json();
      if (!res.ok || !body.ok) throw Error("Servidor indisponível");
      ui.serverDot.className = "status-dot online";
      ui.serverStatus.textContent = "Servidor local online";
    } catch {
      ui.serverDot.className = "status-dot offline";
      ui.serverStatus.textContent =
        "Servidor local indisponível: abra pela porta 3000";
    }
  }
  function installEvents() {
    $("refreshModels").onclick = refreshModels;
    $("newChat").onclick = newConversation;
    $("collapseSidebar").onclick = () =>
      ui.layout.classList.toggle("sidebar-closed");
    $("mobileMenu").onclick = () =>
      ui.layout.classList.toggle("mobile-sidebar");
    $("sidebarShade").onclick = closeSidebar;
    ui.search.addEventListener("input", () => {
      renderSidebar();
      $("clearSearch").hidden = !ui.search.value;
    });
    $("clearSearch").onclick = () => {
      ui.search.value = "";
      $("clearSearch").hidden = true;
      renderSidebar();
    };
    for (const id of ["openSettings", "openSettingsSide"])
      $(id).onclick = () => openSettings();
    for (const id of ["closeSettings", "doneSettings"])
      $(id).onclick = closeSettings;
    ui.backdrop.onclick = closeSettings;
    document
      .querySelectorAll(".settings-tab")
      .forEach((btn) => (btn.onclick = () => openSettings(btn.dataset.tab)));
    ui.dialog.addEventListener("input", (e) => {
      if (e.target.id !== "apiKey") updateSettings();
    });
    ui.dialog.addEventListener("change", (e) => {
      if (e.target.id !== "apiKey") updateSettings();
    });
    ui.accent.querySelectorAll("[data-accent]").forEach(
      (btn) =>
        (btn.onclick = () => {
          settings.accent = btn.dataset.accent;
          setInputs();
        }),
    );
    $("toggleKey").onclick = () => {
      ui.key.type = ui.key.type === "password" ? "text" : "password";
    };
    ui.test.onclick = testConnection;
    ui.modePill.onclick = () => {
      ui.mode.value = ui.mode.value === "general" ? "jlscript" : "general";
      updateSettings();
      notify(
        ui.mode.value === "jlscript"
          ? "Modo JLScript ativado."
          : "Suporte JLScript ativado.",
      );
    };
    ui.form.addEventListener("submit", (e) => {
      e.preventDefault();
      let msg = ui.prompt.value.trim();
      if (fileAttachment) {
        msg +=
          (msg ? "\n\n" : "") +
          `Arquivo ${fileAttachment.name}:\n\`\`\`${fileAttachment.extension}\n${fileAttachment.content}\n\`\`\``;
      }
      if (msg.length > 18000) {
        notify(
          "Mensagem + anexo passou de 18.000 caracteres. Reduza o conteúdo.",
          true,
        );
        return;
      }
      sendMessage(msg);
    });
    ui.prompt.addEventListener("keydown", (e) => {
      if (e.key === "Enter" && !e.shiftKey && !e.isComposing) {
        e.preventDefault();
        ui.form.requestSubmit();
      }
    });
    ui.prompt.addEventListener("input", resizeComposer);
    ui.stop.onclick = () => {
      if (controller) {
        controller.abort();
        notify("Solicitação interrompida.");
      }
    };
    document.querySelectorAll("[data-suggestion]").forEach(
      (btn) =>
        (btn.onclick = () => {
          ui.prompt.value = btn.dataset.suggestion;
          resizeComposer();
          ui.prompt.focus();
        }),
    );
    ui.fileInput.onchange = async (e) => {
      const f = e.target.files[0];
      if (!f) return;
      if (f.size > 120_000) {
        notify("Anexo de texto limitado a 120 KB.", true);
        removeAttachment();
        return;
      }
      const ext = f.name.split(".").at(-1).toLowerCase();
      if (!["jls"].includes(ext)) {
        notify("Formato de arquivo não suportado.", true);
        removeAttachment();
        return;
      }
      try {
        const content = await f.text();
        if (content.length > 12500) {
          notify("Arquivo muito longo: limite de 12.500 caracteres.", true);
          removeAttachment();
          return;
        }
        fileAttachment = { name: f.name, extension: ext, content };
        ui.attachedName.textContent = f.name + " · contexto JLScript";
        ui.attached.hidden = false;
        notify("Arquivo carregado; o envio ao provedor exige confirmação.");
      } catch {
        notify("Não foi possível ler esse arquivo.", true);
        removeAttachment();
      }
    };
    $("removeFile").onclick = removeAttachment;
    ui.messages.addEventListener("click", async (e) => {
      const codeButton = e.target.closest(".copy-code");
      if (codeButton) {
        const code =
          codeButton.closest(".code-wrap")?.querySelector("code")
            ?.textContent || "";
        await copy(code, "Código copiado!");
        return;
      }
      const btn = e.target.closest("button[data-action]");
      if (!btn) return;
      const id = btn.closest(".message")?.dataset.messageId;
      const c = current();
      const index = c?.messages.findIndex((m) => m.id === id) ?? -1;
      if (index < 0) return;
      const m = c.messages[index];
      if (btn.dataset.action === "copy")
        return copy(m.content, "Mensagem copiada!");
      if (busy) return;
      if (btn.dataset.action === "edit") {
        const revised = prompt(
          "Editar mensagem (mensagens posteriores serão removidas):",
          m.content,
        );
        if (revised === null || !revised.trim()) return;
        if (!confirm("Editar essa mensagem e apagar as respostas posteriores?"))
          return;
        c.messages = c.messages.slice(0, index + 1);
        c.messages[index].content = revised.trim().slice(0, 18000);
        c.updated = Date.now();
        persist();
        renderConversation();
        return sendMessage("", true);
      }
      if (btn.dataset.action === "again") {
        const userBefore = c.messages
          .slice(0, index)
          .findLast((x) => x.role === "user");
        if (!userBefore) return;
        if (
          c.messages.length > index + 1 &&
          !confirm(
            "Gerar novamente vai apagar as mensagens seguintes. Continuar?",
          )
        )
          return;
        c.messages = c.messages.slice(0, index);
        persist();
        renderConversation();
        return sendMessage("", true);
      }
    });
    $("exportChat").onclick = () => exportData(false);
    $("exportAll").onclick = () => exportData(true);
    $("importAll").onclick = () => $("importFile").click();
    $("importFile").onchange = (e) => {
      importData(e.target.files[0]);
      e.target.value = "";
    };
    $("clearAll").onclick = () => {
      if (busy)
        return notify("Interrompa a resposta atual antes de apagar.", true);
      if (
        !confirm(
          "Apagar todas as conversas locais? Essa ação não pode ser desfeita.",
        )
      )
        return;
      chats = [];
      activeId = null;
      persist();
      newConversation();
      closeSettings();
      notify("Histórico local apagado.");
    };
    document.addEventListener("keydown", (e) => {
      if (e.key === "Escape") {
        if (!ui.dialog.hidden) closeSettings();
        else closeSidebar();
      }
      if (e.ctrlKey && e.key.toLowerCase() === "k") {
        e.preventDefault();
        newConversation();
      }
    });
  }
  async function copy(text, msg) {
    try {
      await navigator.clipboard.writeText(text);
      notify(msg);
    } catch {
      const t = document.createElement("textarea");
      t.value = text;
      t.style.position = "fixed";
      t.style.opacity = "0";
      document.body.append(t);
      t.select();
      const done = document.execCommand("copy");
      t.remove();
      notify(done ? msg : "Não foi possível copiar.", !done);
    }
  }
  function init() {
    const loaded = readJSON(SETTINGS, {});
    settings = {
      ...defaultSettings,
      ...(loaded && typeof loaded === "object" ? loaded : {}),
    };
    settings.accent = ["violet", "blue", "green", "rose"].includes(
      settings.accent,
    )
      ? settings.accent
      : "violet";
    settings.theme = ["dark", "light"].includes(settings.theme)
      ? settings.theme
      : "dark";
    // Data from localStorage is untrusted. Keep imported values within API limits.
    settings.docs = String(settings.docs || "").slice(0, 14000);
    settings.instructions = String(settings.instructions || "").slice(0, 5000);
    if (!["general", "jlscript"].includes(settings.mode))
      settings.mode = "general";
    if (!["calm", "balanced", "concise", "deep"].includes(settings.tone))
      settings.tone = "calm";
    if (!["instant", "normal", "slow"].includes(settings.revealSpeed))
      settings.revealSpeed = "instant";
    settings.model = String(settings.model || "gemma4:31b").slice(0, 130);
    settings.customModel = String(settings.customModel || "").slice(0, 130);
    const raw = readJSON(STORAGE, []);
    chats = Array.isArray(raw)
      ? raw.slice(0, 45).map(sanitizeChat).filter(Boolean)
      : [];
    activeId = chats[0]?.id || null;
    setInputs();
    installEvents();
    if (!activeId) newConversation();
    else {
      renderSidebar();
      renderConversation();
    }
    resizeComposer();
    health();
    fetch("/api/settings")
      .then((r) => r.json())
      .then((data) => {
        if (!data.settings) return;
        settings.provider = data.settings.provider;
        settings.customModel = data.settings.model || "";
        settings.model = "custom";
        setInputs();
      })
      .catch(() =>
        notify("Não foi possível ler a configuração do núcleo.", true),
      );
  }
  init();
})();
