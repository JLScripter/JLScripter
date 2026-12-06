import { hash, random, now } from "./auth.mjs";
import { fail, pagination, pageInfo } from "./http.mjs";
import { projectName, sourceInput, semver } from "./validation.mjs";
const columns =
  "projects.*, (SELECT v.version FROM versions v JOIN packages p ON p.name=v.name WHERE p.project_id=projects.id ORDER BY v.created DESC,v.rowid DESC LIMIT 1) AS latestVersion";

export class ProjectService {
  constructor(db, audit, official) {
    this.db = db;
    this.audit = audit;
    this.official = official;
  }
  perform(user, key, route, data, work) {
    if (key && (typeof key !== "string" || !/^[\w.:-]{8,128}$/.test(key)))
      fail(400, "Idempotency-Key inválida.", "REG_OPERATION_INVALID_KEY");
    const canonical = (value) =>
      Array.isArray(value)
        ? value.map(canonical)
        : value && typeof value === "object"
          ? Object.fromEntries(
              Object.keys(value)
                .sort()
                .map((key) => [key, canonical(value[key])]),
            )
          : value;
    const fingerprint = hash(JSON.stringify(canonical(data || {})));
    return this.audit.transaction(() => {
      this.db
        .prepare("DELETE FROM idempotency WHERE created<?")
        .run(Date.now() - 86400000);
      if (key) {
        const previous = this.db
          .prepare("SELECT * FROM idempotency WHERE owner=? AND key=?")
          .get(user.id, key);
        if (previous) {
          if (previous.route !== route || previous.fingerprint !== fingerprint)
            fail(
              409,
              "Esta chave já foi usada com outra operação ou conteúdo.",
              "REG_OPERATION_REPLAY_CONFLICT",
            );
          return JSON.parse(previous.response);
        }
      }
      const result = work();
      if (key) {
        this.db
          .prepare("DELETE FROM idempotency WHERE created<?")
          .run(Date.now() - 86400000);
        this.db
          .prepare("INSERT INTO idempotency VALUES(?,?,?,?,?,?)")
          .run(
            user.id,
            key,
            route,
            fingerprint,
            JSON.stringify(result),
            Date.now(),
          );
      }
      return result;
    });
  }
  view(row) {
    const project = {
      id: row.id,
      ownerId: row.owner_id,
      name: row.slug,
      slug: row.slug,
      type: row.type,
      description: row.description,
      visibility: row.visibility,
      status: row.status,
      revision: row.revision,
      createdAt: row.created_at,
      updatedAt: row.updated_at,
      deletedAt: row.deleted_at,
      encryption: { enabled: false, algorithm: null, keyId: null },
    };
    if (row.type === "api") {
      Object.assign(project, {
        desiredState: "STOPPED",
        runtimeState: "NOT_CONFIGURED",
        healthState: "UNKNOWN",
        activeDeploymentId: row.active_deployment_id,
        internalPort: null,
        publicURL: null,
      });
    } else {
      project.latestVersion = row.latestVersion || null;
    }
    return project;
  }
  find(user, reference, type, { deleted = false } = {}) {
    const rows = this.db
      .prepare(
        `SELECT ${columns} FROM projects WHERE owner_id=? AND (id=? OR slug=?) ${type ? "AND type=?" : ""} ${deleted ? "" : "AND deleted_at IS NULL"}`,
      )
      .all(user.id, reference, reference, ...(type ? [type] : []));
    if (rows.length !== 1)
      fail(
        rows.length ? 409 : 404,
        rows.length
          ? "Informe o tipo do projeto (--api ou --lib)."
          : "Projeto não encontrado nesta conta.",
        "REG_PROJECT_NOT_FOUND",
      );
    return rows[0];
  }
  list(user, params) {
    const page = pagination(params),
      type = params.get("type"),
      q = (params.get("q") || "").trim();
    if (type && !["api", "lib"].includes(type))
      fail(400, "Tipo de projeto inválido.", "REG_PROJECT_INVALID_TYPE");
    if (q.length > 100) fail(400, "Busca muito longa.");
    const where =
      "owner_id=? AND deleted_at IS NULL" +
      (type ? " AND type=?" : "") +
      (q
        ? " AND (instr(lower(slug),lower(?))>0 OR instr(lower(description),lower(?))>0)"
        : "");
    const args = [user.id, ...(type ? [type] : []), ...(q ? [q, q] : [])];
    const total = this.db
      .prepare(`SELECT count(*) AS n FROM projects WHERE ${where}`)
      .get(...args).n;
    const projects = this.db
      .prepare(
        `SELECT ${columns} FROM projects WHERE ${where} ORDER BY created_at DESC,id ASC LIMIT ? OFFSET ?`,
      )
      .all(...args, page.limit, page.offset)
      .map((p) => this.view(p));
    return { projects, pagination: pageInfo(total, page) };
  }
  settings(user) {
    let row = this.db
      .prepare("SELECT * FROM user_settings WHERE user_id=?")
      .get(user.id);
    if (!row) {
      this.db
        .prepare("INSERT INTO user_settings(user_id,updated_at) VALUES(?,?)")
        .run(user.id, now());
      row = this.db
        .prepare("SELECT * FROM user_settings WHERE user_id=?")
        .get(user.id);
    }
    return {
      language: row.language,
      defaultVisibility: row.default_visibility,
      encryptionDefault: false,
      revision: row.revision,
      updatedAt: row.updated_at,
    };
  }
  updateSettings(user, data) {
    const current = this.settings(user);
    if (data.revision !== current.revision)
      fail(
        409,
        "Configuração mudou em outro cliente. Recarregue antes de salvar.",
        "REG_SETTINGS_REVISION_CONFLICT",
      );
    if (
      data.encryptionDefault !== undefined &&
      data.encryptionDefault !== false
    )
      fail(
        503,
        "Criptografia de artefatos depende de Key Manager ainda não configurado.",
        "REG_CRYPTO_UNAVAILABLE",
      );
    const language = data.language ?? current.language,
      visibility = data.defaultVisibility ?? current.defaultVisibility;
    if (
      !["pt-BR", "en-US"].includes(language) ||
      !["PRIVATE", "PUBLIC", "UNLISTED"].includes(visibility)
    )
      fail(400, "Configuração inválida.", "REG_SETTINGS_INVALID");
    this.db
      .prepare(
        "UPDATE user_settings SET language=?,default_visibility=?,revision=revision+1,updated_at=? WHERE user_id=? AND revision=?",
      )
      .run(language, visibility, now(), user.id, current.revision);
    this.audit.record(user, "Configurações atualizadas.", {
      kind: "settings.changed",
      data: { revision: current.revision + 1 },
    });
    return this.settings(user);
  }
  quota(user, bytes, isNew = true) {
    const count = this.db
      .prepare("SELECT count(*) AS n FROM projects WHERE owner_id=?")
      .get(user.id).n;
    if (isNew && count >= 100)
      fail(429, "Cota de 100 projetos atingida.", "REG_STORAGE_PROJECT_QUOTA");
    const stored =
      this.db
        .prepare(
          "SELECT coalesce(sum(length(cast(code AS BLOB))),0) AS n FROM deployments WHERE owner=?",
        )
        .get(user.id).n +
      this.db
        .prepare(
          "SELECT coalesce(sum(length(cast(v.code AS BLOB))),0) AS n FROM versions v JOIN packages p ON p.name=v.name WHERE p.owner=?",
        )
        .get(user.id).n;
    if (stored + bytes > 50 * 1024 * 1024)
      fail(429, "Cota de 50 MiB atingida.", "REG_STORAGE_QUOTA");
  }
  publishApi(user, data) {
    sourceInput(data);
    const name = projectName(data.name, this.official, { type: "api" }),
      digest = hash(data.code);
    if (data.sha256 && data.sha256 !== digest)
      fail(
        422,
        "O hash informado não confere com o código recebido.",
        "REG_UPLOAD_HASH_MISMATCH",
      );
    let project = this.db
      .prepare(
        "SELECT * FROM projects WHERE owner_id=? AND slug=? AND type='api'",
      )
      .get(user.id, name);
    if (project?.deleted_at)
      fail(
        409,
        "Este projeto está arquivado. Restaure-o antes de publicar.",
        "REG_PROJECT_DELETED",
      );
    this.quota(user, Buffer.byteLength(data.code), !project);
    const created = now(),
      id = random(12);
    if (!project) {
      this.db
        .prepare(
          "INSERT INTO projects(id,owner_id,slug,type,description,visibility,status,created_at,updated_at) VALUES(?,?,?,'api',?,?,'READY',?,?)",
        )
        .run(
          id,
          user.id,
          name,
          String(data.description || "").slice(0, 400),
          this.settings(user).defaultVisibility,
          created,
          created,
        );
      project = { id };
    }
    this.db
      .prepare(
        "INSERT INTO deployments(id,owner,name,entry,code,status,created,updated,sha256,project_id) VALUES(?,?,?,?,?,'draft',?,?,?,?)",
      )
      .run(
        id,
        user.id,
        name,
        data.entry || `${name}.jls`,
        data.code,
        created,
        created,
        digest,
        project.id,
      );
    this.db
      .prepare(
        "UPDATE projects SET active_deployment_id=?,updated_at=?,revision=revision+1 WHERE id=?",
      )
      .run(id, created, project.id);
    this.audit.record(user, `Deployment recebido para ${name}.`, {
      kind: "deployment.created",
      target: project.id,
      data: { deploymentId: id },
    });
    return {
      project: this.view(this.find(user, project.id, "api")),
      deployment: { id, sha256: digest, status: "STORED", createdAt: created },
    };
  }
  publishLibrary(user, data) {
    sourceInput(data);
    const name = projectName(data.name, this.official);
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
    const digest = hash(data.code);
    if (data.sha256 && data.sha256 !== digest)
      fail(422, "O hash informado não confere.", "REG_UPLOAD_HASH_MISMATCH");
    const existing = this.db
      .prepare("SELECT * FROM packages WHERE name=?")
      .get(name);
    if (existing && existing.owner !== user.id)
      fail(
        403,
        "Somente o proprietário pode publicar neste nome global.",
        "REG_PERMISSION_DENIED",
      );
    if (
      existing &&
      this.find(user, existing.project_id, "lib", { deleted: true }).deleted_at
    )
      fail(409, "Biblioteca arquivada.", "REG_LIB_DELETED");
    if (
      this.db
        .prepare("SELECT 1 FROM versions WHERE name=? AND version=?")
        .get(name, data.version)
    )
      fail(409, "Versão já publicada e imutável.", "REG_LIB_VERSION_EXISTS");
    this.quota(user, Buffer.byteLength(data.code), !existing);
    const created = now(),
      projectId = existing?.project_id || random(12);
    if (!existing) {
      this.db
        .prepare(
          "INSERT INTO projects(id,owner_id,slug,type,description,visibility,status,created_at,updated_at) VALUES(?,?,?,'lib',?,'PUBLIC','PUBLISHED',?,?)",
        )
        .run(
          projectId,
          user.id,
          name,
          data.description.trim(),
          created,
          created,
        );
      this.db
        .prepare(
          "INSERT INTO packages(name,owner,description,category,created,project_id) VALUES(?,?,?,?,?,?)",
        )
        .run(
          name,
          user.id,
          data.description.trim(),
          "Comunidade",
          created,
          projectId,
        );
    }
    this.db
      .prepare("INSERT INTO versions VALUES(?,?,?,?,?)")
      .run(name, data.version, data.code, digest, created);
    this.db
      .prepare(
        "UPDATE projects SET updated_at=?,revision=revision+1 WHERE id=?",
      )
      .run(created, projectId);
    this.audit.record(user, `Publicada ${name}@${data.version}.`, {
      kind: "library.published",
      target: projectId,
    });
    return {
      name,
      version: data.version,
      sha256: digest,
      project: this.view(this.find(user, projectId, "lib")),
    };
  }
  check(user, reference, type) {
    const row = this.find(user, reference, type),
      project = this.view(row);
    if (type === "lib") {
      const v = this.db
        .prepare(
          "SELECT v.* FROM versions v JOIN packages p ON p.name=v.name WHERE p.project_id=? ORDER BY v.created DESC,v.rowid DESC LIMIT 1",
        )
        .get(row.id);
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
    const deploy = this.db
      .prepare("SELECT code,sha256 FROM deployments WHERE id=? AND owner=?")
      .get(row.active_deployment_id, user.id);
    return {
      project,
      registry: "connected",
      runtime: "not-configured",
      health: "unknown",
      tls: null,
      encrypted: false,
      integrity:
        deploy && hash(deploy.code) === deploy.sha256 ? "valid" : "invalid",
      port: null,
      publicURL: null,
      latencyMs: null,
    };
  }
  action(user, reference, type, action, data = {}) {
    const row = this.find(user, reference, type, {
      deleted: action === "restore",
    });
    if (["start", "stop", "restart"].includes(action))
      fail(
        503,
        "Runtime isolado não configurado. O estado do projeto não foi alterado.",
        "REG_RUNTIME_NOT_CONFIGURED",
      );
    if (data.revision !== undefined && data.revision !== row.revision)
      fail(
        409,
        "Projeto foi alterado por outro cliente. Recarregue o estado.",
        "REG_PROJECT_REVISION_CONFLICT",
      );
    const allowed = {
      delete: ["READY", "DISABLED", "PUBLISHED", "DEPRECATED"],
      restore: ["DELETED"],
      disable: ["READY", "PUBLISHED", "DEPRECATED"],
      enable: ["DISABLED"],
      deprecate: type === "lib" ? ["PUBLISHED"] : [],
    };
    if (!allowed[action]?.includes(row.status))
      fail(
        409,
        "Transição não permitida: " + row.status + " → " + action + ".",
        "REG_PROJECT_INVALID_TRANSITION",
      );
    let status;
    if (action === "delete") status = "DELETED";
    else if (action === "restore")
      status = type === "lib" ? "PUBLISHED" : "READY";
    else if (action === "disable") status = "DISABLED";
    else if (action === "enable")
      status = type === "lib" ? "PUBLISHED" : "READY";
    else if (action === "deprecate" && type === "lib") status = "DEPRECATED";
    else
      fail(
        400,
        "Operação inválida para este tipo de projeto.",
        "REG_PROJECT_INVALID_TRANSITION",
      );
    const time = now();
    this.db
      .prepare(
        "UPDATE projects SET status=?,updated_at=?,deleted_at=?,revision=revision+1 WHERE id=?",
      )
      .run(status, time, action === "delete" ? time : null, row.id);
    this.audit.record(user, `${row.slug}: ${status}.`, {
      kind: type === "api" ? "api.status.changed" : "library.changed",
      target: row.id,
    });
    return this.view(this.find(user, row.id, type, { deleted: true }));
  }
  update(user, reference, type, data) {
    const row = this.find(user, reference, type);
    if (data.revision !== row.revision)
      fail(
        409,
        "Projeto alterado em outro cliente.",
        "REG_PROJECT_REVISION_CONFLICT",
      );
    const name =
      data.name === undefined
        ? row.slug
        : projectName(data.name, this.official, { type });
    if (type === "lib" && name !== row.slug)
      fail(
        409,
        "Nome de biblioteca publicada é imutável.",
        "REG_LIB_NAME_IMMUTABLE",
      );
    const visibility = data.visibility ?? row.visibility;
    if (!["PRIVATE", "PUBLIC", "UNLISTED"].includes(visibility))
      fail(400, "Visibilidade inválida.");
    if (type === "lib" && visibility !== "PUBLIC")
      fail(
        422,
        "Distribuição privada de bibliotecas ainda não disponível.",
        "REG_LIB_PRIVATE_UNAVAILABLE",
      );
    if (
      this.db
        .prepare(
          "SELECT 1 FROM projects WHERE owner_id=? AND type=? AND slug=? AND id<>?",
        )
        .get(user.id, type, name, row.id)
    )
      fail(
        409,
        "Já existe um projeto com este nome nesta conta.",
        "REG_PROJECT_NAME_EXISTS",
      );
    this.db
      .prepare(
        "UPDATE projects SET slug=?,description=?,visibility=?,updated_at=?,revision=revision+1 WHERE id=?",
      )
      .run(
        name,
        String(data.description ?? row.description).slice(0, 400),
        visibility,
        now(),
        row.id,
      );
    this.audit.record(user, `Projeto ${name} atualizado.`, {
      kind: "project.updated",
      target: row.id,
    });
    return this.view(this.find(user, row.id, type));
  }
}
