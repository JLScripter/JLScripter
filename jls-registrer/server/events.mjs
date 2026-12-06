import { EventEmitter } from "node:events";
import { random, now, identity } from "./auth.mjs";
import { fail } from "./http.mjs";

export class AuditEvents {
  constructor(db) {
    this.db = db;
    this.emitter = new EventEmitter();
    this.emitter.setMaxListeners(500);
    this.clients = new Set();
    this.pending = null;
  }
  transaction(work) {
    if (this.pending) return work();
    this.db.exec("BEGIN IMMEDIATE");
    this.pending = [];
    try {
      const value = work(),
        events = this.pending;
      this.db.exec("COMMIT");
      this.pending = null;
      for (const event of events) this.emitter.emit("change", event);
      return value;
    } catch (e) {
      this.pending = null;
      try {
        this.db.exec("ROLLBACK");
      } catch {}
      throw e;
    }
  }
  record(
    user,
    message,
    { kind = "account.changed", target = null, data = {} } = {},
  ) {
    const event = {
      id: random(12),
      owner: user.id,
      message,
      created: now(),
      kind,
      target,
      data,
    };
    const result = this.db
      .prepare(
        "INSERT INTO events(id,owner,message,created,kind,target,payload) VALUES(?,?,?,?,?,?,?)",
      )
      .run(
        event.id,
        event.owner,
        event.message,
        event.created,
        kind,
        target,
        JSON.stringify(data),
      );
    event.sequence = Number(result.lastInsertRowid);
    if (this.pending) this.pending.push(event);
    else this.emitter.emit("change", event);
    return event;
  }
  stream(req, res, auth) {
    if (this.clients.size >= 200)
      fail(503, "Limite de conexões realtime atingido.", "REG_REALTIME_BUSY");
    const raw =
      req.headers["last-event-id"] ||
      new URL(req.url, "http://local").searchParams.get("after");
    if (raw && (!/^\d+$/.test(raw) || !Number.isSafeInteger(Number(raw))))
      fail(400, "Cursor de eventos inválido.", "REG_EVENTS_INVALID_CURSOR");
    let cursor = Number(raw || 0),
      closed = false;
    res.writeHead(200, {
      "Content-Type": "text/event-stream; charset=utf-8",
      "Cache-Control": "no-store",
      Connection: "keep-alive",
      "X-Accel-Buffering": "no",
    });
    const send = (type, data, id) => {
      if (res.destroyed || res.writableLength > 256 * 1024) {
        close();
        return;
      }
      res.write(
        `${id !== undefined ? `id: ${id}\n` : ""}event: ${type}\ndata: ${JSON.stringify(data)}\n\n`,
      );
    };
    const valid = () => {
      const current = identity(req, this.db);
      return current?.user?.id === auth.user.id;
    };
    const onChange = (event) => {
      if (event.owner !== auth.user.id || event.sequence <= cursor) return;
      if (!valid()) {
        send("session.revoked", { code: "REG_AUTH_REVOKED" });
        close();
        return;
      }
      cursor = event.sequence;
      send(
        "registry.changed",
        { kind: event.kind, target: event.target, created: event.created },
        cursor,
      );
    };
    const heartbeat = setInterval(() => {
      if (!valid()) {
        send("session.revoked", { code: "REG_AUTH_REVOKED" });
        close();
      } else res.write(": heartbeat\n\n");
    }, 15000);
    heartbeat.unref();
    const close = () => {
      if (closed) return;
      closed = true;
      clearInterval(heartbeat);
      this.emitter.off("change", onChange);
      this.clients.delete(close);
      res.end();
    };
    this.clients.add(close);
    this.emitter.on("change", onChange);
    req.on("close", close);
    const latest = Number(
      this.db
        .prepare("SELECT coalesce(max(rowid),0) AS n FROM events WHERE owner=?")
        .get(auth.user.id).n,
    );
    if (raw) {
      const replay = this.db
        .prepare(
          "SELECT rowid AS sequence,kind,target,created FROM events WHERE owner=? AND rowid>? ORDER BY rowid ASC LIMIT 101",
        )
        .all(auth.user.id, cursor);
      if (replay.length > 100) {
        cursor = latest;
        send("registry.changed", { kind: "resync.required" }, latest);
      } else
        for (const e of replay) {
          cursor = Number(e.sequence);
          send("registry.changed", e, cursor);
        }
    } else cursor = latest;
    send("ready", { cursor }, cursor);
  }
  close() {
    for (const close of [...this.clients]) close();
    this.emitter.removeAllListeners();
  }
}
