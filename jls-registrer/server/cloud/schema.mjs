import { sql } from "drizzle-orm";
import {
  sqliteTable,
  text,
  integer,
  index,
  uniqueIndex,
  primaryKey,
  check,
} from "drizzle-orm/sqlite-core";

// Hosted schema is migration-owned. Existing local SQLite migrations remain intact.
export const users = sqliteTable("users", {
  id: text().primaryKey(),
  email: text().notNull().unique(),
  name: text().notNull(),
  created: text().notNull(),
});
export const accounts = sqliteTable("hosted_accounts", {
  subject: text().primaryKey(),
  user_id: text()
    .notNull()
    .unique()
    .references(() => users.id),
  csrf: text().notNull(),
});
export const projects = sqliteTable(
  "projects",
  {
    id: text().primaryKey(),
    owner_id: text()
      .notNull()
      .references(() => users.id),
    slug: text().notNull(),
    type: text().notNull(),
    description: text().notNull().default(""),
    visibility: text().notNull().default("PRIVATE"),
    status: text().notNull(),
    created_at: text().notNull(),
    updated_at: text().notNull(),
    deleted_at: text(),
    revision: integer().notNull().default(1),
    active_deployment_id: text(),
  },
  (t) => [
    uniqueIndex("projects_owner_slug_type").on(t.owner_id, t.slug, t.type),
    index("projects_owner_type").on(t.owner_id, t.type, t.created_at),
    check("project_type", sql`${t.type} in ('api','lib')`),
    check(
      "project_visibility",
      sql`${t.visibility} in ('PRIVATE','PUBLIC','UNLISTED')`,
    ),
  ],
);
export const packages = sqliteTable("packages", {
  name: text().primaryKey(),
  owner: text()
    .notNull()
    .references(() => users.id),
  description: text().notNull(),
  category: text().notNull(),
  created: text().notNull(),
  project_id: text()
    .notNull()
    .unique()
    .references(() => projects.id),
});
export const versions = sqliteTable(
  "versions",
  {
    name: text()
      .notNull()
      .references(() => packages.name),
    version: text().notNull(),
    code: text().notNull(),
    sha256: text().notNull(),
    created: text().notNull(),
  },
  (t) => [
    primaryKey({ columns: [t.name, t.version] }),
    index("versions_latest").on(t.name, t.created),
  ],
);
export const deployments = sqliteTable(
  "deployments",
  {
    id: text().primaryKey(),
    owner: text()
      .notNull()
      .references(() => users.id),
    name: text().notNull(),
    entry: text().notNull(),
    code: text().notNull(),
    status: text().notNull(),
    created: text().notNull(),
    updated: text().notNull(),
    sha256: text().notNull(),
    project_id: text()
      .notNull()
      .references(() => projects.id),
  },
  (t) => [
    index("deployments_owner").on(t.owner),
    index("deployments_project").on(t.project_id, t.created),
  ],
);
export const tokens = sqliteTable(
  "tokens",
  {
    id: text().primaryKey(),
    hash: text().notNull().unique(),
    user_id: text()
      .notNull()
      .references(() => users.id),
    label: text().notNull(),
    created: text().notNull(),
    last_used: text(),
    expires: integer().notNull(),
    device_name: text().notNull().default("Terminal"),
    platform: text().notNull().default("unknown"),
    provider: text(),
    revoked_at: text(),
    scopes: text()
      .notNull()
      .default('["registry.read","api.write","lib.write","settings.write"]'),
  },
  (t) => [index("tokens_owner").on(t.user_id, t.expires)],
);
export const devices = sqliteTable(
  "devices",
  {
    hash: text().primaryKey(),
    code: text().notNull().unique(),
    expires: integer().notNull(),
    owner: text().references(() => users.id),
    delivered: integer().notNull().default(0),
    device_name: text().notNull(),
    platform: text().notNull(),
    provider: text(),
  },
  (t) => [index("devices_expiry").on(t.expires)],
);
export const settings = sqliteTable("user_settings", {
  user_id: text()
    .primaryKey()
    .references(() => users.id),
  language: text().notNull().default("pt-BR"),
  default_visibility: text().notNull().default("PRIVATE"),
  revision: integer().notNull().default(1),
  updated_at: text().notNull(),
});
export const events = sqliteTable(
  "events",
  {
    id: text().primaryKey(),
    owner: text()
      .notNull()
      .references(() => users.id),
    message: text().notNull(),
    created: text().notNull(),
    kind: text().notNull(),
    target: text(),
    payload: text().notNull().default("{}"),
  },
  (t) => [
    index("events_owner_created").on(t.owner, t.created),
    index("events_target").on(t.owner, t.target),
  ],
);
export const idempotency = sqliteTable(
  "idempotency",
  {
    owner: text()
      .notNull()
      .references(() => users.id),
    key: text().notNull(),
    route: text().notNull(),
    fingerprint: text().notNull(),
    response: text().notNull(),
    created: integer().notNull(),
  },
  (t) => [
    primaryKey({ columns: [t.owner, t.key] }),
    index("idempotency_expiry").on(t.created),
  ],
);
export const guards = sqliteTable(
  "operation_guards",
  {
    id: text().primaryKey(),
    ok: integer().notNull(),
  },
  (t) => [check("operation_guard_valid", sql`${t.ok} = 1`)],
);
export const rateLimits = sqliteTable(
  "rate_limits",
  {
    key: text().primaryKey(),
    count: integer().notNull(),
    until: integer().notNull(),
  },
  (t) => [index("rate_limit_expiry").on(t.until)],
);
