import { hash, random, now } from "../auth.mjs";
import { fail, pagination, pageInfo } from "../http.mjs";
import { projectName, sourceInput, semver } from "../validation.mjs";
import { ProjectService } from "../projects.mjs";
import { official } from "./catalog.mjs";

// Reuse the public project representation. D1 writes use atomic batches rather
// than SQLite's interactive transaction callback, which D1 deliberately forbids.
export class CloudProjects {
  constructor(db) {
    this.db = db;
  }
  view(row) {
    return ProjectService.prototype.view(row);
  }
  async find(user, reference, type, { deleted = false } = {}) {
    const rows = await this.db.all(
      `SELECT p.*,(SELECT v.version FROM versions v JOIN packages pk ON pk.name=v.name
      WHERE pk.project_id=p.id ORDER BY v.created DESC,v.rowid DESC LIMIT 1) AS latestVersion
      FROM projects p WHERE owner_id=? AND (id=? OR slug=?) ${type ? "AND type=?" : ""} ${deleted ? "" : "AND deleted_at IS NULL"}`,
      user.id,
      reference,
      reference,
      ...(type ? [type] : []),
    );
    if (rows.length !== 1)
      fail(
        rows.length ? 409 : 404,
        "Projeto não encontrado nesta conta ou tipo ambíguo.",
        "REG_PROJECT_NOT_FOUND",
      );
    return rows[0];
  }
  async list(user, params) {
    const page = pagination(params),
      type = params.get("type"),
      q = (params.get("q") || "").trim();
    if ((type && !["api", "lib"].includes(type)) || q.length > 100)
      fail(400, "Filtro de projetos inválido.");
    const where =
      "owner_id=? AND deleted_at IS NULL" +
      (type ? " AND type=?" : "") +
      (q
        ? " AND (instr(lower(slug),lower(?))>0 OR instr(lower(description),lower(?))>0)"
        : "");
    const args = [user.id, ...(type ? [type] : []), ...(q ? [q, q] : [])];
    const rows = await this.db.all(
      `SELECT projects.*,(SELECT v.version FROM versions v JOIN packages p ON p.name=v.name
      WHERE p.project_id=projects.id ORDER BY v.created DESC,v.rowid DESC LIMIT 1) AS latestVersion FROM projects
      WHERE ${where} ORDER BY created_at DESC,id LIMIT ? OFFSET ?`,
      ...args,
      page.limit,
      page.offset,
    );
    return {
      projects: rows.map((p) => this.view(p)),
      pagination: pageInfo(
        (
          await this.db.get(
            `SELECT count(*) AS n FROM projects WHERE ${where}`,
            ...args,
          )
        ).n,
        page,
      ),
    };
  }
  async settings(user) {
    const row = await this.db.get(
      "SELECT * FROM user_settings WHERE user_id=?",
      user.id,
    );
    if (!row)
      fail(
        503,
        "Configurações da conta indisponíveis.",
        "REG_STORAGE_UNAVAILABLE",
      );
    return {
      language: row.language,
      defaultVisibility: row.default_visibility,
      encryptionDefault: false,
      revision: row.revision,
      updatedAt: row.updated_at,
    };
  }
  revisionGuard(user, row) {
    return this.db.guard(
      "EXISTS(SELECT 1 FROM projects WHERE id=? AND owner_id=? AND revision=?)",
      [row.id, user.id, row.revision],
    );
  }
  async quota(user, bytes, isNew) {
    const predicate = `(SELECT count(*) FROM projects WHERE owner_id=?) + ? <= 100 AND
      (SELECT coalesce(sum(length(cast(code AS BLOB))),0) FROM deployments WHERE owner=?) +
      (SELECT coalesce(sum(length(cast(v.code AS BLOB))),0) FROM versions v JOIN packages p ON p.name=v.name WHERE p.owner=?) + ? <= ?`;
    const args = [
      user.id,
      isNew ? 1 : 0,
      user.id,
      user.id,
      bytes,
      50 * 1024 * 1024,
    ];
    const valid = await this.db.get(
      "SELECT (" + predicate + ") AS ok",
      ...args,
    );
    if (!valid.ok)
      fail(
        429,
        "Cota de 100 projetos ou 50 MiB atingida.",
        "REG_STORAGE_QUOTA",
      );
    return this.db.guard(predicate, args);
  }
  async updateSettings(user, data) {
    const current = await this.settings(user);
    if (data.revision !== current.revision)
      fail(
        409,
        "Configuração alterada por outro cliente.",
        "REG_SETTINGS_REVISION_CONFLICT",
      );
    if (
      data.encryptionDefault !== undefined &&
      data.encryptionDefault !== false
    )
      fail(503, "Criptografia não configurada.", "REG_CRYPTO_UNAVAILABLE");
    const language = data.language ?? current.language,
      visibility = data.defaultVisibility ?? current.defaultVisibility;
    if (
      !["pt-BR", "en-US"].includes(language) ||
      !["PRIVATE", "PUBLIC", "UNLISTED"].includes(visibility)
    )
      fail(400, "Configuração inválida.");
    const guard = this.db.guard(
      "EXISTS(SELECT 1 FROM user_settings WHERE user_id=? AND revision=?)",
      [user.id, current.revision],
    );
    const updatedAt = now();
    return {
      statements: [
        guard[0],
        [
          "UPDATE user_settings SET language=?,default_visibility=?,revision=revision+1,updated_at=? WHERE user_id=?",
          [language, visibility, updatedAt, user.id],
        ],
        this.db.event(user, "Configurações atualizadas.", {
          kind: "settings.changed",
        }),
        guard[1],
      ],
      result: {
        language,
        defaultVisibility: visibility,
        encryptionDefault: false,
        revision: current.revision + 1,
        updatedAt,
      },
    };
  }
  async publishApi(user, data) {
    sourceInput(data);
    const name = projectName(data.name, official, { type: "api" }),
      digest = hash(data.code);
    if (data.sha256 && data.sha256 !== digest)
      fail(422, "Hash do código não confere.", "REG_UPLOAD_HASH_MISMATCH");
    let row = await this.db.get(
      "SELECT * FROM projects WHERE owner_id=? AND slug=? AND type='api'",
      user.id,
      name,
    );
    if (row?.deleted_at)
      fail(
        409,
        "Projeto arquivado. Restaure antes de publicar.",
        "REG_PROJECT_DELETED",
      );
    const quota = await this.quota(user, Buffer.byteLength(data.code), !row),
      created = now(),
      id = random(12),
      commands = [quota[0]];
    const revision = row ? this.revisionGuard(user, row) : null;
    if (revision) commands.push(revision[0]);
    if (!row) {
      row = {
        id,
        owner_id: user.id,
        slug: name,
        type: "api",
        description: String(data.description || "").slice(0, 400),
        visibility: (await this.settings(user)).defaultVisibility,
        status: "READY",
        created_at: created,
        updated_at: created,
        deleted_at: null,
        revision: 1,
      };
      commands.push([
        "INSERT INTO projects(id,owner_id,slug,type,description,visibility,status,created_at,updated_at) VALUES(?,?,?,?,?,?,?,?,?)",
        [
          id,
          user.id,
          name,
          "api",
          row.description,
          row.visibility,
          "READY",
          created,
          created,
        ],
      ]);
    }
    commands.push(
      [
        "INSERT INTO deployments(id,owner,name,entry,code,status,created,updated,sha256,project_id) VALUES(?,?,?,?,?,'draft',?,?,?,?)",
        [
          id,
          user.id,
          name,
          data.entry || `${name}.jls`,
          data.code,
          created,
          created,
          digest,
          row.id,
        ],
      ],
      [
        "UPDATE projects SET active_deployment_id=?,updated_at=?,revision=revision+1 WHERE id=?",
        [id, created, row.id],
      ],
      this.db.event(user, `Deployment recebido para ${name}.`, {
        kind: "deployment.created",
        target: row.id,
        data: { deploymentId: id },
      }),
      quota[1],
    );
    if (revision) commands.push(revision[1]);
    return {
      statements: commands,
      result: {
        project: this.view({
          ...row,
          active_deployment_id: id,
          updated_at: created,
          revision: row.revision + 1,
        }),
        deployment: {
          id,
          sha256: digest,
          status: "STORED",
          createdAt: created,
        },
      },
    };
  }
  async publishLibrary(user, data) {
    sourceInput(data);
    const name = projectName(data.name, official),
      digest = hash(data.code);
    if (
      !semver(data.version) ||
      typeof data.description !== "string" ||
      data.description.trim().length < 10 ||
      data.description.length > 400
    )
      fail(
        400,
        "Informe SemVer e descrição de 10 a 400 caracteres.",
        "REG_LIB_INVALID_VERSION",
      );
    if (data.sha256 && data.sha256 !== digest)
      fail(422, "Hash do código não confere.", "REG_UPLOAD_HASH_MISMATCH");
    const existing = await this.db.get(
      "SELECT * FROM packages WHERE name=?",
      name,
    );
    if (existing && existing.owner !== user.id)
      fail(403, "Nome global pertence a outra conta.", "REG_PERMISSION_DENIED");
    if (
      await this.db.get(
        "SELECT 1 FROM versions WHERE name=? AND version=?",
        name,
        data.version,
      )
    )
      fail(409, "Versão imutável já publicada.", "REG_LIB_VERSION_EXISTS");
    const quota = await this.quota(
        user,
        Buffer.byteLength(data.code),
        !existing,
      ),
      created = now();
    let row = existing
      ? await this.find(user, existing.project_id, "lib", { deleted: true })
      : {
          id: random(12),
          owner_id: user.id,
          slug: name,
          type: "lib",
          description: data.description.trim(),
          visibility: "PUBLIC",
          status: "PUBLISHED",
          created_at: created,
          updated_at: created,
          deleted_at: null,
          revision: 1,
        };
    if (row.deleted_at) fail(409, "Biblioteca arquivada.", "REG_LIB_DELETED");
    const revision = existing ? this.revisionGuard(user, row) : null,
      commands = [quota[0]];
    if (revision) commands.push(revision[0]);
    if (!existing)
      commands.push(
        [
          "INSERT INTO projects(id,owner_id,slug,type,description,visibility,status,created_at,updated_at) VALUES(?,?,?,?,?,?,?,?,?)",
          [
            row.id,
            user.id,
            name,
            "lib",
            row.description,
            "PUBLIC",
            "PUBLISHED",
            created,
            created,
          ],
        ],
        [
          "INSERT INTO packages(name,owner,description,category,created,project_id) VALUES(?,?,?,?,?,?)",
          [name, user.id, row.description, "Comunidade", created, row.id],
        ],
      );
    commands.push(
      [
        "INSERT INTO versions VALUES(?,?,?,?,?)",
        [name, data.version, data.code, digest, created],
      ],
      [
        "UPDATE projects SET updated_at=?,revision=revision+1 WHERE id=?",
        [created, row.id],
      ],
      this.db.event(user, `Publicada ${name}@${data.version}.`, {
        kind: "library.published",
        target: row.id,
      }),
      quota[1],
    );
    if (revision) commands.push(revision[1]);
    return {
      statements: commands,
      result: {
        name,
        version: data.version,
        sha256: digest,
        project: this.view({
          ...row,
          updated_at: created,
          revision: row.revision + 1,
          latestVersion: data.version,
        }),
      },
    };
  }
  async check(user, ref, type) {
    const row = await this.find(user, ref, type),
      project = this.view(row);
    if (type === "lib") {
      const v = await this.db.get(
        "SELECT v.* FROM versions v JOIN packages p ON p.name=v.name WHERE p.project_id=? ORDER BY v.created DESC,v.rowid DESC LIMIT 1",
        row.id,
      );
      return {
        project,
        registered: true,
        published: row.status === "PUBLISHED",
        latestVersion: v?.version || null,
        integrity: v && hash(v.code) === v.sha256 ? "valid" : "invalid",
        encrypted: false,
        installable: row.status === "PUBLISHED",
        dependencies: [],
      };
    }
    const d = await this.db.get(
      "SELECT code,sha256 FROM deployments WHERE id=? AND owner=?",
      row.active_deployment_id,
      user.id,
    );
    return {
      project,
      registry: "connected",
      runtime: "not-configured",
      health: "unknown",
      tls: null,
      encrypted: false,
      integrity: d && hash(d.code) === d.sha256 ? "valid" : "invalid",
      port: null,
      publicURL: null,
      latencyMs: null,
    };
  }
  async action(user, ref, type, action, data) {
    const row = await this.find(user, ref, type, {
      deleted: action === "restore",
    });
    if (["start", "stop", "restart"].includes(action))
      fail(
        503,
        "Runtime isolado não configurado. Estado preservado.",
        "REG_RUNTIME_NOT_CONFIGURED",
      );
    if (data.revision !== undefined && data.revision !== row.revision)
      fail(409, "Revisão do projeto mudou.", "REG_PROJECT_REVISION_CONFLICT");
    const allowed = {
      delete: ["READY", "DISABLED", "PUBLISHED", "DEPRECATED"],
      restore: ["DELETED"],
      disable: ["READY", "PUBLISHED", "DEPRECATED"],
      enable: ["DISABLED"],
      deprecate: type === "lib" ? ["PUBLISHED"] : [],
    };
    if (!allowed[action]?.includes(row.status))
      fail(409, "Transição não permitida.", "REG_PROJECT_INVALID_TRANSITION");
    const status =
      action === "delete"
        ? "DELETED"
        : action === "disable"
          ? "DISABLED"
          : action === "deprecate"
            ? "DEPRECATED"
            : type === "lib"
              ? "PUBLISHED"
              : "READY";
    const updated_at = now(),
      deleted_at = action === "delete" ? updated_at : null,
      guard = this.revisionGuard(user, row);
    return {
      statements: [
        guard[0],
        [
          "UPDATE projects SET status=?,updated_at=?,deleted_at=?,revision=revision+1 WHERE id=?",
          [status, updated_at, deleted_at, row.id],
        ],
        this.db.event(user, `${row.slug}: ${status}.`, {
          kind: type === "api" ? "api.status.changed" : "library.changed",
          target: row.id,
        }),
        guard[1],
      ],
      result: this.view({
        ...row,
        status,
        updated_at,
        deleted_at,
        revision: row.revision + 1,
      }),
    };
  }
  async update(user, ref, type, data) {
    const row = await this.find(user, ref, type);
    if (data.revision !== row.revision)
      fail(
        409,
        "Projeto alterado em outro cliente.",
        "REG_PROJECT_REVISION_CONFLICT",
      );
    const name =
      data.name === undefined
        ? row.slug
        : projectName(data.name, official, { type });
    if (type === "lib" && name !== row.slug)
      fail(409, "Nome de biblioteca é imutável.", "REG_LIB_NAME_IMMUTABLE");
    const visibility = data.visibility ?? row.visibility;
    if (!["PRIVATE", "PUBLIC", "UNLISTED"].includes(visibility))
      fail(400, "Visibilidade inválida.");
    if (type === "lib" && visibility !== "PUBLIC")
      fail(
        422,
        "Distribuição privada não disponível.",
        "REG_LIB_PRIVATE_UNAVAILABLE",
      );
    const guard = this.revisionGuard(user, row),
      description = String(data.description ?? row.description).slice(0, 400),
      updated_at = now();
    return {
      statements: [
        guard[0],
        [
          "UPDATE projects SET slug=?,description=?,visibility=?,updated_at=?,revision=revision+1 WHERE id=?",
          [name, description, visibility, updated_at, row.id],
        ],
        this.db.event(user, `Projeto ${name} atualizado.`, {
          kind: "project.updated",
          target: row.id,
        }),
        guard[1],
      ],
      result: this.view({
        ...row,
        slug: name,
        description,
        visibility,
        updated_at,
        revision: row.revision + 1,
      }),
    };
  }
}
