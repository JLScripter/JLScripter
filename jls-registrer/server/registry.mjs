import { fail, pagination, pageInfo } from "./http.mjs";

function metadata(row) {
  return {
    ...row,
    id: row.name,
    official: false,
    icon: "Package",
    color: "mint",
    tags: ["comunidade"],
    details: row.description,
  };
}

export class Registry {
  constructor(db, official) {
    this.db = db;
    this.official = official;
  }
  community(owner, { limit = 100, offset = 0 } = {}) {
    const where = owner
      ? "WHERE p.owner=? AND pr.deleted_at IS NULL"
      : "WHERE pr.deleted_at IS NULL AND pr.status='PUBLISHED'";
    return this.db
      .prepare(
        `SELECT p.name,p.owner,p.description,p.category,p.created,p.project_id AS projectId,pr.status,u.name AS author,
        v.version,v.sha256,v.created AS published
      FROM packages p JOIN users u ON u.id=p.owner JOIN projects pr ON pr.id=p.project_id
      JOIN versions v ON v.rowid=(SELECT x.rowid FROM versions x WHERE x.name=p.name ORDER BY x.created DESC,x.rowid DESC LIMIT 1)
      ${where} ORDER BY p.created DESC,p.name ASC LIMIT ? OFFSET ?`,
      )
      .all(...(owner ? [owner] : []), limit, offset)
      .map(metadata);
  }
  count(owner) {
    return this.db
      .prepare(
        `SELECT count(*) AS n FROM packages p JOIN projects pr ON pr.id=p.project_id WHERE pr.deleted_at IS NULL${owner ? " AND p.owner=?" : " AND pr.status='PUBLISHED'"}`,
      )
      .get(...(owner ? [owner] : [])).n;
  }
  list(params) {
    const page = pagination(params);
    const query = (params.get("q") || "").trim();
    const category = params.get("category") || "";
    if (query.length > 100 || category.length > 80)
      fail(400, "Filtro de busca muito longo.", "INVALID_FILTER");
    const sort = params.get("sort") || "featured";
    if (!["featured", "name", "recent"].includes(sort))
      fail(400, "Ordenação inválida.", "INVALID_FILTER");
    const matches = (p) =>
      (!category || p.category === category) &&
      (!query ||
        `${p.name} ${p.description} ${p.tags?.join(" ")}`
          .toLocaleLowerCase("pt-BR")
          .includes(query.toLocaleLowerCase("pt-BR")));
    const native = this.official
      .filter(matches)
      .map((p) => ({ ...p, official: true }));
    const where = ["pr.deleted_at IS NULL AND pr.status='PUBLISHED'"],
      args = [];
    if (query) {
      where.push(
        "(instr(lower(p.name),lower(?))>0 OR instr(lower(p.description),lower(?))>0)",
      );
      args.push(query, query);
    }
    if (category) {
      where.push("p.category=?");
      args.push(category);
    }
    const clause = where.length ? `WHERE ${where.join(" AND ")}` : "";
    const communityCount = this.db
      .prepare(
        `SELECT count(*) AS n FROM packages p JOIN projects pr ON pr.id=p.project_id ${clause}`,
      )
      .get(...args).n;
    // Paginate keys before joining metadata. Source bodies never enter catalog queries.
    const order =
      sort === "name"
        ? "c.name ASC"
        : sort === "recent"
          ? "c.created DESC,c.name ASC"
          : "c.native DESC,c.created DESC,c.name ASC";
    const rows = this.db
      .prepare(
        `WITH candidates AS (
          SELECT json_extract(value,'$.name') AS name,'' AS created,1 AS native,value AS payload FROM json_each(?)
          UNION ALL SELECT p.name,p.created,0,NULL FROM packages p JOIN projects pr ON pr.id=p.project_id ${clause}
        ), chosen AS (SELECT * FROM candidates c ORDER BY ${order} LIMIT ? OFFSET ?)
        SELECT c.native,c.payload,p.name,p.owner,p.description,p.category,p.created,p.project_id AS projectId,pr.status,u.name AS author,v.version,v.sha256,v.created AS published
        FROM chosen c LEFT JOIN packages p ON c.native=0 AND p.name=c.name LEFT JOIN users u ON u.id=p.owner LEFT JOIN projects pr ON pr.id=p.project_id
        LEFT JOIN versions v ON v.rowid=(SELECT x.rowid FROM versions x WHERE x.name=p.name ORDER BY x.created DESC,x.rowid DESC LIMIT 1)
        ORDER BY ${order}`,
      )
      .all(JSON.stringify(native), ...args, page.limit, page.offset)
      .map(({ native, payload, ...row }) =>
        native ? JSON.parse(payload) : metadata(row),
      );
    return {
      libraries: rows,
      pagination: pageInfo(native.length + communityCount, page),
    };
  }
  get(name, version) {
    const native = this.official.find((p) => p.id === name);
    if (native) {
      if (version && version !== native.version)
        fail(404, "Versão não encontrada.");
      return { ...native, official: true };
    }
    const row = this.db
      .prepare(
        `SELECT p.*,pr.status,pr.deleted_at,u.name AS author,v.version,v.code,v.sha256,v.created AS published
       FROM packages p JOIN projects pr ON pr.id=p.project_id JOIN users u ON u.id=p.owner JOIN versions v ON v.name=p.name
       WHERE p.name=? ${version ? "AND v.version=?" : ""} ORDER BY v.created DESC,v.rowid DESC LIMIT 1`,
      )
      .get(name, ...(version ? [version] : []));
    if (!row)
      fail(404, "Biblioteca ou versão não encontrada.", "LIBRARY_NOT_FOUND");
    if (row.deleted_at || row.status === "DISABLED")
      fail(410, "Biblioteca arquivada ou desativada.", "REG_LIB_UNAVAILABLE");
    return metadata(row);
  }
  versions(name, params) {
    this.get(name);
    const page = pagination(params);
    const versions = this.db
      .prepare(
        "SELECT version,sha256,created FROM versions WHERE name=? ORDER BY created DESC,rowid DESC LIMIT ? OFFSET ?",
      )
      .all(name, page.limit, page.offset);
    const total = this.db
      .prepare("SELECT count(*) AS n FROM versions WHERE name=?")
      .get(name).n;
    return { versions, pagination: pageInfo(total, page) };
  }
}
