import { emitKeypressEvents } from "node:readline";
import { createInterface } from "node:readline/promises";

export class ExitCLI extends Error {}
export function clean(value) {
  return String(value ?? "")
    .replace(/\x1b\][^\x07]*(?:\x07|\x1b\\)/g, "")
    .replace(/\x1b\[[0-?]*[ -/]*[@-~]/g, "")
    .replace(/[\x00-\x1f\x7f-\x9f]/g, " ");
}
export function textWidth(value) {
  return [...clean(value)].reduce(
    (n, c) =>
      n +
      (/[\u0300-\u036f]/.test(c)
        ? 0
        : c.codePointAt(0) >= 0x1100 &&
            /[\u1100-\u115f\u2e80-\ua4cf\uac00-\ud7a3\uf900-\ufaff\uff01-\uff60]/u.test(
              c,
            )
          ? 2
          : 1),
    0,
  );
}
export function fit(value, width) {
  let out = "";
  for (const c of clean(value)) {
    if (textWidth(out + c) > width) break;
    out += c;
  }
  return out + " ".repeat(Math.max(0, width - textWidth(out)));
}
function wrap(value, width) {
  let chars = [...clean(value)],
    lines = [];
  if (!chars.length) return [""];
  while (chars.length) {
    let used = 0,
      index = 0,
      lastSpace = -1;
    for (; index < chars.length; index++) {
      const size = textWidth(chars[index]);
      if (used + size > width) break;
      used += size;
      if (chars[index] === " ") lastSpace = index;
    }
    if (index === 0) index = 1;
    if (index < chars.length && lastSpace > index / 2) index = lastSpace;
    lines.push(chars.slice(0, index).join("").trimEnd());
    chars = chars.slice(index);
    while (chars[0] === " ") chars.shift();
  }
  return lines;
}

