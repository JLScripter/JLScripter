import { CLI_VERSION, STATE_LABELS, COMMANDS } from "../shared/contract.mjs";
import { clean } from "./terminal.mjs";
const label = (name, value) =>
  `${name}: ${value === null || value === undefined ? "Não disponível" : clean(value)}`;
export function statusLines(p) {
  const lines = [
    label("Nome", p.name),
    label("Tipo", p.type === "api" ? "API" : "Biblioteca"),
    label("Estado", STATE_LABELS[p.status] || p.status),
    label("Visibilidade", p.visibility),
    label("Revisão", p.revision),
    label("Criptografia", p.encryption?.enabled ? "Ativada" : "Não habilitada"),
  ];
  if (p.type === "api")
    lines.push(
      label("Runtime", p.runtimeState),
      label("Health", p.healthState),
      label("Porta interna", p.internalPort),
      label("URL pública", p.publicURL),
      label("Deployment", p.activeDeploymentId),
    );
  else lines.push(label("Versão", p.latestVersion));
  return lines;
}
export function resultLines(result, kind = "") {
  if (kind === "whoami")
    return [
      label("Conta", result.user.name),
      label("E-mail", result.user.email),
      "Estado: Conectado",
      "Sessão: Válida",
      label("Provedor", result.session?.provider || "Não informado"),
      label("Dispositivo", result.session?.deviceName || "Não informado"),
    ];
  if (kind === "settings")
    return [
      label("Idioma preferido", result.language),
      label("Visibilidade inicial", result.defaultVisibility),
      label("Revisão", result.revision),
      label(
        "Criptografia automática",
        result.encryptionDefault ? "Ativada" : "Indisponível",
      ),
    ];
  if (kind === "update")
    return [
      label("CLI instalada", CLI_VERSION),
      label("Versão informada pelo backend", result.version),
      label("Canal", result.channel),
      result.reason || "Instalação automática não disponibilizada.",
    ];
  if (result.events)
    return result.events.length
      ? result.events.map(
          (e) => `${clean(e.created)}  ${clean(e.kind)}  ${clean(e.message)}`,
        )
      : ["Nenhum evento registrado."];
  if (result.sessions)
    return [
      "Dispositivos e chaves ativas: " + result.sessions.length,
      ...result.sessions.flatMap((s) => [
        "",
        label("Dispositivo", s.device_name || s.label),
        label("Plataforma", s.platform),
        label("Provedor", s.provider || "Não informado"),
        label("Expira", new Date(s.expires).toISOString()),
        label("Permissões", s.scopes?.join(", ")),
      ]),
    ];
  if (result.reason)
    return [
      label("Porta interna", result.internalPort),
      label("URL pública", result.publicURL),
      label("Motivo", result.reason),
    ];
  const lines = result.project ? statusLines(result.project) : [];
  if (result.integrity)
    lines.push(
      label(
        "Integridade SHA-256",
        result.integrity === "valid" ? "Verificada" : "Inválida",
      ),
    );
  if (result.runtime)
    lines.push(
      label("Runtime verificado", result.runtime),
      label("Health verificado", result.health),
      label("TLS da API", result.tls),
    );
  if (result.registered !== undefined)
    lines.push(
      label("Registrada", result.registered ? "Sim" : "Não"),
      label("Disponível", result.published ? "Sim" : "Não"),
      "Integração com jls install: Ainda não disponível",
    );
  return lines.length
    ? lines
    : Object.entries(result)
        .filter(([, v]) => typeof v !== "object" || v === null)
        .map(([k, v]) => label(k, v));
}
export function listLines(result) {
  return [
    "APIs",
    ...result.projects
      .filter((p) => p.type === "api")
      .map(
        (p) =>
          `${clean(p.name).padEnd(26)} ${STATE_LABELS[p.status] || clean(p.status)}`,
      ),
    "",
    "Bibliotecas",
    ...result.projects
      .filter((p) => p.type === "lib")
      .map(
        (p) =>
          `${clean(p.name).padEnd(26)} ${clean(p.latestVersion || "—")}  ${STATE_LABELS[p.status] || clean(p.status)}`,
      ),
    "",
    `${result.projects.length} de ${result.pagination.total} projeto(s).`,
    ...(result.pagination.nextOffset !== null
      ? ["Próxima página: jlsr ls --offset " + result.pagination.nextOffset]
      : []),
  ];
}
export function helpLines(topic) {
  const groups = {
    api: (c) => c.syntax.includes("--api"),
    lib: (c) => c.syntax.includes("--lib"),
    send: (c) => c.syntax.startsWith("jlsr send"),
  };
  if (topic && !groups[topic])
    throw new Error("Ajuda disponível: api, lib ou send.");
  return COMMANDS.filter(groups[topic] || (() => true))
    .flatMap((c) => [c.syntax, "  " + c.description, ""])
    .concat([
      "Aliases: jls-registry e jls-reg.",
      "Automação: --json e --yes; sem TTY nenhum menu bloqueia.",
      "Pastas/multifile, runner, criptografia de artefatos e ACL ainda não disponíveis.",
    ]);
}
