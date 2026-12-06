import { DatabaseSync } from "node:sqlite";
import { mkdirSync } from "node:fs";
import { dirname } from "node:path";
import { createHash } from "node:crypto";

export function openDatabase(path) {
  if (path !== ":memory:") mkdirSync(dirname(path), { recursive: true });
  const db = new DatabaseSync(path);
  db.exec(
    "PRAGMA journal_mode=WAL; PRAGMA foreign_keys=ON; PRAGMA busy_timeout=5000;",
  );
  const version = db.prepare("PRAGMA user_version").get().user_version;
  if (version > 4) {
    db.close();
    throw new Error(
      "Banco criado por uma versão mais nova do JLS Registrer. Não será alterado.",
    );
  }
  try {
    db.exec("BEGIN IMMEDIATE");
    if (version < 1)
      db.exec(`
    CREATE TABLE IF NOT EXISTS users(id TEXT PRIMARY KEY,email TEXT UNIQUE NOT NULL,name TEXT NOT NULL,password TEXT,created TEXT NOT NULL);
    CREATE TABLE IF NOT EXISTS identities(provider TEXT,subject TEXT,user_id TEXT REFERENCES users(id),PRIMARY KEY(provider,subject));
    CREATE TABLE IF NOT EXISTS sessions(hash TEXT PRIMARY KEY,user_id TEXT REFERENCES users(id),csrf TEXT,expires INTEGER);
    CREATE TABLE IF NOT EXISTS tokens(id TEXT PRIMARY KEY,hash TEXT UNIQUE,user_id TEXT REFERENCES users(id),label TEXT,created TEXT,last_used TEXT);
    CREATE TABLE IF NOT EXISTS packages(name TEXT PRIMARY KEY,owner TEXT REFERENCES users(id),description TEXT,category TEXT,created TEXT);
    CREATE TABLE IF NOT EXISTS versions(name TEXT REFERENCES packages(name),version TEXT,code TEXT,sha256 TEXT,created TEXT,PRIMARY KEY(name,version));
    CREATE TABLE IF NOT EXISTS deployments(id TEXT PRIMARY KEY,owner TEXT REFERENCES users(id),name TEXT,entry TEXT,code TEXT,status TEXT,created TEXT);
    CREATE TABLE IF NOT EXISTS events(id TEXT PRIMARY KEY,owner TEXT REFERENCES users(id),message TEXT,created TEXT);
    CREATE TABLE IF NOT EXISTS devices(hash TEXT PRIMARY KEY,code TEXT UNIQUE,expires INTEGER,owner TEXT REFERENCES users(id),delivered INTEGER DEFAULT 0);
    CREATE TABLE IF NOT EXISTS oauth(hash TEXT PRIMARY KEY,provider TEXT,verifier TEXT,binding TEXT,expires INTEGER);
    PRAGMA user_version=1;`);
    if (version < 2) {
      db.exec(`ALTER TABLE tokens ADD COLUMN expires INTEGER;
        ALTER TABLE deployments ADD COLUMN updated TEXT NOT NULL DEFAULT '';
        ALTER TABLE deployments ADD COLUMN sha256 TEXT NOT NULL DEFAULT '';
        CREATE INDEX sessions_user_expires ON sessions(user_id,expires);
        CREATE INDEX tokens_user_expires ON tokens(user_id,expires);
        CREATE INDEX packages_owner_created ON packages(owner,created DESC,name);
        CREATE INDEX versions_latest ON versions(name,created DESC,version);
        CREATE INDEX deployments_owner_created ON deployments(owner,created DESC,id);
        CREATE INDEX events_owner_created ON events(owner,created DESC,id);
        CREATE INDEX devices_expiry ON devices(expires);
        CREATE INDEX oauth_expiry ON oauth(expires);`);
      db.prepare("UPDATE tokens SET expires=? WHERE expires IS NULL").run(
        Date.now() + 90 * 86400000,
      );
      const update = db.prepare(
        "UPDATE deployments SET updated=?,sha256=? WHERE id=?",
      );
      for (const row of db
        .prepare("SELECT id,code,created FROM deployments")
        .all()) {
        update.run(
          row.created,
          createHash("sha256").update(row.code).digest("hex"),
          row.id,
        );
      }
      db.exec("PRAGMA user_version=2;");
    }
    if (version < 3) {
      db.exec(`CREATE TABLE projects(id TEXT PRIMARY KEY,owner_id TEXT NOT NULL REFERENCES users(id),slug TEXT NOT NULL,type TEXT NOT NULL CHECK(type IN ('api','lib')),description TEXT NOT NULL DEFAULT '',visibility TEXT NOT NULL DEFAULT 'PRIVATE' CHECK(visibility IN ('PRIVATE','PUBLIC','UNLISTED')),status TEXT NOT NULL,created_at TEXT NOT NULL,updated_at TEXT NOT NULL,deleted_at TEXT,revision INTEGER NOT NULL DEFAULT 1,active_deployment_id TEXT REFERENCES deployments(id),UNIQUE(owner_id,slug,type));
        ALTER TABLE deployments ADD COLUMN project_id TEXT REFERENCES projects(id);
        ALTER TABLE packages ADD COLUMN project_id TEXT REFERENCES projects(id);
        ALTER TABLE events ADD COLUMN kind TEXT NOT NULL DEFAULT 'account.changed';
        ALTER TABLE events ADD COLUMN target TEXT;
        ALTER TABLE events ADD COLUMN payload TEXT NOT NULL DEFAULT '{}';
        ALTER TABLE tokens ADD COLUMN device_name TEXT NOT NULL DEFAULT 'Terminal';
        ALTER TABLE tokens ADD COLUMN platform TEXT NOT NULL DEFAULT 'unknown';
        ALTER TABLE tokens ADD COLUMN provider TEXT;
        ALTER TABLE tokens ADD COLUMN revoked_at TEXT;
        ALTER TABLE tokens ADD COLUMN scopes TEXT NOT NULL DEFAULT '["registry.read","api.write","lib.write","settings.write"]';
        ALTER TABLE devices ADD COLUMN provider TEXT;
        ALTER TABLE devices ADD COLUMN device_name TEXT NOT NULL DEFAULT 'Terminal';
        ALTER TABLE devices ADD COLUMN platform TEXT NOT NULL DEFAULT 'unknown';
        ALTER TABLE oauth ADD COLUMN return_to TEXT NOT NULL DEFAULT '/';
        CREATE TABLE user_settings(user_id TEXT PRIMARY KEY REFERENCES users(id),language TEXT NOT NULL DEFAULT 'pt-BR',default_visibility TEXT NOT NULL DEFAULT 'PRIVATE',revision INTEGER NOT NULL DEFAULT 1,updated_at TEXT NOT NULL);
        CREATE TABLE idempotency(owner TEXT NOT NULL REFERENCES users(id),key TEXT NOT NULL,route TEXT NOT NULL,fingerprint TEXT NOT NULL,response TEXT NOT NULL,created INTEGER NOT NULL,PRIMARY KEY(owner,key));
        CREATE INDEX projects_owner_type_status ON projects(owner_id,type,status,created_at DESC);
        CREATE INDEX deployments_project_history ON deployments(project_id,created DESC);
        CREATE UNIQUE INDEX packages_project ON packages(project_id);
        CREATE INDEX idempotency_expiry ON idempotency(created);`);
      for (const item of db
        .prepare("SELECT * FROM packages ORDER BY created,name")
        .all()) {
        const id =
          "lib-" +
          createHash("sha256")
            .update(item.owner + ":" + item.name)
            .digest("hex")
            .slice(0, 24);
        db.prepare(
          "INSERT INTO projects(id,owner_id,slug,type,description,visibility,status,created_at,updated_at) VALUES(?,?,?,'lib',?,'PUBLIC','PUBLISHED',?,?)",
        ).run(
          id,
          item.owner,
          item.name,
          item.description,
          item.created,
          item.created,
        );
        db.prepare("UPDATE packages SET project_id=? WHERE name=?").run(
          id,
          item.name,
        );
      }
      for (const item of db
        .prepare("SELECT * FROM deployments ORDER BY created,rowid")
        .all()) {
        let project = db
          .prepare(
            "SELECT id FROM projects WHERE owner_id=? AND slug=? AND type='api'",
          )
          .get(item.owner, item.name);
        if (!project) {
          db.prepare(
            "INSERT INTO projects(id,owner_id,slug,type,status,created_at,updated_at) VALUES(?,?,?,'api','READY',?,?)",
          ).run(
            item.id,
            item.owner,
            item.name,
            item.created,
            item.updated || item.created,
          );
          project = { id: item.id };
        }
        db.prepare("UPDATE deployments SET project_id=? WHERE id=?").run(
          project.id,
          item.id,
        );
        db.prepare(
          "UPDATE projects SET active_deployment_id=?,updated_at=? WHERE id=?",
        ).run(item.id, item.updated || item.created, project.id);
      }
      db.exec("PRAGMA user_version=3;");
    }
    if (version < 4)
      db.exec(
        `CREATE TABLE registrations(hash TEXT PRIMARY KEY,provider TEXT NOT NULL,subject TEXT NOT NULL,email TEXT NOT NULL,name TEXT NOT NULL,csrf TEXT NOT NULL,return_to TEXT NOT NULL,expires INTEGER NOT NULL);CREATE INDEX registrations_expiry ON registrations(expires);PRAGMA user_version=4;`,
      );
    db.exec("COMMIT");
  } catch (error) {
    try {
      db.exec("ROLLBACK");
    } catch {}
    db.close();
    throw error;
  }
  return db;
}
