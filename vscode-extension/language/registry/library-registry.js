"use strict";

// Production consumes only public metadata shipped in the VSIX. It never
// searches the source checkout and does not need a compiler installation.
const metadata = require("../../generated/library-metadata.json");
function freeze(value) {
  if (value && typeof value === "object" && !Object.isFrozen(value)) {
    Object.freeze(value);
    for (const child of Object.values(value)) freeze(child);
  }
  return value;
}
freeze(metadata);
function getRoot(name) {
  return metadata.roots[String(name).replace(/^#/, "")];
}
function getType(name) {
  return metadata.types[name];
}
function resolvePath(root, members = []) {
  let node = typeof root === "string" ? getRoot(root) || getType(root) : root;
  for (const member of members)
    node =
      node?.children?.[member] || getType(node?.returnType)?.children?.[member];
  return node;
}
module.exports = {
  ...metadata,
  builtinNames: Object.freeze(Object.keys(metadata.builtins)),
  keywordNames: Object.freeze(Object.keys(metadata.keywords)),
  getRoot,
  root: getRoot,
  getType,
  type: getType,
  resolvePath,
  listModules: () => metadata.imports.slice(),
};
