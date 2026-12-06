import { CLI_VERSION, STATE_LABELS } from "../shared/contract.mjs";
import { runtimeVersion } from "./source.mjs";
import { statusLines, resultLines } from "./presentation.mjs";
import { ExitCLI, clean } from "./terminal.mjs";
import { randomUUID } from "node:crypto";
const option = (label, value) => ({ label, value });
const bytes = (n) => (n / 1024).toFixed(1) + " KiB";

export class RegistryMenus {
  constructor(app) {
    this.app = app;
    this.ui = app.ui;
  }
  async safely(task) {
    try {
      return await task();
    } catch (error) {
      if (error instanceof ExitCLI) throw error;
      await this.ui.page("Não foi possível concluir", [
        ...error.message.split(/\r?\n/),
        ...(error.code ? ["Código: " + error.code] : []),
        ...(error.requestId ? ["Request ID: " + error.requestId] : []),
      ]);
    }
  }
  async pause() {
    if (this.ui.interactive)
      await this.ui.choose(
        "JLS Registry",
        ["Operação concluída."],
        [option("Continuar", "back")],
      );
  }
  async open(path) {
    const url = this.app.server + path;
    this.ui.show("Navegador", [url]);
    if (!(await this.app.browser(url)))
      await this.ui.page("Abrir manualmente", [url]);
  }
  async home(state) {
    const jls = await runtimeVersion(this.app.env);
    while (true) {
      const connected = !!state.account,
        lines = [
          "Registry CLI: v" + CLI_VERSION,
          jls,
          "",
          "Conta: " + (state.account?.user.name || "Não conectado"),
          "Registry: " + (state.health ? "Conectado" : "Indisponível"),
          "Servidor: " + this.app.server,
          ...(state.error ? ["", state.error] : []),
        ];
      const options = connected
        ? [
            option("Minhas APIs", "apis"),
            option("Minhas bibliotecas", "libs"),
            option("Enviar projeto", "send"),
            option("Segurança", "security"),
            option("Configurações", "settings"),
            option("Conta", "account"),
            option("Cache", "cache"),
            option("Atualizar conexão", "refresh"),
            option("Sair", "exit"),
          ]
        : [
            option("Entrar", "login"),
            option("Criar conta", "register"),
            option("Documentação", "docs"),
            option("Configurações", "settings"),
            option("Ver versão", "version"),
            option("Atualizar conexão", "refresh"),
            option("Sair", "exit"),
          ];
      if (!this.ui.interactive) {
        this.ui.show(
          "JLS Registry",
          lines.concat([
            "",
            ...options.map((o, i) => (i === 0 ? "> " : "  ") + o.label),
            "",
            "Abra em um terminal interativo para navegar com ↑↓ e Enter.",
            "Comandos diretos: jlsr login · jlsr help",
          ]),
        );
        return;
      }
      const action = await this.ui.choose("JLS Registry", lines, options);
      if (!action || action === "exit") return;
      await this.safely(async () => {
        if (action === "login") await this.login();
        if (action === "register") await this.open("/?register=1");
        if (action === "docs") await this.open("/docs/registry");
        if (action === "apis" || action === "libs")
          await this.projects(action === "apis" ? "api" : "lib");
        if (action === "send") await this.send();
        if (action === "settings") await this.settings();
        if (action === "security") await this.security();
        if (action === "cache") await this.cache();
        if (action === "account") await this.account();
        if (action === "version")
          await this.ui.page("Versão", ["Registry CLI: v" + CLI_VERSION, jls]);
      });
      state = await this.app.homeState();
    }
  }
  async login() {
    while (true) {
      const provider = await this.ui.choose(
        "Login",
        [
          "Escolha como deseja entrar.",
          "A autorização será concluída no navegador.",
        ],
        [
          option("GitHub", "github"),
          option("Google", "google"),
          option("Facebook", "facebook"),
          option("Conta do Registry / e-mail", "registry"),
          option("Criar conta", "register"),
          option("Cancelar", "cancel"),
        ],
      );
      if (!provider || provider === "cancel") return;
      if (provider === "register") {
        await this.open("/?register=1");
        continue;
      }
      const result = await this.safely(() =>
        this.app.login(provider === "registry" ? null : provider),
      );
      if (result?.status === "approved") {
        await this.pause();
        return;
      }
    }
  }
  async account() {
    const result = await this.app.session();
    const choice = await this.ui.choose(
      "Minha conta",
      resultLines(result, "whoami"),
      [
        option("Voltar", "back"),
        option("Sair da conta neste dispositivo", "logout"),
      ],
    );
    if (
      choice === "logout" &&
      (await this.app.confirm("Sair da conta", [
        "Somente a chave salva neste dispositivo será revogada.",
      ]))
    ) {
      await this.app.run(["logout", "--server", this.app.server]);
      await this.pause();
    }
  }
  async send() {
    await this.app.session();
    const type = await this.ui.choose(
      "Enviar projeto",
      ["Um arquivo .jls por envio. Pastas/multifile ainda indisponíveis."],
      [
        option("API", "api"),
        option("Biblioteca pública", "lib"),
        option("Cancelar", "cancel"),
      ],
    );
    if (!type || type === "cancel") return;
    const path = await this.ui.ask("Caminho do arquivo .jls");
    if (!path.trim()) return;
    const name = await this.ui.ask("Nome (vazio usa o nome do arquivo)");
    let version, description;
    if (type === "lib") {
      version = await this.ui.ask("Versão SemVer (vazio usa 0.1.0)");
      description = await this.ui.ask("Descrição pública");
    }
    await this.app.send(path.trim(), type, {
      ...this.app.flags,
      ...(name ? { name } : {}),
      ...(version ? { version } : {}),
      ...(description ? { description } : {}),
    });
    await this.pause();
  }
  async projects(type = null) {
    await this.app.session();
    let offset = 0;
    while (true) {
      const result = await this.app.client.projects({
        ...(type ? { type } : {}),
        limit: "15",
        offset: String(offset),
      });
      const choices = result.projects.map((p) =>
        option(
          `${p.type === "api" ? "API" : "LIB"}  ${clean(p.name)}  ${p.latestVersion || ""}  ${STATE_LABELS[p.status] || clean(p.status)}`,
          p,
        ),
      );
      if (result.pagination.nextOffset !== null)
        choices.push(option("Próxima página", "next"));
      if (offset) choices.push(option("Página anterior", "previous"));
      choices.push(option("Atualizar", "refresh"), option("Voltar", "back"));
      const selected = await this.ui.choose(
        type === "api"
          ? "Minhas APIs"
          : type === "lib"
            ? "Minhas bibliotecas"
            : "Meus projetos",
        [
          result.pagination.total + " projeto(s) no backend.",
          ...(!result.projects.length ? ["Nenhum projeto nesta página."] : []),
        ],
        choices,
      );
      if (!selected || selected === "back") return;
      if (selected === "next") {
        offset = result.pagination.nextOffset;
        continue;
      }
      if (selected === "previous") {
        offset = Math.max(0, offset - 15);
        continue;
      }
      if (selected === "refresh") continue;
      await this.safely(() => this.project(selected));
    }
  }
  async project(project) {
    while (true) {
      const { project: p } = await this.app.client.project(
        project.id,
        project.type,
      );
      const actions = [
        "status",
        "check",
        "logs",
        "setting",
        "share",
        ...(p.type === "api"
          ? [
              "port",
              "start",
              "stop",
              "restart",
              p.status === "DISABLED" ? "enable" : "disable",
            ]
          : []),
        "delete",
      ];
      const names = {
        status: "Status",
        check: "Check / integridade",
        logs: "Logs",
        setting: "Configurações",
        share: "Compartilhar",
        port: "Porta",
        start: "Iniciar (requer runner)",
        stop: "Parar (requer runner)",
        restart: "Reiniciar (requer runner)",
        enable: "Habilitar",
        disable: "Desativar",
        delete: "Excluir / arquivar",
      };
      const action = await this.ui.choose(
        (p.type === "api" ? "API: " : "Biblioteca: ") + p.name,
        statusLines(p),
        actions
          .map((a) => option(names[a], a))
          .concat(option("Voltar", "back")),
      );
      if (!action || action === "back") return;
      if (action === "setting") {
        await this.safely(() => this.projectSettings(p.id, p.type));
        continue;
      }
      const result = await this.safely(() =>
        this.app.resource(p.id, p.type, action),
      );
      if (result && !result.cancelled) {
        await this.pause();
        if (action === "delete") return;
      }
    }
  }
  async projectSettings(name, type) {
    while (true) {
      const { project } = await this.app.client.project(name, type);
      const action = await this.ui.choose(
        "Configurações: " + project.name,
        statusLines(project),
        [
          option("Geral / descrição", "description"),
          option("Visibilidade", "visibility"),
          option("Criptografia", "encryption"),
          option("Logs", "logs"),
          option("Compartilhamento", "share"),
          ...(type === "api"
            ? [
                option("Porta", "port"),
                option("Variáveis, domínio e limites", "runtime"),
              ]
            : [option("Versões e instalação", "versions")]),
          option("Voltar", "back"),
        ],
      );
      if (!action || action === "back") return;
      await this.safely(async () => {
        if (action === "description") {
          const description = await this.ui.ask(
            "Descrição (até 400 caracteres)",
            { initial: project.description },
          );
          if (description.length > 400)
            throw new Error("Descrição excede 400 caracteres.");
          await this.app.client.request(
            `/${type === "api" ? "apis" : "libs"}/${encodeURIComponent(project.id)}`,
            {
              method: "PATCH",
              data: { revision: project.revision, description },
              idempotencyKey: randomUUID(),
            },
          );
        } else if (action === "visibility") {
          if (type === "lib")
            return this.ui.page("Visibilidade", [
              "Bibliotecas privadas ainda não estão disponíveis. Esta biblioteca é pública.",
            ]);
          const visibility = await this.ui.choose(
            "Visibilidade da API",
            ["Altera o metadado do projeto, não inicia um runtime."],
            ["PRIVATE", "PUBLIC", "UNLISTED"].map((v) => option(v, v)),
          );
          if (visibility)
            await this.app.client.request(
              "/apis/" + encodeURIComponent(project.id),
              {
                method: "PATCH",
                data: { revision: project.revision, visibility },
                idempotencyKey: randomUUID(),
              },
            );
        } else if (["logs", "share", "port"].includes(action)) {
          await this.app.resource(project.id, type, action);
          await this.pause();
        } else if (action === "versions") {
          const result = await this.app.client.request(
            "/libs/" + encodeURIComponent(project.name) + "/versions",
          );
          await this.ui.page(
            "Versões",
            result.versions
              .map((v) => v.version + " · " + v.sha256)
              .concat(
                "Download: jlsr download " +
                  project.name +
                  " --version <versão>",
                "Integração com jls install ainda indisponível.",
              ),
          );
        } else
          await this.ui.page("Recurso indisponível", [
            action === "encryption"
              ? "Criptografia de artefatos não foi implementada no backend."
              : "Runtime isolado e gestão de variáveis/domínios/limites ainda não disponíveis.",
            "Nenhuma configuração foi alterada.",
          ]);
      });
    }
  }
  async settings() {
    while (true) {
      const action = await this.ui.choose(
        "JLS Registry Settings",
        ["Configurações de conta usam o mesmo backend do site."],
        [
          "Conta",
          "Segurança",
          "Criptografia",
          "APIs",
          "Bibliotecas",
          "Privacidade",
          "Dados",
          "Compartilhamento",
          "Deploy",
          "Rede",
          "Cache",
          "Logs",
          "Autenticação",
          "Dispositivos",
          "Aparência",
          "Atualizações",
          "Restaurar padrões",
          "Voltar",
        ].map((v) => option(v, v)),
      );
      if (!action || action === "Voltar") return;
      await this.safely(async () => {
        if (action === "Conta") return this.account();
        if (action === "Segurança" || action === "Dispositivos")
          return this.security();
        if (action === "Cache") return this.cache();
        if (action === "APIs" || action === "Bibliotecas")
          return this.projects(action === "APIs" ? "api" : "lib");
        if (action === "Autenticação") return this.login();
        if (action === "Atualizações") {
          await this.app.update();
          return this.pause();
        }
        if (action === "Rede")
          return this.ui.page("Rede", [
            "Servidor: " + this.app.server,
            "Transporte Registry: " +
              (this.app.server.startsWith("https:")
                ? "HTTPS"
                : "HTTP local de desenvolvimento"),
            "Destino remoto exige HTTPS.",
            "Use --server <origem> ou JLS_REG_SERVER para selecionar o backend.",
          ]);
        if (action === "Aparência")
          return this.ui.page("Aparência", [
            "Tema: cores do próprio terminal.",
            "NO_COLOR=1 ou --no-color desabilitam as cores.",
            "JLSR_ASCII=1 usa bordas ASCII.",
            "A aparência não altera configurações de projeto no backend.",
          ]);
        if (action === "Privacidade") {
          const current = await this.app.settings();
          const choice = await this.ui.choose(
            "Preferências da conta",
            resultLines(current, "settings"),
            [
              option("Idioma preferido", "language"),
              option("Visibilidade inicial de APIs", "visibility"),
              option("Voltar", "back"),
            ],
          );
          if (choice === "language" || choice === "visibility") {
            const items =
              choice === "language"
                ? ["pt-BR", "en-US"]
                : ["PRIVATE", "PUBLIC", "UNLISTED"];
            const value = await this.ui.choose(
              choice === "language"
                ? "Idioma preferido"
                : "Visibilidade inicial",
              [],
              items.map((v) => option(v, v)),
            );
            if (value) {
              await this.app.client.updateSettings(
                {
                  ...current,
                  [choice === "language" ? "language" : "defaultVisibility"]:
                    value,
                },
                randomUUID(),
              );
              await this.ui.page("Preferências salvas", [
                "O site receberá a atualização por evento do backend.",
              ]);
            }
          }
          return;
        }
        if (action === "Restaurar padrões") {
          const current = await this.app.settings();
          if (
            await this.app.confirm(
              "Restaurar configurações",
              [
                "Idioma: pt-BR",
                "Visibilidade inicial: PRIVATE",
                "Não altera projetos existentes, conta ou credenciais.",
              ],
              { double: true },
            )
          )
            await this.app.client.updateSettings(
              { ...current, language: "pt-BR", defaultVisibility: "PRIVATE" },
              randomUUID(),
            );
          return;
        }
        if (action === "Logs") {
          const result = await this.app.client.request("/events?limit=20");
          return this.ui.page("Auditoria da conta", resultLines(result));
        }
        if (action === "Dados") {
          const result = await this.app.session();
          return this.ui.page("Dados da conta", [
            result.user.name,
            result.user.email,
            "Exportação e remoção da conta ainda não disponíveis.",
          ]);
        }
        await this.ui.page(action, [
          action === "Criptografia"
            ? "Criptografia de artefatos: Não implementada."
            : action === "Compartilhamento"
              ? "ACL/compartilhamento: Não implementados."
              : "Runtime de hospedagem: Não configurado.",
          "O comando não apresentará sucesso fictício.",
        ]);
      });
    }
  }
  async security() {
    const result = await this.app.security();
    await this.ui.page("Diagnóstico de segurança", [
      "Conta: " + result.account,
      "Sessão: Válida",
      "Registry: Autenticado",
      "Transporte Registry: " +
        (result.registryTLS ? "HTTPS" : "HTTP local; não é TLS"),
      "Armazenamento da chave: " + result.credentialStorage,
      "Criptografia dos artefatos: Não disponível",
      ...resultLines(result),
      "",
      "Revogue esta conexão com jlsr logout.",
      "Gerencie outros dispositivos pelo site.",
    ]);
  }
  async cache(clearImmediately = false) {
    while (true) {
      const stats = await this.app.cache.stats(),
        lines = [
          "Metadata pública: " + bytes(stats.metadata),
          "Downloads públicos em cache: " + bytes(stats.downloads),
          "Total: " + bytes(stats.total),
          "Arquivos: " + stats.files,
          "Sessões e credenciais: Nunca incluídas no cache.",
          "Código enviado e arquivos baixados pelo usuário não serão removidos.",
        ];
      let action = clearImmediately
        ? "all"
        : await this.ui.choose("Cache", lines, [
            option("Limpar metadata", "metadata"),
            option("Limpar downloads em cache", "downloads"),
            option("Limpar tudo", "all"),
            option("Voltar", "back"),
          ]);
      clearImmediately = false;
      if (!action || action === "back") return;
      if (await this.app.confirm("Limpar cache", lines)) {
        const result = await this.app.cache.clear(
          action === "all" ? undefined : action,
        );
        await this.ui.page("Cache limpo", [
          result.files + " arquivo(s) gerenciado(s) removido(s).",
          bytes(result.bytes) + " liberados.",
          "A sessão e os projetos foram preservados.",
        ]);
      }
    }
  }
}
