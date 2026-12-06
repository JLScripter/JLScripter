import { random, hash, now } from "../auth.mjs";
import { fail } from "../http.mjs";

export class CloudDatabase {
  constructor(binding) {
    if (!binding)
      fail(
        503,
        "Banco persistente não provisionado.",
        "REG_STORAGE_UNAVAILABLE",
      );
    // All reads use the primary: mutations and immediate CLI/web reads cannot lag replicas.
    this.db = binding.withSession
      ? binding.withSession("first-primary")
      : binding;
  }
  statement(sql, args = []) {
    return this.db.prepare(sql).bind(...args);
  }
  get(sql, ...args) {
    return this.statement(sql, args).first();
  }
  async all(sql, ...args) {
    return (await this.statement(sql, args).all()).results;
  }
  async batch(statements) {
    return this.db.batch(
      statements.map(([sql, args]) => this.statement(sql, args)),
    );
  }
  guard(predicate, args = []) {
    const id = random(12);
    return [
      [
        "INSERT INTO operation_guards(id,ok) SELECT ?,CASE WHEN (" +
          predicate +
          ") THEN 1 ELSE 0 END",
        [id, ...args],
      ],
      ["DELETE FROM operation_guards WHERE id=?", [id]],
    ];
  }
  event(
    user,
    message,
    { kind = "account.changed", target = null, data = {} } = {},
  ) {
    return [
      "INSERT INTO events(id,owner,message,created,kind,target,payload) VALUES(?,?,?,?,?,?,?)",
      [random(12), user.id, message, now(), kind, target, JSON.stringify(data)],
    ];
  }
  async rate(ip, action, maximum = 40, duration = 600000) {
    const key = hash(ip + ":" + action),
      time = Date.now();
    const row = await this.get(
      `INSERT INTO rate_limits(key,count,until) VALUES(?,1,?)
      ON CONFLICT(key) DO UPDATE SET count=CASE WHEN rate_limits.until<=? THEN 1 ELSE rate_limits.count+1 END,
      until=CASE WHEN rate_limits.until<=? THEN excluded.until ELSE rate_limits.until END RETURNING count,until`,
      key,
      time + duration,
      time,
      time,
    );
    if (row.count > maximum)
      throw Object.assign(
        new Error("Muitas tentativas. Aguarde alguns minutos."),
        {
          status: 429,
          code: "REG_SECURITY_RATE_LIMITED",
          retryAfter: Math.ceil((row.until - time) / 1000),
        },
      );
  }
  async perform(user, key, route, input, plan) {
    if (key && !/^[\w.:-]{8,128}$/.test(key))
      fail(400, "Idempotency-Key inválida.", "REG_OPERATION_INVALID_KEY");
    const canonical = (v) =>
      Array.isArray(v)
        ? v.map(canonical)
        : v && typeof v === "object"
          ? Object.fromEntries(
              Object.keys(v)
                .sort()
                .map((k) => [k, canonical(v[k])]),
            )
          : v;
    const fingerprint = hash(JSON.stringify(canonical(input || {})));
    const replay = async () => {
      const row =
        key &&
        (await this.get(
          "SELECT * FROM idempotency WHERE owner=? AND key=? AND created>?",
          user.id,
          key,
          Date.now() - 86400000,
        ));
      if (!row) return null;
      if (row.route !== route || row.fingerprint !== fingerprint)
        fail(
          409,
          "Chave já usada com outra operação ou conteúdo.",
          "REG_OPERATION_REPLAY_CONFLICT",
        );
      return { result: JSON.parse(row.response) };
    };
    const previous = await replay();
    if (previous) return previous.result;
    const { statements, result } = await plan();
    const commands = [
      ["DELETE FROM idempotency WHERE created<?", [Date.now() - 86400000]],
    ];
    if (key)
      commands.push([
        "INSERT INTO idempotency VALUES(?,?,?,?,?,?)",
        [user.id, key, route, fingerprint, JSON.stringify(result), Date.now()],
      ]);
    try {
      await this.batch([...commands, ...statements]);
      return result;
    } catch (error) {
      const raced = await replay();
      if (raced) return raced.result;
      if (/constraint|unique/i.test(error.message))
        fail(
          409,
          "Operação concorrente ou cota atingida. Consulte o estado antes de repetir.",
          "REG_OPERATION_CONFLICT",
        );
      throw error;
    }
  }
}
