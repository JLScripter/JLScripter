const parser = require("./parser");
const api = require("../registry/api-tree");
const { parseExpression } = require("./expressions");
function typeNode(name) {
  if (!name) return null;
  if (typeof name === "object") return name;
  const found = api.types?.[name] || api.types?.[name.toLowerCase()];
  return found ? { ...found, type: name, valueType: name } : null;
}
function symbol(document, position, name) {
  if (!name || !parser.isCodeAt(document, position)) return null;
  const model = parser.analyze(document),
    offset = document.offsetAt(position),
    code = model.code;
  const at = parser.tokenAt(model, offset, true),
    index =
      at?.token.kind === "identifier" &&
      at.token.value === name &&
      offset <= at.token.end
        ? at.index
        : -1;
  if (
    index >= 0 &&
    (code[index - 1]?.value === "." || code[index + 1]?.value === ":")
  )
    return null;
  const declaration = (parser.symbolIndex(model).get(name) || []).find(
    (s) =>
      !s.imported && s.name === name && s.offset <= offset && offset <= s.end,
  );
  const found = declaration || parser.lookup(model, offset, name);
  if (!found || found.parameters || found.module) return found;
  const value = symbolNode(model, found);
  return value?.valueType || value?.type
    ? { ...found, type: value.valueType || value.type }
    : found;
}
function inference(model, expression, offset, seen = new Set()) {
  if (!expression || seen.size > 48) return null;
  const unknown = (name) => ({ kind: "value", valueType: name, type: name });
  switch (expression.kind) {
    case "literal":
      return typeNode(expression.type) || unknown(expression.type);
    case "list":
      return {
        ...(typeNode("List") || typeNode("list") || unknown("list")),
        elementType: inference(model, expression.element, offset, seen),
      };
    case "object": {
      const children = {};
      for (const [name, property] of Object.entries(expression.properties)) {
        const value = inference(
          model,
          property.expression,
          offset,
          new Set(seen),
        );
        children[name] = {
          kind: "property",
          valueType: value?.valueType || value?.type,
          valueNode: value,
          children: value?.children,
          source: {
            uri: model.uri,
            offset: property.offset,
            end: property.end,
          },
        };
      }
      return { kind: "object", valueType: "object", children };
    }
    case "reference": {
      const declaration = parser.lookup(
        model,
        expression.offset ?? offset,
        expression.name,
      );
      if (declaration) return symbolNode(model, declaration, seen);
      if (["system", "time", "tempo"].includes(expression.name))
        return api.roots[expression.name];
      return api.builtins?.[expression.name] || null;
    }
    case "member": {
      const receiver = inference(model, expression.receiver, offset, seen);
      return (
        receiver?.children?.[expression.name] ||
        receiver?.valueNode?.children?.[expression.name] ||
        null
      );
    }
    case "call": {
      const callable = inference(model, expression.callee, offset, seen);
      if (!callable) return null;
      if (callable.returnNode) return callable.returnNode;
      if (callable.returnType === "self") return callable.receiver || null;
      return (
        typeNode(callable.returnType) ||
        (callable.returnType ? unknown(callable.returnType) : null)
      );
    }
    case "index":
      return (
        inference(model, expression.receiver, offset, seen)?.elementType || null
      );
    case "unary":
      return expression.operator === "!"
        ? typeNode("boolean") || unknown("boolean")
        : typeNode("number") || unknown("number");
    case "binary": {
      if (
        ["==", "!=", "<", "<=", ">", ">=", "&&", "||"].includes(
          expression.operator,
        )
      )
        return typeNode("boolean") || unknown("boolean");
      const left = inference(model, expression.left, offset, seen),
        right = inference(model, expression.right, offset, seen);
      if (
        expression.operator === "+" &&
        [left?.valueType, right?.valueType, left?.type, right?.type].includes(
          "string",
        )
      )
        return typeNode("string") || unknown("string");
      return left && right ? typeNode("number") || unknown("number") : null;
    }
    default:
      return null;
  }
}
function symbolNode(model, declaration, seen = new Set()) {
  if (seen.has(declaration.id)) return null;
  seen = new Set(seen);
  seen.add(declaration.id);
  if (declaration.module) return api.roots[declaration.module];
  const owner = declaration.ownerModel || model;
  if (declaration.callbackContext) {
    const context = declaration.callbackContext,
      callable = inference(owner, context.callee, declaration.offset, seen);
    const parameter =
      callable?.parameters?.[context.argument] ||
      (callable?.variadic ? callable.parameters?.at(-1) : null);
    const type = parameter?.callbackParameters?.[context.parameterIndex];
    if (type) return typeNode(type) || { kind: "value", type, valueType: type };
  }
  if (declaration.parameters) {
    const returns = (declaration.returnExpressions || [])
      .map((expr) =>
        inference(
          owner,
          expr,
          expr?.start ?? declaration.offset,
          new Set(seen),
        ),
      )
      .filter(Boolean);
    const unique =
      returns.length &&
      returns.every(
        (value) =>
          value === returns[0] ||
          (value.valueType && value.valueType === returns[0].valueType),
      );
    return {
      kind: "function",
      parameters:
        declaration.parameterDetails ||
        declaration.parameters.map((name) => ({ name })),
      returnNode: unique ? returns[0] : null,
      symbol: declaration,
    };
  }
  return (
    inference(owner, declaration.initializer, declaration.offset, seen) ||
    typeNode(declaration.type)
  );
}
function member(document, position, chain) {
  const model = parser.analyze(document),
    offset = document.offsetAt(position);
  if (!parser.isCodeAt(document, position) || !chain) return null;
  // Parse only the requested receiver expression, preserving the document's
  // scope/offset resolution. Supports app, db.open(...), nested fields and calls.
  const temporary = parser.analyzeText(chain),
    expression = parseExpression(temporary, 0, temporary.code.length);
  const remap = (node) => {
    if (!node) return node;
    if (node.kind === "reference") return { ...node, offset };
    const result = { ...node };
    for (const key of ["receiver", "callee", "left", "right", "operand"])
      if (result[key]) result[key] = remap(result[key]);
    return result;
  };
  const value = inference(model, remap(expression), offset);
  if (!value) return null;
  const rootName = temporary.code.find(
    (token) => token.kind === "identifier",
  )?.value;
  const binding = parser.lookup(model, offset, rootName);
  return {
    module:
      binding?.module ||
      (["system", "time", "tempo"].includes(rootName)
        ? rootName
        : value.module || null),
    value,
    symbol: binding,
  };
}
function inferredType(document, position, declaration) {
  const value = symbolNode(parser.analyze(document), declaration);
  return (
    value?.valueType ||
    value?.type ||
    (declaration.parameters
      ? "function"
      : declaration.module
        ? `#${declaration.module}`
        : null)
  );
}
module.exports = {
  member,
  symbol,
  inference,
  symbolNode,
  inferredType,
  typeNode,
};
