function parameters(node) {
  const values = node.parameterDetails || node.parameters;
  return Array.isArray(values)
    ? values.map((p) => (typeof p === "string" ? { name: p } : p))
    : null;
}
function parameterLabel(p) {
  return (
    p.name +
    (p.optional ? "?" : "") +
    (p.type && p.type !== "ANY" ? ": " + p.type : "")
  );
}
function signatureLabel(name, node) {
  const params = parameters(node);
  return (
    name +
    "(" +
    (params ? params.map(parameterLabel).join(", ") : "…") +
    ")" +
    (node.returnType ? " → " + node.returnType : "")
  );
}
function snippetPreview(snippet) {
  return snippet
    .replace(/\$\{\d+\|([^}]+)\|\}/g, (_, choices) => choices.split(",")[0])
    .replace(/\$\{\d+:([^}]*)\}/g, "$1")
    .replace(/\$\{\d+\}|\$\d+/g, "")
    .split("\n")
    .map((line) => line.replace(/\s+$/, ""))
    .join("\n");
}
function documentation(name, node, snippet) {
  const parts = [];
  if (node.module)
    parts.push("Módulo: `#" + node.module.replace(/^#/, "") + "`");
  if (node.kind === "function" || node.kind === "method" || node.parameters)
    parts.push("```jls\n" + signatureLabel(name, node) + "\n```");
  if (node.documentation) parts.push(node.documentation);
  if (snippet) parts.push("```jls\n" + snippetPreview(snippet) + "\n```");
  for (const param of parameters(node) || []) {
    if (param.documentation || param.aliases?.length)
      parts.push(
        "`" +
          param.name +
          "`" +
          (param.aliases?.length
            ? " (aliases: " + param.aliases.join(", ") + ")"
            : "") +
          ": " +
          (param.documentation || ""),
      );
  }
  return parts.join("\n\n");
}
module.exports = {
  parameters,
  parameterLabel,
  signatureLabel,
  documentation,
  snippetPreview,
};
