const assert = require("assert");
const api = require("../language/registry/api-tree");

const expected = {
  file: [
    "read",
    "write",
    "append",
    "exists",
    "copy",
    "move",
    "delete",
    "size",
    "folder",
    "readBytes",
    "lerBytes",
    "writeBytes",
    "escreverBytes",
    "appendBytes",
    "adicionarBytes",
  ],
  process: ["run", "start", "list", "exists"],
  env: ["has", "remove", "load"],
  thread: ["create", "run"],
  log: ["warning", "error", "file", "level", "format"],
  compress: [
    "create",
    "extract",
    "list",
    "gzipBytes",
    "compactarBytes",
    "gunzipBytes",
    "descompactarBytes",
  ],
  csv: ["read", "write"],
  xml: ["read", "create", "save"],
  cli: ["create"],
  image: ["open", "fromBytes", "deBytes"],
  audio: ["open", "fromBytes", "deBytes"],
};

for (const [moduleName, names] of Object.entries(expected)) {
  for (const name of names) {
    assert(
      api.roots[moduleName].children[name],
      `${moduleName}.${name} ausente do IntelliSense`,
    );
  }
}

for (const name of [
  "sqrt",
  "mean",
  "vector",
  "matrix",
  "inverse",
  "random",
  "degrees",
]) {
  assert(api.roots.math.children[name], `math.${name} ausente do IntelliSense`);
}

assert(api.roots.file.children.folder.children.create);
assert(api.roots.crypto.children.base64.children.encode);
assert(api.roots.crypto.children.base64.children.decodeBytes);
assert(api.roots.crypto.children.base64.children.decodificarBytes);
assert(api.roots.crypto.children.aes.children.encrypt);
assert(api.roots.net.children.tcp.children.connect);
assert(api.roots.test.children.equal);
console.log(
  "library-aliases: runtime PT/EN surface synchronized with IntelliSense",
);