export class TerminalUI {
  constructor({
    input = process.stdin,
    output = process.stdout,
    env = process.env,
    color = true,
  } = {}) {
    Object.assign(this, { input, output, env });
    this.interactive = !!(
      input.isTTY &&
      output.isTTY &&
      input.setRawMode &&
      (env.TERM !== "dumb" || process.platform === "win32")
    );
    this.color = !!(
      color &&
      output.isTTY &&
      env.NO_COLOR === undefined &&
      env.TERM !== "dumb"
    );
  }
  paint(text, tone = "mint") {
    return this.color
      ? `\x1b[${{ mint: 96, muted: 90, warning: 33, error: 91, success: 92 }[tone] || 96}m${text}\x1b[0m`
      : text;
  }
  frame(title, lines = []) {
    const width = Math.max(20, Math.min(62, (this.output.columns || 80) - 2)),
      ascii = this.env.JLSR_ASCII === "1";
    const [tl, tr, bl, br, h, v] = ascii
      ? ["+", "+", "+", "+", "-", "|"]
      : ["╔", "╗", "╚", "╝", "═", "║"];
    const heading = clean(title),
      left = Math.max(
        0,
        Math.floor((width - 2 - Math.min(textWidth(heading), width - 2)) / 2),
      );
    return [
      this.paint(tl + h.repeat(width - 2) + tr),
      this.paint(v) +
        fit(" ".repeat(left) + heading, width - 2) +
        this.paint(v),
      this.paint(bl + h.repeat(width - 2) + br),
      "",
      ...lines.flatMap((line) =>
        wrap(line, Math.max(10, (this.output.columns || 80) - 2)),
      ),
      "",
    ].join("\n");
  }
  show(title, lines = []) {
    this.output.write(this.frame(title, lines) + "\n");
  }
  restore() {
    if (this.interactive) {
      // Stop the pending raw read before switching Windows back to line mode.
      // Reversing this order can leave a ConPTY child waiting for another Enter.
      this.input.pause();
      this.input.setRawMode(false);
      this.input.unref?.();
      this.output.write("\x1b[?25h\x1b[0m");
    }
  }
  async choose(
    title,
    lines,
    options,
    {
      initial = 0,
      footer = "↑↓ Navegar    Enter Selecionar    Esc Voltar    Q Sair",
    } = {},
  ) {
    if (!this.interactive) return null;
    if (!options.length) return null;
    let index = Math.min(initial, options.length - 1),
      previousRaw = !!this.input.isRaw,
      wasPaused = this.input.readableFlowing !== true;
    emitKeypressEvents(this.input);
    return new Promise((resolve, reject) => {
      const draw = () => {
        const wrapped = lines.flatMap((line) =>
          wrap(line, Math.max(10, (this.output.columns || 80) - 2)),
        );
        const maxInfo = Math.max(1, (this.output.rows || 32) - 12),
          info =
            wrapped.length > maxInfo
              ? [
                  ...wrapped.slice(0, maxInfo - 1),
                  "… consulte Status para os detalhes.",
                ]
              : wrapped;
        const head = this.frame(title, info),
          available = Math.max(
            3,
            (this.output.rows || 32) - head.split("\n").length - 4,
          ),
          start = Math.max(
            0,
            Math.min(
              index - Math.floor(available / 2),
              options.length - available,
            ),
          );
        const rows = options
          .slice(start, start + available)
          .map((option, i) => {
            const selected = i + start === index;
            return (
              (selected ? this.paint("> ", "mint") : "  ") +
              (selected
                ? this.paint(
                    fit(
                      option.label,
                      (this.output.columns || 80) - 4,
                    ).trimEnd(),
                  )
                : fit(option.label, (this.output.columns || 80) - 4).trimEnd())
            );
          });
        this.output.write(
          "\x1b[2J\x1b[H\x1b[?25l" +
            head +
            rows.join("\n") +
            "\n\n" +
            this.paint(clean(footer), "muted") +
            "\n",
        );
      };
      const finish = (value, error) => {
        this.input.off("keypress", key);
        this.input.off("end", end);
        this.output.off("resize", draw);
        if (wasPaused) this.input.pause();
        this.input.setRawMode(previousRaw);
        this.output.write("\x1b[?25h");
        error ? reject(error) : resolve(value);
      };
      const end = () => finish(null, new ExitCLI());
      const key = (character, event = {}) => {
        if (
          (event.ctrl && event.name === "c") ||
          character === "q" ||
          character === "Q"
        )
          return end();
        if (event.name === "escape") return finish(null);
        if (event.name === "up")
          index = (index - 1 + options.length) % options.length;
        else if (event.name === "down") index = (index + 1) % options.length;
        else if (event.name === "home") index = 0;
        else if (event.name === "end") index = options.length - 1;
        else if (event.name === "return") return finish(options[index].value);
        else return;
        draw();
      };
      this.input.on("keypress", key);
      this.input.once("end", end);
      this.output.on("resize", draw);
      this.input.setRawMode(true);
      this.input.resume();
      draw();
    });
  }
  async ask(label, { initial = "" } = {}) {
    if (!this.interactive)
      throw new Error(
        "Entrada interativa indisponível. Informe as opções pelo comando.",
      );
    const input = createInterface({ input: this.input, output: this.output }),
      abort = new AbortController();
    const interrupt = () => abort.abort();
    input.once("SIGINT", interrupt);
    input.once("close", interrupt);
    try {
      if (initial) input.write(initial);
      return await input.question(clean(label) + ": ", {
        signal: abort.signal,
      });
    } catch (error) {
      if (abort.signal.aborted) throw new ExitCLI();
      throw error;
    } finally {
      input.off("SIGINT", interrupt);
      input.off("close", interrupt);
      input.close();
    }
  }
  async page(title, lines) {
    this.show(title, lines);
    if (this.interactive)
      await this.choose(title, lines, [{ label: "Voltar", value: "back" }]);
  }
  async working(title, task) {
    if (!this.interactive) return task();
    const frames = ["◐", "◓", "◑", "◒"];
    let tick = 0;
    const draw = () =>
      this.output.write(
        "\r" +
          this.paint(
            frames[tick++ % frames.length] + " " + clean(title),
            "muted",
          ),
      );
    draw();
    const timer = setInterval(draw, 120);
    timer.unref();
    try {
      return await task();
    } finally {
      clearInterval(timer);
      this.output.write("\r\x1b[2K");
    }
  }
  async cancellable(task) {
    if (!this.interactive) return task(undefined);
    const abort = new AbortController(),
      previousRaw = !!this.input.isRaw,
      wasPaused = this.input.readableFlowing !== true;
    emitKeypressEvents(this.input);
    const key = (char, event = {}) => {
      if (
        event.name === "escape" ||
        (event.ctrl && event.name === "c") ||
        char === "q"
      )
        abort.abort();
    };
    this.input.on("keypress", key);
    this.input.setRawMode(true);
    this.input.resume();
    try {
      return await task(abort.signal);
    } catch (error) {
      if (abort.signal.aborted) return { cancelled: true };
      throw error;
    } finally {
      this.input.off("keypress", key);
      if (wasPaused) this.input.pause();
      this.input.setRawMode(previousRaw);
      this.output.write("\x1b[?25h");
    }
  }
}
