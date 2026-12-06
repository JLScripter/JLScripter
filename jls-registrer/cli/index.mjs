#!/usr/bin/env node
import { RegistryCLI } from "./application.mjs";
import { ExitCLI, clean } from "./terminal.mjs";
import { RegistryError } from "../shared/registry-client.mjs";

const application = new RegistryCLI();
application
  .run(process.argv.slice(2))
  .catch((error) => {
    if (error instanceof ExitCLI) return;
    const message =
      error.code === "EEXIST"
        ? "Destino já existe. Escolha outro --out."
        : error.message;
    if (application.flags?.json)
      process.stderr.write(
        JSON.stringify({
          error: {
            code: error instanceof RegistryError ? error.code : "REG_CLI_ERROR",
            message: clean(message),
            requestId: error.requestId || null,
          },
        }) + "\n",
      );
    else
      process.stderr.write(
        application.ui.frame("Não foi possível concluir", [
          ...(error instanceof RegistryError ? [error.code] : []),
          ...message.split(/\r?\n/),
          ...(error.requestId ? ["Request ID: " + error.requestId] : []),
        ]) + "\n",
      );
    process.exitCode = 1;
  })
  .finally(async () => {
    application.ui.restore();
    if (application.ui.interactive) {
      // This executable owns the child process, not the JLShell console.
      // Flush completed results before releasing Windows' pending TTY reader.
      // Do not put process.exit in the reusable RegistryCLI/TerminalUI classes.
      await Promise.all(
        [process.stdout, process.stderr].map(
          (stream) => new Promise((done) => stream.write("", done)),
        ),
      );
      process.exit(process.exitCode || 0);
    }
  });
