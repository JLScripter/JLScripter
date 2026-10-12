const parser = require("../model/parser");
const resolution = require("../model/resolution");
const registry = require("../registry/library-registry");
function callable(document, position) {
  const offset = document.offsetAt(position);
  const tokens = parser
    .analyze(document)
    .tokens.filter((t) => t.offset < offset && t.kind !== "comment");
  const stack = [];
  const matching = { ")": "(", "]": "[", "}": "{" };
  for (const token of tokens) {
    if (["(", "[", "{"].includes(token.value)) stack.push({ token, commas: 0 });
    else if (matching[token.value]) {
      if (stack.at(-1)?.token.value === matching[token.value]) stack.pop();
    } else if (token.value === "," && stack.length) stack.at(-1).commas++;
  }
  const call = [...stack].reverse().find((s) => s.token.value === "(");
  if (!call) return null;
  const before = document.getText().slice(0, call.token.offset);
  const path = before
    .match(/([A-Za-z_]\w*(?:\s*\.\s*[A-Za-z_]\w*)*)\s*$/)?.[1]
    ?.replace(/\s/g, "");
  if (!path) return null;
  const node = path.includes(".")
    ? resolution.member(document, position, path)?.value
    : resolution.symbol(document, position, path) || registry.builtins?.[path];
  if (
    !node ||
    (!node.parameters && !["method", "function"].includes(node.kind))
  )
    return null;
  return {
    name: path,
    node,
    activeParameter: call.commas,
    argumentsStart: call.token.end,
  };
}
module.exports = { callable };
