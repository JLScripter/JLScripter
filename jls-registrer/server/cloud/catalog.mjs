import { pagination, pageInfo, fail } from "../http.mjs";
import official from "../../shared/catalog.json" with { type: "json" };

export { official };
const metadata = (row) => ({
  ...row,
  id: row.name,
  official: false,
  icon: "Package",
  color: "mint",
  tags: ["comunidade"],
  details: row.description,
});
const select = `SELECT p.name,p.owner,p.description,p.category,p.created,p.project_id AS projectId,
  pr.status,u.name AS author,v.version,v.sha256,v.created AS published
  FROM packages p JOIN users u ON u.id=p.owner JOIN projects pr ON pr.id=p.project_id
  JOIN versions v ON v.rowid=(SELECT x.rowid FROM versions x WHERE x.name=p.name ORDER BY x.created DESC,x.rowid DESC LIMIT 1)`;
export class CloudCatalog {
  constructor(db) {
    this.db = db;
  }
  async community(owner, { limit = 100, offset = 0 } = {}) {
    const where = owner
      ? "p.owner=? AND pr.deleted_at IS NULL"
      : "pr.deleted_at IS NULL AND pr.status='PUBLISHED'";
    return (
      await this.db.all(
        `${select} WHERE ${where} ORDER BY p.created DESC,p.name LIMIT ? OFFSET ?`,
        ...(owner ? [owner] : []),
        limit,
        offset,
      )
    ).map(metadata);
  }
  async count(owner) {
    return (
      await this.db.get(
        `SELECT count(*) AS n FROM packages p JOIN projects pr ON pr.id=p.project_id
      WHERE pr.deleted_at IS NULL ${owner ? "AND p.owner=?" : "AND pr.status='PUBLISHED'"}`,
        ...(owner ? [owner] : []),
      )
    ).n;
  }
  async list(params) {
    const page = pagination(params),
      query = (params.get("q") || "").trim(),
      category = params.get("category") || "",
      sort = params.get("sort") || "featured";
    if (
      query.length > 100 ||
      category.length > 80 ||
      !["featured", "name", "recent"].includes(sort)
    )
      fail(400, "Filtro ou ordenação inválida.", "REG_REQUEST_INVALID");
    const native = official
      .filter(
        (p) =>
          (!category || p.category === category) &&
          (!query ||
            `${p.name} ${p.description} ${p.tags?.join(" ")}`
              .toLocaleLowerCase("pt-BR")
              .includes(query.toLocaleLowerCase("pt-BR"))),
      )
      .map((p) => ({ ...p, official: true }));
    const conditions = ["pr.deleted_at IS NULL AND pr.status='PUBLISHED'"],
      args = [];
    if (query) {
      conditions.push(
        "(instr(lower(p.name),lower(?))>0 OR instr(lower(p.description),lower(?))>0)",
      );
      args.push(query, query);
    }
    if (category) {
      conditions.push("p.category=?");
      args.push(category);
    }
    const where = conditions.join(" AND ");
    const total = (
      await this.db.get(
        `SELECT count(*) AS n FROM packages p JOIN projects pr ON pr.id=p.project_id WHERE ${where}`,
        ...args,
      )
    ).n;
    const order =
      sort === "name"
        ? "c.name ASC"
        : sort === "recent"
          ? "c.created DESC,c.name ASC"
          : "c.native DESC,c.created DESC,c.name ASC";
    const rows = await this.db.all(
      `WITH candidates AS (
      SELECT json_extract(value,'$.name') AS name,'' AS created,1 AS native,value AS payload FROM json_each(?)
      UNION ALL SELECT p.name,p.created,0,NULL FROM packages p JOIN projects pr ON pr.id=p.project_id WHERE ${where}
      ), chosen AS (SELECT * FROM candidates c ORDER BY ${order} LIMIT ? OFFSET ?)
      SELECT c.native,c.payload,p.name,p.owner,p.description,p.category,p.created,p.project_id AS projectId,
      pr.status,u.name AS author,v.version,v.sha256,v.created AS published FROM chosen c
      LEFT JOIN packages p ON c.native=0 AND p.name=c.name LEFT JOIN users u ON u.id=p.owner
      LEFT JOIN projects pr ON pr.id=p.project_id LEFT JOIN versions v ON v.rowid=(
      SELECT x.rowid FROM versions x WHERE x.name=p.name ORDER BY x.created DESC,x.rowid DESC LIMIT 1) ORDER BY ${order}`,
      JSON.stringify(native),
      ...args,
      page.limit,
      page.offset,
    );
    return {
      libraries: rows.map(({ native, payload, ...row }) =>
        native ? JSON.parse(payload) : metadata(row),
      ),
      pagination: pageInfo(total + native.length, page),
    };
  }
  async get(name, version) {
    const native = official.find((p) => p.id === name);
    if (native) {
      if (version && version !== native.version)
        fail(404, "Versão não encontrada.");
      return { ...native, official: true };
    }
    const row = await this.db.get(
      `SELECT p.*,pr.status,pr.deleted_at,u.name AS author,v.version,v.code,v.sha256,v.created AS published
      FROM packages p JOIN projects pr ON pr.id=p.project_id JOIN users u ON u.id=p.owner JOIN versions v ON v.name=p.name
      WHERE p.name=? ${version ? "AND v.version=?" : ""} ORDER BY v.created DESC,v.rowid DESC LIMIT 1`,
      name,
      ...(version ? [version] : []),
    );
    if (!row)
      fail(
        404,
        "Biblioteca ou versão não encontrada.",
        "REG_PROJECT_NOT_FOUND",
      );
    if (row.deleted_at || row.status === "DISABLED")
      fail(410, "Biblioteca arquivada ou desativada.", "REG_LIB_UNAVAILABLE");
    return metadata(row);
  }
  async versions(name, params) {
    await this.get(name);
    const page = pagination(params);
    return {
      versions: await this.db.all(
        "SELECT version,sha256,created FROM versions WHERE name=? ORDER BY created DESC,rowid DESC LIMIT ? OFFSET ?",
        name,
        page.limit,
        page.offset,
      ),
      pagination: pageInfo(
        (
          await this.db.get(
            "SELECT count(*) AS n FROM versions WHERE name=?",
            name,
          )
        ).n,
        page,
      ),
    };
  }
}
