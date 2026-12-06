import {
  REGISTRY_VERSION,
  COMMANDS,
  CAPABILITIES,
} from "../shared/contract.mjs";
const operation = (summary, secured = false) => ({
  summary,
  ...(secured ? { security: [{ session: [] }, { bearer: [] }] } : {}),
  responses: {
    200: { description: "Estado oficial retornado pelo backend" },
    400: { description: "Requisição inválida" },
    401: { description: "Sessão ausente, expirada ou revogada" },
    409: { description: "Conflito de revisão ou idempotência" },
    503: { description: "Capacidade ou infraestrutura indisponível" },
  },
});
const paths = {};
for (const [path, methods, summary, secured] of [
  ["/health", ["get"], "Saúde e capacidades do serviço", false],
  ["/me", ["get"], "Conta e sessão do cliente", true],
  ["/auth/session", ["get"], "Sessão do navegador, inclusive anônima", false],
  ["/auth/register", ["post"], "Cadastro por e-mail", false],
  [
    "/auth/registration",
    ["get", "post"],
    "Perfil social com confirmação explícita",
    false,
  ],
  ["/auth/login", ["post"], "Login por e-mail", false],
  ["/auth/logout", ["post"], "Encerrar sessão web", true],
  ["/auth/device", ["post"], "Criar autorização de dispositivo", false],
  [
    "/auth/device/poll",
    ["post"],
    "Consultar autorização com segredo de uso único",
    false,
  ],
  ["/auth/device/approve", ["post"], "Autorizar no navegador", true],
  ["/projects", ["get"], "Projetos paginados da conta", true],
  ["/apis", ["post"], "Publicar novo deployment de API", true],
  [
    "/libs",
    ["get", "post"],
    "Catálogo público ou publicação autenticada",
    false,
  ],
  [
    "/settings",
    ["get", "patch"],
    "Configurações compartilhadas e revisão",
    true,
  ],
  ["/security/sessions", ["get"], "Chaves e dispositivos ativos", true],
  ["/events/stream", ["get"], "SSE autenticado e restrito à conta", true],
  ["/commands", ["get"], "Documentação oficial de comandos", false],
]) {
  paths[`/api/v1${path}`] = Object.fromEntries(
    methods.map((m) => [m, operation(summary, secured)]),
  );
}
for (const kind of ["apis", "libs"])
  for (const action of [
    "status",
    "check",
    "port",
    "start",
    "stop",
    "restart",
    "enable",
    "disable",
    "delete",
    "restore",
    "deprecate",
    "decrypt",
  ]) {
    if (kind === "apis" && action === "deprecate") continue;
    if (
      kind === "libs" &&
      ["port", "start", "stop", "restart", "enable", "disable"].includes(action)
    )
      continue;
    const get = ["status", "check", "port"].includes(action);
    const path = `/api/v1/${kind}/{id}/${action}`;
    paths[path] = {
      [get ? "get" : "post"]: {
        ...operation(`Operação ${action} de ${kind}`, true),
        parameters: [
          {
            name: "id",
            in: "path",
            required: true,
            schema: { type: "string" },
          },
        ],
      },
    };
  }
const jsonBody = (schema) => ({
  required: true,
  content: { "application/json": { schema } },
});
const string = (extra = {}) => ({ type: "string", ...extra });
const sourceSchema = {
  type: "object",
  required: ["name", "code"],
  properties: {
    name: string({ pattern: "^[a-z][a-z0-9_-]{1,63}$" }),
    code: string({ minLength: 1, maxLength: 524288 }),
    entry: string({ pattern: "^[A-Za-z0-9_.-]+\\.jls$" }),
    description: string({ maxLength: 400 }),
    sha256: string({ pattern: "^[a-f0-9]{64}$" }),
  },
};
paths["/api/v1/apis"].post.requestBody = jsonBody(sourceSchema);
paths["/api/v1/apis"].post.responses[201] = {
  description: "Deployment armazenado; não implica runtime ativo.",
};
paths["/api/v1/libs"].post.security = [{ session: [] }, { bearer: [] }];
paths["/api/v1/libs"].post.requestBody = jsonBody({
  ...sourceSchema,
  required: ["name", "version", "description", "code"],
  properties: {
    ...sourceSchema.properties,
    version: string({ maxLength: 60 }),
    description: string({ minLength: 10, maxLength: 400 }),
  },
});
paths["/api/v1/libs"].post.responses[201] = {
  description: "Versão imutável publicada.",
};
paths["/api/v1/settings"].patch.requestBody = jsonBody({
  type: "object",
  required: ["revision"],
  properties: {
    revision: { type: "integer", minimum: 1 },
    language: { enum: ["pt-BR", "en-US"] },
    defaultVisibility: { enum: ["PRIVATE", "PUBLIC", "UNLISTED"] },
    encryptionDefault: { const: false },
  },
});
for (const path of ["/api/v1/projects", "/api/v1/libs"])
  paths[path].get.parameters = [
    {
      name: "limit",
      in: "query",
      schema: { type: "integer", minimum: 1, maximum: 100, default: 40 },
    },
    {
      name: "offset",
      in: "query",
      schema: { type: "integer", minimum: 0, maximum: 100000 },
    },
    { name: "q", in: "query", schema: string({ maxLength: 100 }) },
  ];
for (const [path, methods] of Object.entries(paths))
  for (const [method, operation] of Object.entries(methods)) {
    operation.operationId = method + "_" + path.replace(/[^a-zA-Z0-9]+/g, "_");
    if (["post", "patch", "delete"].includes(method))
      operation.parameters = [
        ...(operation.parameters || []),
        {
          name: "X-CSRF-Token",
          in: "header",
          description: "Obrigatório nas escritas com sessão web.",
          schema: string(),
        },
        ...(path.includes("/apis") ||
        path === "/api/v1/settings" ||
        path.startsWith("/api/v1/libs")
          ? [
              {
                name: "Idempotency-Key",
                in: "header",
                description: "Chave estável da operação por até 24h.",
                schema: string({ minLength: 8, maxLength: 128 }),
              },
            ]
          : []),
      ];
    for (const status of [400, 401, 403, 404, 409, 422, 429, 500, 503])
      operation.responses[status] ??= {
        description: "Erro estruturado do Registry",
        content: {
          "application/json": {
            schema: { $ref: "#/components/schemas/Error" },
          },
        },
      };
  }
export const openapi = {
  openapi: "3.1.0",
  info: {
    title: "JLS Registry API",
    version: REGISTRY_VERSION,
    description:
      "Backend é a única fonte de estado. Recursos indisponíveis geram erro explícito; nunca sucesso simulado.",
  },
  servers: [{ url: "/" }],
  paths,
  components: {
    securitySchemes: {
      session: { type: "apiKey", in: "cookie", name: "jls_session" },
      bearer: { type: "http", scheme: "bearer" },
    },
    schemas: {
      Error: {
        type: "object",
        required: ["error"],
        properties: {
          error: {
            type: "object",
            required: ["code", "message", "requestId"],
            properties: {
              code: { type: "string" },
              message: { type: "string" },
              requestId: { type: "string" },
              details: { type: "object" },
            },
          },
        },
      },
    },
  },
  "x-jlsr-commands": COMMANDS,
  "x-jls-capabilities": CAPABILITIES,
};
