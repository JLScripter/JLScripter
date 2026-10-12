const vscode = require("vscode");
const parser = require("../model/parser");
const resolution = require("../model/resolution");
const registry = require("../registry/library-registry");
const { documentation, signatureLabel } = require("./presentation");
module.exports = {
  provideHover(document, position, cancellation) {
    if (
      cancellation?.isCancellationRequested ||
      !parser.isCodeAt(document, position)
    )
      return null;
    const range = document.getWordRangeAtPosition(position);
    if (!range) return null;
    const name = document.getText(range);
    const prefix = document.getText().slice(0, document.offsetAt(range.end));
    const chain = prefix
      .match(/([A-Za-z_]\w*(?:\s*\.\s*[A-Za-z_]\w*)+)$/)?.[1]
      ?.replace(/\s/g, "");
    const native = chain && resolution.member(document, position, chain);
    if (native)
      return new vscode.Hover(
        new vscode.MarkdownString(
          documentation(chain, { ...native.value, module: native.module }),
        ),
        range,
      );
    if (chain) return null; // Unknown object members are not global built-ins.
    const local = resolution.symbol(document, position, name);
    if (local) {
      const type =
        local.type || resolution.inferredType(document, position, local);
      const text = local.parameters
        ? documentation(local.name, {
            ...local,
            kind: "function",
            documentation: "Função declarada neste projeto.",
          })
        : local.module
          ? "```jls\nimport #" + local.module + " como " + local.name + "\n```"
          : "```jls\n" +
            local.name +
            (type ? " : " + type : "") +
            "\n```\n\n" +
            (local.parameter
              ? "Parâmetro."
              : local.constant
                ? "Vínculo constante."
                : "Variável local.");
      return new vscode.Hover(new vscode.MarkdownString(text), range);
    }
    const builtin = registry.builtins?.[name];
    if (builtin)
      return new vscode.Hover(
        new vscode.MarkdownString(documentation(name, builtin)),
        range,
      );
    return null;
  },
};
