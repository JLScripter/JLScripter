import { writeFile } from "node:fs/promises";
import { resolve, dirname, basename } from "node:path";
import { homedir, hostname, platform } from "node:os";
import { createHash, randomUUID } from "node:crypto";
import { setTimeout as pause } from "node:timers/promises";
import { RegistryClient, RegistryError } from "../shared/registry-client.mjs";
import { CLI_VERSION } from "../shared/contract.mjs";
import { parseArguments, serverUrl } from "./arguments.mjs";
import {
  readConnection,
  saveConnection,
  removeConnection,
} from "./credentials.mjs";
import { TerminalUI, clean } from "./terminal.mjs";
import { RegistryCache } from "./cache.mjs";
import { sourceFile, runtimeVersion } from "./source.mjs";
import { openBrowser } from "./browser.mjs";
import { helpLines, listLines, resultLines } from "./presentation.mjs";
import { RegistryMenus } from "./menus.mjs";

export class RegistryCLI {
  constructor({
    env = process.env,
    ui = new TerminalUI({ env }),
    browser = openBrowser,
  } = {}) {
    Object.assign(this, { env, ui, browser });
    this.configPath = resolve(
      env.JLS_REG_CONFIG ||
        resolve(homedir(), ".jls-registrer/connection.json"),
    );
    this.cache = new RegistryCache(
      env.JLS_REG_CACHE || resolve(dirname(this.configPath), "cache/v1"),
    );
    this.menus = new RegistryMenus(this);
  }
  async connect(flags = {}) {
    this.flags = flags;
    this.connectionError = null;
    try {
      this.saved = await readConnection(this.configPath);
    } catch (error) {
      this.saved = {};
      this.connectionError = error;
    }
    this.server = serverUrl(
      flags.server ||
        this.env.JLS_REG_SERVER ||
        this.saved.server ||
        "http://127.0.0.1:5178",
    );
    this.token =
      this.env.JLS_REG_TOKEN ||
      (this.saved.server === this.server ? this.saved.token : null);
    this.client = new RegistryClient({
      baseUrl: this.server,
      token: this.token,
      timeout: 6000,
      jlsVersion: this.env.JLS_VERSION || null,
    });
  }
  async session() {
    if (this.connectionError) throw this.connectionError;
    if (!this.token)
      throw new RegistryError("Não conectado. Execute jlsr login.", {
        status: 401,
        code: "REG_AUTH_REQUIRED",
      });
    return this.client.me();
  }
  print(value, title, kind) {
    if (this.flags.json || !this.ui.interactive)
      this.ui.output.write(JSON.stringify(value, null, 2) + "\n");
    else this.ui.show(title, resultLines(value, kind));
  }
  async homeState() {
    let health = null,
      account = null,
      error = this.connectionError?.message || null;
    try {
      const probe = new RegistryClient({ baseUrl: this.server, timeout: 2000 });
      health = await probe.request("/health", { anonymous: true });
      if (health.service !== "JLS Registrer" || !health.version)
        throw new Error("Backend incompatível com o contrato do Registry.");
    } catch (e) {
      health = null;
      error = e.message;
    }
    if (this.token)
      try {
        account = await this.session();
      } catch (e) {
        error = e.message;
      }
    return { health, account, error };
  }
  async confirm(title, lines, { typedName, double = false } = {}) {
    if (this.flags.yes) return true;
    if (!this.ui.interactive)
      throw new Error("Operação exige confirmação interativa ou --yes.");
    if (typedName) {
      this.ui.show(title, [...lines, "Digite o nome exato para continuar."]);
      if ((await this.ui.ask("Nome")) !== typedName) return false;
    }
    if (
      (await this.ui.choose(title, lines, [
        { label: "Cancelar", value: false },
        { label: "Continuar", value: true },
      ])) !== true
    )
      return false;
    return (
      !double ||
      (await this.ui.choose("Confirmação final", lines, [
        { label: "NÃO", value: false },
        { label: "SIM, CONFIRMAR", value: true },
      ])) === true
    );
  }
  async login(provider) {
    const device = await this.client.request("/auth/device", {
      method: "POST",
      data: { provider, deviceName: hostname(), platform: platform() },
      anonymous: true,
    });
    const url = new URL(device.verificationUrl),
      base = new URL(this.server);
    serverUrl(url.origin);
    const localProxy =
      ["127.0.0.1", "localhost", "[::1]"].includes(base.hostname) &&
      url.hostname === base.hostname &&
      url.protocol === base.protocol;
    if (url.origin !== this.server && !localProxy)
      throw new Error(
        "O backend retornou um endereço de login fora do Registry configurado.",
      );
    this.ui.show(provider ? "Login " + provider : "Login JLS Registry", [
      "Abra:",
      url.href,
      "",
      "Código: " + device.code,
      "Aguardando autenticação por até 10 minutos…",
      ...(this.ui.interactive ? ["Esc / Ctrl+C: cancelar"] : []),
    ]);
    if (this.ui.interactive && !this.flags["no-browser"]) {
      if (!(await this.browser(url.href)))
        this.ui.show("Navegador indisponível", [
          "Abra manualmente o endereço acima.",
        ]);
    }
    const result = await this.ui.cancellable(async (signal) => {
      for (let i = 0; i < 300; i++) {
        await pause(2000, null, { signal });
        const result = await this.client.request("/auth/device/poll", {
          method: "POST",
          anonymous: true,
          data: { secret: device.secret },
          signal,
        });
        if (result.status === "approved") return result;
      }
      throw new Error("Autorização expirada. Execute jlsr login novamente.");
    });
    if (result.cancelled) {
      this.ui.show("Login cancelado", [
        "Nenhuma nova credencial foi salva neste terminal.",
      ]);
      return;
    }
    try {
      await saveConnection(this.configPath, {
        server: this.server,
        token: result.token,
        expires: result.expires,
      });
    } catch (error) {
      await new RegistryClient({ baseUrl: this.server, token: result.token })
        .request("/connection", { method: "DELETE" })
        .catch(() => {});
      throw error;
    }
    if (
      this.saved.token &&
      this.saved.server === this.server &&
      this.saved.token !== result.token
    )
      await new RegistryClient({
        baseUrl: this.server,
        token: this.saved.token,
      })
        .request("/connection", { method: "DELETE" })
        .catch(() => {});
    await this.connect(this.flags);
    this.ui.show("Login concluído", [
      "✓ Conectado como " + result.user.name,
      "Provedor: " + (provider || "Sessão do navegador"),
      "Dispositivo: " + platform(),
      "Sua chave não será exibida.",
    ]);
    return result;
  }
  async send(file, type, flags = this.flags) {
    await this.session();
    const prepared = await this.ui.working("Analisando arquivo JLScript…", () =>
      sourceFile(file, { env: this.env }),
    );
    const name = flags.name || basename(prepared.entry, ".jls").toLowerCase();
    const data = {
      entry: prepared.entry,
      code: prepared.code,
      sha256: prepared.sha256,
      name,
      ...(type === "lib"
        ? {
            version: flags.version || "0.1.0",
            description:
              flags.description || "Biblioteca " + name + " em JLScript.",
          }
        : { description: flags.description || "" }),
    };
    const summary = [
      "Arquivo: " + prepared.path,
      "Nome: " + name,
      "Tipo: " + (type === "api" ? "API" : "Biblioteca"),
      prepared.validation,
      "SHA-256: " + prepared.sha256,
      "Criptografia de artefatos: Indisponível",
      "Dependências e segurança semântica: Não certificadas",
      type === "api"
        ? "O código será salvo, não iniciado."
        : "O código ficará público. Não envie credenciais.",
    ];
    if (
      this.ui.interactive &&
      !(await this.confirm("Confirmar envio", summary))
    )
      return { cancelled: true };
    const result = await this.ui.working("Enviando para o Registry…", () =>
      type === "api"
        ? this.client.sendApi(data, randomUUID())
        : this.client.publishLibrary(data, randomUUID()),
    );
    if (flags.json)
      this.ui.output.write(JSON.stringify(result, null, 2) + "\n");
    else if (type === "api")
      this.ui.show("API armazenada", [
        "Projeto salvo: " + result.project.name,
        "Estado: " + result.project.status,
        "Deployment: " + result.deployment.id,
        "SHA-256: " + result.deployment.sha256,
        "Hospedagem exige um runner isolado. O arquivo permanece salvo no backend.",
      ]);
    else
      this.ui.show("Biblioteca publicada", [
        "Publicado: " + result.name + "@" + result.version,
        "SHA-256: " + result.sha256,
        "Download: jlsr download " +
          result.name +
          " --version " +
          result.version,
        "Integração com jls install ainda não disponível.",
      ]);
    return result;
  }
  async resource(name, type, action = "status", flags = this.flags) {
    const apiActions = [
      "check",
      "port",
      "start",
      "stop",
      "restart",
      "enable",
      "disable",
      "status",
      "logs",
      "setting",
      "share",
      "delete",
      "restore",
    ];
    const libActions = [
      "check",
      "status",
      "logs",
      "setting",
      "share",
      "delete",
      "restore",
      "deprecate",
    ];
    if (!(type === "api" ? apiActions : libActions).includes(action))
      throw new Error(
        "Operação inválida para " + type + ". Consulte jlsr help " + type + ".",
      );
    await this.session();
    let result;
    if (action === "logs" && flags.live) return this.liveLogs(name, type);
    if (action === "status") result = await this.client.project(name, type);
    else if (action === "check")
      result = await this.client.projectCheck(name, type);
    else if (["port", "logs", "setting", "share"].includes(action))
      result = await this.client.request(
        `/${type === "api" ? "apis" : "libs"}/${encodeURIComponent(name)}/${action}`,
      );
    else {
      const current = await this.client.project(name, type).catch((e) => {
        if (action === "restore" && e.status === 404) return null;
        throw e;
      });
      if (
        ["delete", "disable", "stop", "restart"].includes(action) &&
        !(await this.confirm(
          action === "delete" ? "Arquivar projeto" : "Confirmar " + action,
          [
            name,
            action === "delete"
              ? "O histórico será preservado; restore permite recuperar."
              : "O estado oficial será alterado pelo backend.",
          ],
          {
            typedName:
              action === "delete" ? current?.project.name || name : null,
            double: action === "delete" || action === "disable",
          },
        ))
      )
        return { cancelled: true };
      result = await this.client.projectAction(
        name,
        type,
        action,
        current ? { revision: current.project.revision } : {},
        randomUUID(),
      );
    }
    this.print(
      result,
      `${type === "api" ? "API" : "Biblioteca"}: ${name} · ${action}`,
    );
    return result;
  }
  async liveLogs(name, type) {
    const path = `/${type === "api" ? "apis" : "libs"}/${encodeURIComponent(name)}/logs?limit=100`,
      seen = new Set();
    // Probe before entering the viewer: unavailable runtime logs must fail, not spin forever.
    let result = await this.client.request(path);
    this.ui.show("Logs: " + name, [
      "Eventos reais do backend. Esc / Ctrl+C para encerrar.",
    ]);
    return this.ui.cancellable(async (signal) => {
      while (!signal?.aborted) {
        for (const event of [...result.events].reverse()) {
          if (seen.has(event.id)) continue;
          seen.add(event.id);
          this.ui.output.write(
            clean(event.created) +
              " " +
              clean(event.kind) +
              " " +
              clean(event.message) +
              "\n",
          );
        }
        if (seen.size > 2000) {
          const recent = result.events.map((e) => e.id);
          seen.clear();
          recent.forEach((id) => seen.add(id));
        }
        await pause(2000, null, { signal });
        result = await this.client.request(path, { signal });
      }
      return { cancelled: true };
    });
  }
  async settings(patch) {
    await this.session();
    let settings = await this.client.settings();
    if (patch)
      settings = await this.client.updateSettings(
        { ...settings, ...patch },
        randomUUID(),
      );
    return settings;
  }
  async security() {
    const account = await this.session(),
      devices = await this.client.security();
    return {
      ...devices,
      account: account.user.name,
      sessionValid: true,
      registryTLS: new URL(this.server).protocol === "https:",
      artifactEncryption: false,
      credentialStorage: this.env.JLS_REG_TOKEN
        ? "Variável de ambiente"
        : this.saved.storage || "Conexão legada",
    };
  }
  async update() {
    const result = await this.client.request("/registry/cli/release");
    await this.cache.put(this.server + "/release", "metadata", result);
    this.print(result, "Atualização", "update");
    return result;
  }
  async download(name, flags) {
    if (!/^[a-z][a-z0-9_-]{1,63}$/.test(name || "") || !flags.version)
      throw new Error("Informe nome e --version.");
    const response = await this.client.request(
        "/libs/" +
          name +
          "/versions/" +
          encodeURIComponent(flags.version) +
          "/source",
        { anonymous: true, raw: true },
      ),
      bytes = Buffer.from(await response.arrayBuffer()),
      sha256 = createHash("sha256").update(bytes).digest("hex");
    if (sha256 !== response.headers.get("x-content-sha256"))
      throw new Error("Integridade inválida. Nada foi salvo.");
    const target = resolve(flags.out || name + ".jls");
    await writeFile(target, bytes, { flag: "wx" });
    await this.cache
      .put(this.server + "/" + name + "/" + flags.version, "downloads", {
        sha256,
        code: bytes.toString("utf8"),
      })
      .catch(() => {});
    this.ui.show("Download verificado", [
      "Código salvo: " + target,
      "SHA-256: " + sha256,
      "Revise o código antes de executar.",
    ]);
  }
  async run(args) {
    const { command, flags, positional } = parseArguments(args);
    this.flags = flags;
    if (flags["no-color"]) this.ui.color = false;
    if (["help", "--help", "-h"].includes(command)) {
      this.ui.show("JLS Registry Help", helpLines(positional[0]));
      return;
    }
    if (["version", "--version", "-v"].includes(command)) {
      if (flags.json)
        this.ui.output.write(
          JSON.stringify({
            cli: CLI_VERSION,
            jls: await runtimeVersion(this.env),
          }) + "\n",
        );
      else if (!this.ui.interactive)
        this.ui.output.write("jlsr " + CLI_VERSION + "\n");
      else
        this.ui.show("Versão", [
          "Registry CLI: v" + CLI_VERSION,
          await runtimeVersion(this.env),
        ]);
      return;
    }
    if (command === "cache") {
      if (positional[0] && positional[0] !== "clear")
        throw new Error("Use jlsr cache ou jlsr cache clear.");
      if (this.ui.interactive && !flags.json)
        return this.menus.cache(positional[0] === "clear");
      if (positional[0] === "clear" && !flags.yes)
        throw new Error("Limpeza não interativa exige --yes.");
      const result =
        positional[0] === "clear"
          ? await this.cache.clear()
          : await this.cache.stats();
      this.print(result, "Cache");
      return;
    }
    await this.connect(flags);
    if (command === "home") {
      const state = await this.ui.working("Consultando Registry…", () =>
        this.homeState(),
      );
      if (flags.json) {
        this.ui.output.write(
          JSON.stringify(
            { cli: CLI_VERSION, server: this.server, ...state },
            null,
            2,
          ) + "\n",
        );
        return;
      }
      return this.menus.home(state);
    }
    if (command === "login") {
      const providerName = positional[0],
        provider = providerName
          ? {
              g: "google",
              google: "google",
              gh: "github",
              github: "github",
              f: "facebook",
              facebook: "facebook",
            }[providerName.toLowerCase()]
          : null;
      if (providerName && !provider)
        throw new Error("Escolha google/g, github/gh ou facebook/f.");
      if (!providerName && this.ui.interactive) return this.menus.login();
      return this.login(provider);
    }
    if (command === "logout") {
      if (!this.saved.token) {
        await removeConnection(this.configPath, this.saved);
        this.ui.show("Logout", ["Não havia uma conexão local válida."]);
        return;
      }
      if (this.saved.server !== this.server)
        throw new Error("O servidor informado difere da conexão salva.");
      try {
        await new RegistryClient({
          baseUrl: this.saved.server,
          token: this.saved.token,
        }).request("/connection", { method: "DELETE" });
      } catch (error) {
        if (error.status !== 401) throw error;
      }
      await removeConnection(this.configPath, this.saved);
      await this.connect(flags);
      this.ui.show("Logout", ["Conexão local removida e chave revogada."]);
      return;
    }
    if (command === "download") return this.download(positional[0], flags);
    if (command === "whoami") {
      const result = await this.session();
      if (flags.json)
        this.ui.output.write(JSON.stringify(result.user, null, 2) + "\n");
      else
        this.ui.show("Minha conta", [
          ...resultLines(result, "whoami"),
          "Servidor: " + this.server,
        ]);
      return result;
    }
    if (["ls", "list", "-l", "status"].includes(command)) {
      await this.session();
      if (this.ui.interactive && !flags.json && command !== "status")
        return this.menus.projects(
          flags.api ? "api" : flags.lib ? "lib" : null,
        );
      const result = await this.client.projects({
        ...(flags.api ? { type: "api" } : flags.lib ? { type: "lib" } : {}),
        ...(flags.limit ? { limit: flags.limit } : {}),
        ...(flags.offset ? { offset: flags.offset } : {}),
      });
      if (flags.json || command === "status")
        this.ui.output.write(JSON.stringify(result, null, 2) + "\n");
      else this.ui.show("Meus projetos", listLines(result));
      return result;
    }
    if (["send", "publish", "deploy"].includes(command)) {
      const type =
        command === "publish"
          ? "lib"
          : command === "deploy"
            ? "api"
            : flags.api
              ? "api"
              : flags.lib
                ? "lib"
                : null;
      if (!type) throw new Error("Escolha --api ou --lib.");
      return this.send(positional[0], type, flags);
    }
    if (["setting", "settings"].includes(command)) {
      if (
        this.ui.interactive &&
        !flags.json &&
        !flags.language &&
        !flags.visibility
      )
        return this.menus.settings();
      this.print(
        await this.settings(
          flags.language || flags.visibility
            ? {
                ...(flags.language ? { language: flags.language } : {}),
                ...(flags.visibility
                  ? { defaultVisibility: flags.visibility }
                  : {}),
              }
            : null,
        ),
        "Configurações",
        "settings",
      );
      return;
    }
    if (command === "security") {
      if (this.ui.interactive && !flags.json) return this.menus.security();
      this.print(await this.security(), "Segurança");
      return;
    }
    if (["update", "-up"].includes(command)) return this.update();
    if (command === "decrypt") {
      if (!positional[0] || (!flags.api && !flags.lib))
        throw new Error("Use jlsr decrypt <nome> --api ou --lib.");
      await this.session();
      return this.client.request(
        `/${flags.api ? "apis" : "libs"}/${encodeURIComponent(positional[0])}/decrypt`,
        { method: "POST", data: {} },
      );
    }
    if (flags.api || flags.lib) {
      if (positional[0] === "setting" && this.ui.interactive && !flags.json)
        return this.menus.projectSettings(command, flags.api ? "api" : "lib");
      return this.resource(
        command,
        flags.api ? "api" : "lib",
        positional[0] || "status",
        flags,
      );
    }
    throw new Error("Comando desconhecido. Use jlsr help.");
  }
}
