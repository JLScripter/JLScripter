import { readConfiguration } from "./config.mjs";
import { createApplication } from "./app.mjs";
const { port, host, origin, databasePath } = readConfiguration();
const app = createApplication({
  databasePath,
  origin,
});
app.server.on("error", (e) => {
  console.error(`Não foi possível iniciar o backend: ${e.message}`);
  process.exitCode = 1;
  app.db.close();
});
app.server.listen(port, host, () => {
  console.log(`JLS Registrer backend: http://${host}:${port}`);
  console.log(`Origem da aplicação: ${origin}`);
  console.log(
    "APIs .jls: rascunhos disponíveis; runner de hospedagem não configurado.",
  );
});
let stopping = false;
for (const signal of ["SIGINT", "SIGTERM"])
  process.on(signal, async () => {
    if (stopping) return;
    stopping = true;
    await app.close();
    process.exit(0);
  });
