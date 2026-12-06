import { authenticate } from "./auth.mjs";
import { fail } from "../http.mjs";

// Cross-isolate notifications are replayed from committed D1 rows, not an
// in-memory EventEmitter. Bounded connections reconnect using Last-Event-ID.
export async function eventStream(request, db, auth) {
  const raw =
    request.headers.get("last-event-id") ||
    new URL(request.url).searchParams.get("after");
  if (raw && (!/^\d+$/.test(raw) || !Number.isSafeInteger(Number(raw))))
    fail(400, "Cursor inválido.", "REG_EVENTS_INVALID_CURSOR");
  let cursor = raw
    ? Number(raw)
    : (
        await db.get(
          "SELECT coalesce(max(rowid),0) AS n FROM events WHERE owner=?",
          auth.user.id,
        )
      ).n;
  let stopped = false,
    timer,
    wake;
  const encoder = new TextEncoder();
  const stop = () => {
    stopped = true;
    clearTimeout(timer);
    wake?.();
  };
  request.signal.addEventListener("abort", stop, { once: true });
  const stream = new ReadableStream({
    start(controller) {
      const send = (type, data, id = cursor) => {
        if (!stopped)
          controller.enqueue(
            encoder.encode(
              `id: ${id}\nevent: ${type}\ndata: ${JSON.stringify(data)}\n\n`,
            ),
          );
      };
      const pump = async () => {
        try {
          controller.enqueue(encoder.encode("retry: 5000\n\n"));
          send("ready", { cursor });
          const until = Date.now() + 20000;
          do {
            const current = await authenticate(request, db);
            if (stopped) break;
            if (current?.user?.id !== auth.user.id) {
              send("session.revoked", { code: "REG_AUTH_REVOKED" });
              break;
            }
            const rows = await db.all(
              "SELECT rowid AS sequence,kind,target,created FROM events WHERE owner=? AND rowid>? ORDER BY rowid LIMIT 101",
              auth.user.id,
              cursor,
            );
            if (stopped) break;
            if (rows.length > 100) {
              cursor = (
                await db.get(
                  "SELECT max(rowid) AS n FROM events WHERE owner=?",
                  auth.user.id,
                )
              ).n;
              send("registry.changed", { kind: "resync.required" });
            } else
              for (const row of rows) {
                cursor = Number(row.sequence);
                send("registry.changed", row);
              }
            if (Date.now() >= until || stopped) break;
            controller.enqueue(encoder.encode(": heartbeat\n\n"));
            await new Promise((resolve) => {
              wake = resolve;
              timer = setTimeout(resolve, 5000);
            });
          } while (!stopped);
        } catch {
          if (!stopped)
            send("resync.required", { code: "REG_REALTIME_RECONNECT" });
        } finally {
          if (!stopped) controller.close();
          stop();
          request.signal.removeEventListener("abort", stop);
        }
      };
      void pump();
    },
    cancel() {
      stop();
      request.signal.removeEventListener("abort", stop);
    },
  });
  return new Response(stream, {
    headers: {
      "Content-Type": "text/event-stream; charset=utf-8",
      "Cache-Control": "no-store",
      "X-Accel-Buffering": "no",
    },
  });
}
