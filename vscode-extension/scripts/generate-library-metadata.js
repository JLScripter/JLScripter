/* Development-only interface extractor. Never loaded by the extension host.
 * Reads the compiler/runtime, emits public names and contracts, not C++ bodies.
 */
"use strict";

const fs = require("fs");
const path = require("path");
const crypto = require("crypto");
const extension = path.resolve(__dirname, "..");
const sourceRoot = path.resolve(extension, "..", "src");
const output = path.join(extension, "generated", "library-metadata.json");
const files = new Map();
const warnings = [];

function read(relative) {
  const file = relative.replace(/\\/g, "/");
  if (!files.has(file))
    files.set(file, fs.readFileSync(path.join(sourceRoot, file), "utf8"));
  return files.get(file);
}
function implementationFiles(directory) {
  return fs
    .readdirSync(path.join(sourceRoot, directory), { withFileTypes: true })
    .flatMap((entry) =>
      entry.isDirectory()
        ? implementationFiles(`${directory}/${entry.name}`)
        : entry.name.endsWith(".cpp")
          ? [`${directory}/${entry.name}`]
          : [],
    )
    .sort();
}
function strings(text) {
  return [...text.matchAll(/"((?:\\.|[^"\\])*)"/g)].map((m) => {
    try {
      return JSON.parse(`"${m[1]}"`);
    } catch {
      return m[1];
    }
  });
}
// A token stream and balanced delimiters keep nested lambdas/config objects
// separate. Regexes below only recognize individual public registration forms.
function tokenize(text) {
  const tokens = [];
  const re =
    /\/\*[\s\S]*?\*\/|\/\/[^\r\n]*|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|[A-Za-z_]\w*|\d+(?:\.\d+)?|->|::|==|!=|&&|\|\||[^\s]/g;
  for (const m of text.matchAll(re)) {
    if (m[0].startsWith("//") || m[0].startsWith("/*")) continue;
    tokens.push({ value: m[0], start: m.index, end: m.index + m[0].length });
  }
  const stack = [];
  const pairs = new Map();
  const opening = { "(": ")", "[": "]", "{": "}" };
  tokens.forEach((t, i) => {
    if (Object.hasOwn(opening, t.value)) stack.push(i);
    else if ([")", "]", "}"].includes(t.value)) {
      const j = stack.pop();
      if (j !== undefined && opening[tokens[j].value] === t.value) {
        pairs.set(i, j);
        pairs.set(j, i);
      }
    }
  });
  return { text, tokens, pairs };
}
function slice(stream, from, to) {
  if (from >= to) return "";
  return stream.text.slice(
    stream.tokens[from].start,
    stream.tokens[to - 1].end,
  );
}
function args(stream, open) {
  const close = stream.pairs.get(open);
  if (close === undefined) return [];
  const result = [];
  let start = open + 1;
  for (let i = start; i < close; i++) {
    if (["(", "[", "{"].includes(stream.tokens[i].value) && stream.pairs.has(i))
      i = stream.pairs.get(i);
    else if (stream.tokens[i].value === ",") {
      result.push(slice(stream, start, i));
      start = i + 1;
    }
  }
  result.push(slice(stream, start, close));
  return result;
}
function bodyAfter(stream, index) {
  let i = index;
  while (i < stream.tokens.length && stream.tokens[i].value !== "{") i++;
  return stream.pairs.has(i) ? slice(stream, i + 1, stream.pairs.get(i)) : "";
}
function source(relative, text, offset = 0) {
  return {
    file: `src/${relative}`,
    line: text.slice(0, offset).split(/\r?\n/).length,
  };
}
const valueTypes = {
  NUMBER: "number",
  STRING: "string",
  BOOLEAN: "boolean",
  LISTA: "list",
  OBJECT: "object",
  NATIVE_OBJECT: "native",
  DURATION: "duration",
  BYTES: "ByteBuffer",
  NULL_VALUE: "null",
  VOID: "void",
  FUNCTION: "function",
  MODULE: "module",
};
function typesIn(text) {
  return [...text.matchAll(/ValueType::(\w+)/g)].map(
    (m) => valueTypes[m[1]] || m[1],
  );
}
function publicNode(kind, relative, text, offset) {
  return {
    kind,
    documentation: "Interface pública do runtime JLScript.",
    source: source(relative, text, offset),
  };
}

function legacySignature(body) {
  let min;
  let max;
  const count = body.match(
    /(?:ModuleUtils::quantidade|NativeValidation::count)\([^,]+,\s*(\d+),\s*(\d+)/,
  );
  const exact = body.match(/exigir\([^,]+,\s*(\d+)/);
  const check = body.match(/(?:\w+)\.size\(\)\s*!=\s*(\d+)/);
  if (count) {
    min = +count[1];
    max = +count[2];
  } else if (exact) {
    min = +exact[1];
    max = min;
  } else if (check) {
    min = +check[1];
    max = min;
  } else if (/if\s*\(\s*!\w+\.empty\(\)\s*\)\s*(?:\{\s*)?throw/.test(body)) {
    min = 0;
    max = 0;
  }
  const params = Array.from({ length: max || 0 }, (_, i) => ({
    name: `arg${i + 1}`,
    optional: i >= (min || 0),
    inferredName: true,
  }));
  for (const m of body.matchAll(
    /(?:const\s+)?(?:std::string|auto|double|Value|int)\s+(\w+)\s*=\s*(?:ModuleUtils::(texto|numero)\([^,]+,\s*(\d+)|(?:a|args|arguments|argumentos)\s*\[\s*(\d+)\s*\])/g,
  )) {
    const i = +(m[3] ?? m[4]);
    if (params[i]) {
      params[i].name = m[1];
      delete params[i].inferredName;
      if (m[2]) params[i].type = m[2] === "texto" ? "string" : "number";
    }
  }
  return {
    ...(max !== undefined
      ? { parameters: params, minArgs: min, maxArgs: max }
      : { signatureKnown: false }),
  };
}
function resolveLambda(stream, expression = "", before) {
  if (/^\s*\[/.test(expression)) return expression;
  if (/^\w+$/.test(expression.trim())) {
    const name = expression.trim();
    const re = new RegExp(`(?:const\\s+)?auto\\s+${name}\\s*=`, "g");
    const matches = [...stream.text.slice(0, before).matchAll(re)];
    if (matches.length) {
      const index = stream.tokens.findIndex(
        (t) => t.start >= matches.at(-1).index + matches.at(-1)[0].length,
      );
      return bodyAfter(stream, index);
    }
  }
  return expression;
}
function inferReturn(body, helpers = new Map(), seen = new Set()) {
  const native = body.match(/make_shared<(\w+)>/);
  if (native && /Value::fromNative/.test(body)) return native[1];
  const factories = [...body.matchAll(/return\s+([A-Za-z_]\w*)\s*\(/g)];
  for (const m of factories) {
    if (seen.has(m[1]) || !helpers.has(m[1])) continue;
    seen.add(m[1]);
    const result = inferReturn(helpers.get(m[1]), helpers, seen);
    if (result) return result;
  }
  const converted = [
    ...body.matchAll(
      /return\s+Value::(fromString|fromNumber|fromBoolean|fromLista|fromObject|fromBytes|null|semRetorno)\s*\(/g,
    ),
  ].map(
    (m) =>
      ({
        fromString: "string",
        fromNumber: "number",
        fromBoolean: "boolean",
        fromLista: "list",
        fromObject: "object",
        fromBytes: "ByteBuffer",
        null: "null",
        semRetorno: "void",
      })[m[1]],
  );
  return converted.length && converted.every((t) => t === converted[0])
    ? converted[0]
    : undefined;
}
function collectHelpers(stream) {
  const result = new Map();
  const ts = stream.tokens;
  for (let i = 1; i < ts.length - 2; i++) {
    if (ts[i + 1].value !== "(" || !/^[A-Za-z_]\w*$/.test(ts[i].value))
      continue;
    if (["if", "for", "while", "switch", "catch"].includes(ts[i].value))
      continue;
    const end = stream.pairs.get(i + 1);
    let next = end === undefined ? undefined : end + 1;
    while (
      next !== undefined &&
      ["const", "noexcept", "override", "final", "&"].includes(ts[next]?.value)
    )
      next++;
    if (
      next !== undefined &&
      ts[next]?.value === "{" &&
      ts[i - 1].value !== "return"
    )
      result.set(ts[i].value, bodyAfter(stream, next));
  }
  for (const m of stream.text.matchAll(/(?:const\s+)?auto\s+(\w+)\s*=\s*\[/g)) {
    const index = stream.tokens.findIndex(
      (t) => t.start >= m.index + m[0].length - 1,
    );
    result.set(m[1], bodyAfter(stream, index));
  }
  return result;
}
function helperSignature(body, helpers, seen = new Set()) {
  const direct = legacySignature(body);
  if (direct.parameters) return direct;
  for (const match of body.matchAll(
    /\b([A-Za-z_]\w*)\s*\([^;]*?\b(?:a|args|arguments|argumentos)\b/g,
  )) {
    if (seen.has(match[1]) || !helpers.has(match[1])) continue;
    seen.add(match[1]);
    const signature = helperSignature(helpers.get(match[1]), helpers, seen);
    if (signature.parameters) return signature;
  }
  return direct;
}
function enclosingFor(stream, position) {
  const ts = stream.tokens;
  for (let i = position - 1; i >= 0; i--) {
    if (ts[i].value === "for" && ts[i + 1]?.value === "(") {
      const end = stream.pairs.get(i + 1);
      if (end !== undefined && (end >= position || position - end < 220))
        return slice(stream, i + 2, end);
    }
    if (ts[i].value === "return" && position - i > 10) break;
  }
  return "";
}
function specNode(stream, spec, before, relative, offset, loop) {
  const prefix = stream.text.slice(0, before);
  const re = new RegExp(`FunctionSpec\\s+${spec}\\s*;`, "g");
  const declaration = [...prefix.matchAll(re)].at(-1);
  if (!declaration) return [];
  const text = prefix.slice(declaration.index);
  const nameExpr =
    text.match(new RegExp(`${spec}\\.name\\s*=\\s*([^;]+)`))?.[1] || "";
  let names = strings(nameExpr);
  if (!names.length && /\.first/.test(nameExpr))
    names = [...loop.matchAll(/\{\s*"([^"]+)"\s*,/g)].map((m) => m[1]);
  const aliases = strings(
    text.match(new RegExp(`${spec}\\.aliases\\s*=\\s*\\{([^}]+)`))?.[1] || "",
  );
  const parametersExpr =
    text.match(new RegExp(`${spec}\\.parameters\\s*=\\s*\\{([^;]+)`))?.[1] ||
    "";
  const parameters = [];
  for (const m of parametersExpr.matchAll(
    /ParameterSpec\("([^"]+)"(?:\s*,\s*\{([^}]+)\})?\)/g,
  ))
    parameters.push({
      name: m[1],
      optional: false,
      ...(m[2] ? { type: typesIn(m[2]).join("|") } : {}),
    });
  if (!parameters.length) {
    for (const varName of parametersExpr
      .replace(/[{}]/g, "")
      .split(",")
      .map((x) => x.trim())
      .filter((x) => /^\w+$/.test(x))) {
      const p = text.match(
        new RegExp(
          `ParameterSpec\\s+${varName}\\s*\\(\\s*"([^"]+)"(?:\\s*,\\s*\\{([^}]+)\\})?`,
        ),
      );
      if (p)
        parameters.push({
          name: p[1],
          optional: new RegExp(`${varName}\\.optional\\(`).test(text),
          ...(p[2] ? { type: typesIn(p[2]).join("|") } : {}),
        });
    }
  }
  parameters.forEach((p, i) => {
    const a = text.match(
      new RegExp(`${spec}\\.parameters\\[${i}\\]\\.aliases\\s*=\\s*\\{([^}]+)`),
    );
    if (a) p.aliases = strings(a[1]);
    p.optional ||= new RegExp(
      `${spec}\\.parameters\\[${i}\\]\\.optional\\(`,
    ).test(text);
  });
  const returns = typesIn(
    text.match(
      new RegExp(`${spec}\\.returns\\.types\\s*=\\s*\\{([^}]+)`),
    )?.[1] || "",
  );
  const documentation = strings(
    text.match(new RegExp(`${spec}\\.documentation\\s*=\\s*([^;]+)`))?.[1] ||
      "",
  )[0];
  return [...new Set([...names, ...aliases])].map((name) => [
    name,
    {
      ...publicNode("method", relative, stream.text, offset),
      parameters,
      minArgs: parameters.filter((p) => !p.optional).length,
      maxArgs: parameters.length,
      acceptsNamed: true,
      ...(returns.length === 1 ? { returnType: returns[0] } : {}),
      ...(documentation ? { documentation } : {}),
    },
  ]);
}

// Native objects can bind a shared FunctionSpec factory instead of registering
// separate callbacks per alias. Read each literal dispatch branch from that
// factory so the editor has the same parameter names as the runtime.
function nativeFactorySpecs(body, relative, text) {
  const declaration = body.match(/FunctionSpec\s+(\w+)\s*;/);
  if (!declaration) return [];
  const spec = declaration[1],
    stream = tokenize(body),
    result = [];
  for (let i = 0; i < stream.tokens.length; i++) {
    if (stream.tokens[i].value !== "if" || stream.tokens[i + 1]?.value !== "(")
      continue;
    const close = stream.pairs.get(i + 1);
    if (close === undefined || stream.tokens[close + 1]?.value !== "{")
      continue;
    const condition = slice(stream, i + 2, close);
    const names = [
      ...condition.matchAll(/\b(?:nome|name|method)\s*==\s*"([^"]+)"/g),
    ].map((m) => m[1]);
    const branch = bodyAfter(stream, close + 1);
    if (!names.length || !new RegExp(`${spec}\\.parameters\\s*=`).test(branch))
      continue;
    for (const name of names) {
      const fragment = `FunctionSpec ${spec}; ${spec}.name = ${JSON.stringify(name)}; ${branch}`;
      const parsed = specNode(
        tokenize(fragment),
        spec,
        fragment.length,
        relative,
        0,
        "",
      )[0]?.[1];
      if (!parsed) continue;
      const offset = Math.max(0, text.indexOf(body)) + stream.tokens[i].start;
      result.push([
        name,
        {
          ...parsed,
          source: source(relative, text, offset),
          signatureKnown: true,
        },
      ]);
    }
  }
  return result;
}

function extractModule(relative, externalModules = {}) {
  const text = read(relative);
  const stream = tokenize(text);
  const helpers = collectHelpers(stream);
  const modules = new Map(Object.entries(externalModules));
  const objectTypes = {};
  for (const m of text.matchAll(
    /(?:auto\s*\*|Module\s*\*)\s*(\w+)\s*=\s*new\s+Module\("([^"]+)"\)/g,
  ))
    modules.set(m[1], {
      ...publicNode("module", relative, text, m.index),
      children: {},
      runtimeName: m[2],
    });
  const ts = stream.tokens;
  const aliases = [];
  for (let i = 0; i < ts.length - 3; i++) {
    const owner = modules.get(ts[i].value);
    if (
      !owner ||
      !["->", "."].includes(ts[i + 1].value) ||
      ts[i + 3].value !== "("
    )
      continue;
    const method = ts[i + 2].value;
    const callArgs = args(stream, i + 3);
    if (
      ![
        "definirNativo",
        "definirNativoNomeado",
        "definirAliasNativo",
        "definir",
      ].includes(method)
    )
      continue;
    const names = strings(callArgs[0] || "");
    const loop = enclosingFor(stream, i);
    if (method === "definirAliasNativo") {
      if (names.length)
        aliases.push([owner, names[0], strings(callArgs[1] || "")[0]]);
      else
        for (const m of loop.matchAll(/\{\s*"([^"]+)"\s*,\s*"([^"]+)"\s*\}/g))
          aliases.push([owner, m[1], m[2]]);
      continue;
    }
    if (method === "definir") {
      const child = (callArgs[1] || "").match(/Value::fromModule\((\w+)\)/);
      for (const name of names) {
        if (child && modules.has(child[1])) {
          const node = modules.get(child[1]);
          // Module supports both a callable and a namespace of the same name.
          owner.children[name] = {
            ...node,
            ...owner.children[name],
            children: node.children,
          };
        } else
          owner.children[name] = {
            ...publicNode("constant", relative, text, ts[i].start),
            valueType:
              inferReturn(`return ${callArgs[1]};`, helpers) || "unknown",
          };
      }
      continue;
    }
    const body = resolveLambda(stream, callArgs.at(-1), ts[i].start);
    const spec = callArgs[0]?.match(/std::move\((\w+)\)/)?.[1];
    let entries;
    if (spec)
      entries = specNode(
        stream,
        spec,
        ts[i].start,
        relative,
        ts[i].start,
        loop,
      );
    else {
      const concrete = names.length
        ? names
        : strings(loop).filter((name) => /^[A-Za-z_]\w*$/.test(name));
      entries = concrete.map((name) => [
        name,
        {
          ...publicNode("method", relative, text, ts[i].start),
          ...helperSignature(body, helpers),
        },
      ]);
      if (method === "definirNativoNomeado")
        for (const [, node] of entries) {
          node.parameters = strings(callArgs[1]).map((name) => ({
            name,
            optional: false,
          }));
          node.acceptsNamed = true;
        }
    }
    for (const [name, node] of entries) {
      const returnType = inferReturn(body, helpers);
      if (returnType && (!node.returnType || node.returnType === "native"))
        node.returnType = returnType;
      const object = body.match(/return\s+Value::fromObject\((\w+)\)/)?.[1];
      if (object) {
        const shape = {
          kind: "type",
          children: {},
          documentation: `Objeto retornado por ${owner.runtimeName}.${name}.`,
        };
        const propertyPattern = new RegExp(
          `${object}->definir\\("([^\"]+)"\\s*,\\s*([^;]+);`,
          "g",
        );
        for (const field of body.matchAll(propertyPattern))
          shape.children[field[1]] = {
            ...publicNode("property", relative, text, ts[i].start),
            valueType: inferReturn(`return ${field[2]}`) || "unknown",
          };
        if (Object.keys(shape.children).length) {
          const typeName = `${owner.runtimeName}.${name}.Result`;
          objectTypes[typeName] = shape;
          node.returnType = typeName;
        }
      }
      if (name === "__call") owner.call = node;
      else owner.children[name] = { ...owner.children[name], ...node };
    }
  }
  for (const [owner, alias, target] of aliases) {
    if (!owner.children[target])
      warnings.push(
        `${relative}: alias ${alias} -> ${target} sem contrato extraído`,
      );
    else owner.children[alias] = { ...owner.children[target], aliasOf: target };
  }
  // Watch registers its public functions through a helper taking both names.
  for (const m of text.matchAll(/adicionar\((\w+),\s*"([^"]+)",\s*"([^"]+)"/g))
    if (modules.has(m[1]))
      for (const name of [m[2], m[3]])
        modules.get(m[1]).children[name] = {
          ...publicNode("method", relative, text, m.index),
          parameters: [
            { name: "consulta", optional: false, type: "string|object" },
          ],
          minArgs: 1,
          maxArgs: 1,
          returnType: "object",
        };
  const rootReturn = [...text.matchAll(/return\s+(\w+)\s*;/g)]
    .filter((m) => modules.has(m[1]))
    .at(-1);
  const root = rootReturn
    ? modules.get(rootReturn[1])
    : Object.values(externalModules)[0];
  if (!root) throw new Error(`Module root not found: ${relative}`);
  return { root, modules, helpers, objectTypes };
}

function factoryContract(
  relative,
  factory,
  name,
  alias,
  extra = null,
  offset = 0,
) {
  const text = read(relative),
    body = collectHelpers(tokenize(text)).get(factory);
  if (!body)
    throw new Error(`FunctionSpec factory not found: ${relative}:${factory}`);
  const spec = body.match(/FunctionSpec\s+(\w+)\s*;/)?.[1];
  if (!spec)
    throw new Error(
      `FunctionSpec declaration not found: ${relative}:${factory}`,
    );
  let definition = body
    .replace(
      new RegExp(`${spec}\\.name\\s*=\\s*name;`),
      `${spec}.name = ${JSON.stringify(name)};`,
    )
    .replace(
      new RegExp(`${spec}\\.aliases\\s*=\\s*\\{alias\\}`),
      `${spec}.aliases = {${JSON.stringify(alias)}}`,
    );
  const node = specNode(
    tokenize(definition),
    spec,
    definition.length,
    relative,
    0,
    "",
  )[0]?.[1];
  if (!node)
    throw new Error(
      `FunctionSpec could not be extracted: ${relative}:${factory}`,
    );
  // The optional parameter comes from the factory's actual ParameterSpec, not
  // a second list of method names or a guessed legacy signature.
  if (extra) {
    if (
      !/ParameterSpec\s+parameter\(extraName,\s*\{ValueType::STRING\}\)/.test(
        body,
      ) ||
      !/parameter\.optional\(/.test(body)
    )
      throw new Error(`Unsupported factory extension: ${relative}:${factory}`);
    node.parameters.push({
      name: extra.name,
      aliases: [extra.alias],
      type: "string",
      optional: true,
    });
    node.maxArgs = node.parameters.length;
  }
  return {
    ...node,
    source: source(relative, text, offset),
    signatureKnown: true,
  };
}

function extractWhatsAppHelpers(root, client) {
  const linkFile = "std/whatsapp/whatsapp_link.cpp",
    linkText = read(linkFile);
  extractModule(linkFile, { module: root });
  for (const call of linkText.matchAll(/linkSpec\("([^"]+)",\s*"([^"]+)"\)/g)) {
    const node = factoryContract(
      linkFile,
      "linkSpec",
      call[1],
      call[2],
      null,
      call.index,
    );
    for (const name of [call[1], call[2]]) root.children[name] = { ...node };
  }
  const message = client.children.message;
  if (!message) throw new Error("WhatsApp message namespace missing");
  const mediaFile = "std/whatsapp/whatsapp_media.cpp",
    mediaText = read(mediaFile);
  extractModule(mediaFile, { client, messages: message });
  const table = mediaText.match(
    /const\s+Registration\s+registrations\[\]\s*=\s*\{([\s\S]*?)\n\s*\};/,
  )?.[1];
  if (!table) throw new Error("WhatsApp media registrations missing");
  const optionalNames = mediaText.match(
    /document\s*\?\s*"([^"]+)"\s*:\s*"([^"]+)"\s*,\s*document\s*\?\s*"([^"]+)"\s*:\s*"([^"]+)"/,
  );
  if (!optionalNames)
    throw new Error("WhatsApp media optional argument contract missing");
  for (const row of table.matchAll(
    /\{"([^"]+)",\s*"([^"]+)",\s*"([^"]+)",\s*(true|false)\}/g,
  )) {
    const document = row[3] === "document";
    const extra =
      row[4] === "true"
        ? {
            name: optionalNames[document ? 1 : 2],
            alias: optionalNames[document ? 3 : 4],
          }
        : null;
    const offset = mediaText.indexOf(table) + row.index;
    const node = factoryContract(
      mediaFile,
      "mediaMessageSpec",
      row[1],
      row[2],
      extra,
      offset,
    );
    for (const name of [row[1], row[2]]) message.children[name] = { ...node };
  }
}

function extractTypes(relative, types) {
  const text = read(relative);
  const stream = tokenize(text);
  const ts = stream.tokens;
  let enclosingClass;
  for (let i = 0; i < ts.length; i++) {
    if (ts[i].value === "class" && ts[i + 1]) enclosingClass = ts[i + 1].value;
    if (
      !["possuiMetodo", "possuiPropriedade"].includes(ts[i].value) ||
      ts[i + 1]?.value !== "("
    )
      continue;
    const owner = ts[i - 1]?.value === "::" ? ts[i - 2]?.value : enclosingClass;
    const close = stream.pairs.get(i + 1);
    if (!owner || close === undefined || ts[close + 1]?.value === ";") continue;
    const body = bodyAfter(stream, close + 1);
    const names = [...body.matchAll(/\b(?:nome|name)\s*==\s*"([^"]+)"/g)].map(
      (m) => m[1],
    );
    for (const list of body.matchAll(
      /(?:unordered_set|vector)\s*<\s*std::string\s*>\s+\w+\s*(?:=\s*)?\{([^}]+)\}/g,
    ))
      names.push(...strings(list[1]));
    if (!names.length) continue;
    const type = (types[owner] ||= {
      kind: "type",
      children: {},
      documentation: `Objeto público ${owner} do runtime JLScript.`,
    });
    for (const name of names)
      type.children[name] = {
        ...publicNode(
          ts[i].value === "possuiMetodo" ? "method" : "property",
          relative,
          text,
          ts[i].start,
        ),
        ...(ts[i].value === "possuiMetodo" ? { signatureKnown: false } : {}),
      };
  }
  const helpers = collectHelpers(stream);
  for (let i = 0; i < ts.length; i++) {
    if (ts[i].value === "class" && ts[i + 1]) enclosingClass = ts[i + 1].value;
    if (
      !["executarMetodo", "executarMetodoNomeado", "obterPropriedade"].includes(
        ts[i].value,
      ) ||
      ts[i + 1]?.value !== "("
    )
      continue;
    const owner = ts[i - 1]?.value === "::" ? ts[i - 2]?.value : enclosingClass;
    const close = stream.pairs.get(i + 1);
    if (
      !owner ||
      !types[owner] ||
      close === undefined ||
      ts[close + 1]?.value === ";"
    )
      continue;
    let open = close + 1;
    while (open < ts.length && ts[open].value !== "{") open++;
    const end = stream.pairs.get(open);
    if (end === undefined) continue;
    const functionBody = slice(stream, open + 1, end);
    if (ts[i].value === "executarMetodoNomeado") {
      for (const call of functionBody.matchAll(
        /\b(\w+)\(\s*(?:nome|name|method)\s*\)\.bind\(/g,
      )) {
        const body = helpers.get(call[1]);
        if (!body) continue;
        for (const [name, signature] of nativeFactorySpecs(
          body,
          relative,
          text,
        ))
          if (types[owner].children[name])
            Object.assign(types[owner].children[name], signature);
      }
    }
    const firstMethodBranch = functionBody.search(
      /if\s*\([^)]*\b(?:nome|name|method)\s*==/,
    );
    const commonSignature = legacySignature(
      firstMethodBranch < 0 ? "" : functionBody.slice(0, firstMethodBranch),
    );
    if (commonSignature.parameters && ts[i].value !== "obterPropriedade")
      for (const node of Object.values(types[owner].children))
        if (node.kind === "method")
          Object.assign(node, commonSignature, { signatureKnown: true });
    for (let j = open + 1; j < end; j++) {
      if (ts[j].value !== "if" || ts[j + 1]?.value !== "(") continue;
      const conditionEnd = stream.pairs.get(j + 1);
      if (conditionEnd === undefined) continue;
      const condition = slice(stream, j + 2, conditionEnd);
      const names = [
        ...condition.matchAll(/\b(?:nome|name|method)\s*==\s*"([^"]+)"/g),
      ].map((m) => m[1]);
      if (!names.length) continue;
      let branch;
      if (ts[conditionEnd + 1]?.value === "{")
        branch = bodyAfter(stream, conditionEnd + 1);
      else {
        let k = conditionEnd + 1;
        while (k < end && ts[k].value !== ";") {
          if (["(", "[", "{"].includes(ts[k].value) && stream.pairs.has(k))
            k = stream.pairs.get(k);
          k++;
        }
        branch = slice(stream, conditionEnd + 1, k);
      }
      let signature = helperSignature(branch, helpers);
      if (!signature.parameters) {
        const helper = branch.match(
          /return\s+(\w+)\((?:a|args|arguments|argumentos)(?:\s*,|\))/,
        )?.[1];
        if (helper && helpers.has(helper))
          signature = legacySignature(helpers.get(helper));
      }
      const zero =
        /(?:args|arguments|argumentos|a)\.empty\(\)/.test(condition) ||
        /(?:args|arguments|argumentos|a)\.size\(\)\s*==\s*0/.test(condition);
      if (zero)
        signature = {
          parameters: [],
          minArgs: 0,
          maxArgs: 0,
          signatureKnown: true,
        };
      let returnType = inferReturn(branch, helpers);
      if (/return\s+Value::fromNative\(shared_from_this\(\)\)/.test(branch))
        returnType = owner;
      for (const name of names)
        if (types[owner].children[name])
          Object.assign(
            types[owner].children[name],
            ts[i].value === "obterPropriedade"
              ? returnType
                ? { valueType: returnType }
                : {}
              : signature.parameters
                ? { ...signature, signatureKnown: true }
                : {},
            returnType ? { returnType } : {},
          );
    }
  }
}

function generate() {
  warnings.length = 0;
  const metadata = {
    version: 1,
    imports: [],
    roots: {},
    builtins: {},
    keywords: {},
    types: {},
    globals: [],
    provenance: {
      algorithm: "public-cpp-registrations-v1",
      sourceHash: "",
      files: [],
      warnings,
    },
  };
  const official = read("runtime/modules/official_modules.cpp");
  const registrations = [
    ...official.matchAll(/\{\s*"([^"]+)"\s*,\s*(\w+)::criar\s*\}/g),
  ].map((m) => ({
    name: m[1],
    className: m[2],
    aliases: [],
    importable: true,
  }));
  const registrationStream = tokenize(official);
  for (let i = 0; i < registrationStream.tokens.length - 1; i++) {
    if (
      registrationStream.tokens[i].value !== "registrar" ||
      registrationStream.tokens[i + 1].value !== "("
    )
      continue;
    const values = args(registrationStream, i + 1);
    const className = values[2]?.match(/(\w+)::criar/)?.[1];
    if (className)
      registrations.push({
        name: strings(values[0])[0],
        className,
        aliases: strings(values[1]),
        importable: values[3]?.trim() !== "false",
      });
  }
  const includeMap = new Map(
    [
      ...official.matchAll(
        /#include\s+"(?:\.\.\/)*(std\/[^\"]+)_module\.hpp"/g,
      ),
    ].map((m) => [
      path.basename(m[1]).replace(/_/g, "").toLowerCase(),
      `${m[1]}_module.cpp`,
    ]),
  );
  for (const reg of registrations) {
    const key = reg.className.replace(/Module$/, "").toLowerCase();
    const relative = includeMap.get(key);
    if (!relative)
      throw new Error(`No source interface for ${reg.name} (${reg.className})`);
    const extracted = extractModule(relative);
    Object.assign(metadata.types, extracted.objectTypes);
    metadata.roots[reg.name] = extracted.root;
    for (const alias of reg.aliases)
      metadata.roots[alias] = { ...extracted.root, aliasOf: reg.name };
    if (reg.importable) metadata.imports.push(reg.name, ...reg.aliases);
    if (reg.name === "whatsapp") {
      const client = [...extracted.modules.values()].find(
        (node) => node.runtimeName === "whatsapp.client",
      );
      if (client) {
        extractWhatsAppHelpers(extracted.root, client);
        metadata.types.WhatsAppClient = { ...client, kind: "type" };
        for (const name of [
          "criar",
          "create",
          "configurar",
          "configure",
          "conectar",
          "connect",
          "adicionar",
          "add",
          "selecionar",
          "select",
          "atual",
          "current",
        ])
          extracted.root.children[name].returnType = "WhatsAppClient";
      }
    }
  }
  const walk = (dir) =>
    fs
      .readdirSync(path.join(sourceRoot, dir), { withFileTypes: true })
      .flatMap((entry) =>
        entry.isDirectory()
          ? walk(`${dir}/${entry.name}`)
          : /\.(?:cpp|hpp)$/.test(entry.name)
            ? [`${dir}/${entry.name}`]
            : [],
      );
  for (const relative of [
    ...walk("std"),
    ...walk("network/http/server"),
    ...walk("runtime/time"),
    "runtime/core/byte_buffer.cpp",
  ])
    if (/possuiMetodo|possuiPropriedade/.test(read(relative)))
      extractTypes(relative, metadata.types);
  const keywordSource = read("frontend/lexer/keywords.cpp");
  for (const m of keywordSource.matchAll(
    /\{\s*"([^"]+)"\s*,\s*TokenType::(\w+)\s*\}/g,
  ))
    metadata.keywords[m[1]] = {
      kind: "keyword",
      token: m[2],
      source: source("frontend/lexer/keywords.cpp", keywordSource, m.index),
    };
  const builtinSource = read("runtime/core/builtin.cpp");
  const builtinStream = tokenize(builtinSource);
  const builtinHelpers = collectHelpers(builtinStream);
  for (const m of builtinSource.matchAll(/funcoes\["([^"]+)"\]\s*=/g)) {
    const rest = builtinSource.slice(m.index + m[0].length);
    const expression = rest.trim().startsWith("[")
      ? bodyAfter(
          builtinStream,
          builtinStream.tokens.findIndex(
            (t) => t.start >= m.index + m[0].length,
          ),
        )
      : rest.match(/^\s*(\w+)/)?.[1] || "";
    const body = resolveLambda(builtinStream, expression, m.index);
    metadata.builtins[m[1]] = {
      ...publicNode(
        "function",
        "runtime/core/builtin.cpp",
        builtinSource,
        m.index,
      ),
      ...legacySignature(body),
      ...(inferReturn(body, builtinHelpers)
        ? { returnType: inferReturn(body, builtinHelpers) }
        : {}),
    };
  }
  enrich(metadata);
  for (const relative of implementationFiles("runtime/interpreter")) {
    const interpreter = read(relative);
    for (const m of interpreter.matchAll(
      /(?:globalScope|global)\.definir\("([^"]+)"\s*,\s*Value::fromModule/g,
    ))
      if (metadata.roots[m[1]]) metadata.globals.push(m[1]);
  }
  metadata.globals = [...new Set(metadata.globals)];
  metadata.imports.sort();
  metadata.provenance.files = [...files.keys()].sort();
  const hash = crypto.createHash("sha256");
  for (const file of metadata.provenance.files)
    hash.update(file).update("\0").update(files.get(file));
  metadata.provenance.sourceHash = hash.digest("hex");
  return metadata;
}

// Interface refinements below are checked against their source expressions.
// They connect interfaces across C++ helper boundaries; no invented members.
function enrich(metadata) {
  const setReturn = (module, names, type, evidence) => {
    if (evidence && !read(evidence.file).includes(evidence.expression))
      throw new Error(
        `Interface evidence changed: ${evidence.file}: ${evidence.expression}`,
      );
    for (const name of names)
      if (metadata.roots[module]?.children[name])
        metadata.roots[module].children[name].returnType = type;
  };
  setReturn(
    "database",
    ["sqlite", "connect", "conectar"],
    "DatabaseConnection",
  );
  setReturn(
    "api",
    ["servidor", "criarApi", "criarServidor", "criar", "create", "server"],
    "HttpServer",
    {
      file: "network/http/server/api_functions.cpp",
      expression: "std::make_shared<HttpServer>",
    },
  );
  setReturn("connector", ["usb", "ip", "adb", "bluetooth"], "Connection", {
    file: "std/connector/connector_module.cpp",
    expression: "std::shared_ptr<Connection>",
  });
  setReturn("mobile", ["conectar", "connect"], "AndroidDevice");
  setReturn(
    "style",
    [
      "criar",
      "create",
      "juntar",
      "merge",
      "tema",
      "theme",
      "class",
      "classe",
      "type",
      "tipo",
      "id",
    ],
    "StyleObject",
    {
      file: "std/style/style_module.cpp",
      expression: "std::make_shared<StyleObject>",
    },
  );
  const resultSource = read("network/http/server/api_functions.cpp");
  const httpResponse = (metadata.types.HttpResponse = {
    kind: "type",
    children: {},
    documentation: "Resultado de uma requisição HTTP real.",
  });
  for (const m of resultSource.matchAll(
    /resultado->definir\("([^"]+)"\s*,\s*([^;]+);/g,
  ))
    httpResponse.children[m[1]] = {
      ...publicNode(
        "property",
        "network/http/server/api_functions.cpp",
        resultSource,
        m.index,
      ),
      valueType: /binary/.test(m[2])
        ? "ByteBuffer"
        : inferReturn(`return ${m[2]}`) || "object",
    };
  setReturn(
    "api",
    [
      "api",
      "consultar",
      "obter",
      "requisitar",
      "enviar",
      "enviarJson",
      "atualizar",
      "modificar",
      "remover",
    ],
    "HttpResponse",
  );
  metadata.builtins.api.returnType = "HttpResponse";
  metadata.builtins.requisitar.returnType = "HttpResponse";
  metadata.builtins.criarApi.returnType = "HttpServer";
  for (const relative of implementationFiles("runtime/interpreter")) {
    const interpreter = read(relative);
    const stream = tokenize(interpreter);
    for (const [runtimeName, className] of [
      ["api", "HttpServer"],
      ["request", "RequestObject"],
      ["response", "ResponseObject"],
      ["timer", "TimerHandle"],
    ]) {
      const marker = interpreter.indexOf(
        `objeto.nativo->tipo() == "${runtimeName}"`,
      );
      if (marker < 0) continue;
      const index = stream.tokens.findIndex((t) => t.start >= marker);
      let bodyOpen = index;
      while (
        bodyOpen < stream.tokens.length &&
        stream.tokens[bodyOpen].value !== "{"
      )
        bodyOpen++;
      const bodyStart = stream.tokens[bodyOpen + 1]?.start ?? marker;
      const body = bodyAfter(stream, index);
      const type = (metadata.types[className] ||= {
        kind: "type",
        children: {},
        documentation: `Objeto público ${className}.`,
      });
      for (const m of body.matchAll(/node->metodo\s*==\s*"([^"]+)"/g))
        type.children[m[1]] ||= {
          ...publicNode("method", relative, interpreter, bodyStart + m.index),
          signatureKnown: false,
        };
      const bodyStream = tokenize(body);
      for (let j = 0; j < bodyStream.tokens.length - 1; j++) {
        if (
          bodyStream.tokens[j].value !== "if" ||
          bodyStream.tokens[j + 1]?.value !== "("
        )
          continue;
        const end = bodyStream.pairs.get(j + 1);
        if (end === undefined) continue;
        const condition = slice(bodyStream, j + 2, end);
        const names = [
          ...condition.matchAll(/node->metodo\s*==\s*"([^"]+)"/g),
        ].map((m) => m[1]);
        const exact = condition.match(
          /node->argumentos\.size\(\)\s*==\s*(\d+)/,
        )?.[1];
        const count = /node->argumentos\.empty\(\)/.test(condition)
          ? 0
          : exact === undefined
            ? undefined
            : +exact;
        if (count === undefined) continue;
        for (const name of names) {
          const node = type.children[name];
          const min =
            node.minArgs === undefined ? count : Math.min(node.minArgs, count);
          const max =
            node.maxArgs === undefined ? count : Math.max(node.maxArgs, count);
          Object.assign(node, {
            parameters: Array.from({ length: max }, (_, k) => ({
              name: `arg${k + 1}`,
              optional: k >= min,
              inferredName: true,
            })),
            minArgs: min,
            maxArgs: max,
            signatureKnown: true,
          });
        }
      }
    }
  }
  const server = metadata.types.HttpServer;
  for (const name of [
    "get",
    "pegar",
    "post",
    "postar",
    "put",
    "atualizar",
    "patch",
    "modificar",
    "delete",
    "remover",
    "head",
    "options",
    "opcoes",
  ])
    if (server?.children[name])
      Object.assign(server.children[name], {
        parameters: [
          { name: "caminho", optional: false, type: "string" },
          {
            name: "callback",
            optional: false,
            type: "function",
            callbackParameters: ["RequestObject", "ResponseObject"],
          },
        ],
        minArgs: 2,
        variadic: true,
        returnType: "null",
        documentation:
          "Registra rota HTTP; callback recebe requisição e resposta. Aceita middlewares antes do callback final.",
      });
  for (const name of ["iniciar", "listen", "parar", "stop"])
    if (server?.children[name])
      Object.assign(server.children[name], {
        parameters: [],
        minArgs: 0,
        maxArgs: 0,
        returnType: "null",
        signatureKnown: true,
      });
  for (const name of ["usar", "use"])
    if (server?.children[name])
      Object.assign(server.children[name], {
        parameters: [
          {
            name: "callback",
            type: "function",
            optional: false,
            callbackParameters: ["RequestObject", "ResponseObject", "function"],
          },
        ],
        minArgs: 1,
        maxArgs: 1,
      });
  if (server?.children.cors)
    Object.assign(server.children.cors, {
      parameters: [{ name: "config", type: "object", optional: false }],
      minArgs: 1,
      maxArgs: 1,
    });
  const sqlite = metadata.types.DatabaseConnection;
  for (const name of [
    "executar",
    "execute",
    "buscar",
    "query",
    "buscarUm",
    "queryOne",
  ])
    if (sqlite?.children[name])
      Object.assign(sqlite.children[name], {
        parameters: [
          { name: "sql", type: "string", optional: false },
          { name: "parametros", type: "list", optional: true },
        ],
        minArgs: 1,
        maxArgs: 2,
        returnType: /buscarUm|queryOne/.test(name)
          ? "object|null"
          : /buscar|query/.test(name)
            ? "list"
            : "number",
      });
  for (const [name, node] of Object.entries(sqlite?.children || {}))
    if (!node.parameters?.length && !/executar|execute|buscar|query/.test(name))
      Object.assign(node, {
        parameters: [],
        minArgs: 0,
        maxArgs: 0,
        signatureKnown: true,
      });
  if (metadata.roots.style?.call)
    metadata.roots.style.call.returnType = "StyleObject";
  const contract = (nodes, names, parameters, extra = {}) => {
    for (const name of names)
      if (nodes?.[name])
        Object.assign(nodes[name], {
          parameters,
          minArgs: parameters.filter((p) => !p.optional).length,
          signatureKnown: true,
          ...extra,
        });
  };
  const optionalPrompt = [{ name: "prompt", type: "string", optional: true }];
  contract(
    metadata.builtins,
    ["chat", "ler", "pausar", "confirmar", "confirm", "senha", "carregando"],
    optionalPrompt,
  );
  contract(
    metadata.builtins,
    ["str", "bool", "int", "float"],
    [{ name: "valor", optional: true }],
  );
  contract(
    metadata.builtins,
    ["mostrar", "show"],
    [{ name: "valores", optional: true }],
    { variadic: true },
  );
  contract(metadata.builtins, ["limpar"], []);
  contract(
    metadata.builtins,
    ["criarApi"],
    [{ name: "porta", type: "number", optional: true }],
  );
  contract(
    metadata.builtins,
    ["requisitar"],
    [
      { name: "metodo", type: "string", optional: false },
      { name: "url", type: "string", optional: false },
      { name: "corpo", optional: true },
      { name: "cabecalhos", type: "object", optional: true },
    ],
  );
  contract(
    metadata.builtins,
    ["esperar", "wait"],
    [{ name: "duracao", type: "duration|number", optional: false }],
    { maxArgs: 1 },
  );
  for (const name of [
    "chat",
    "ler",
    "pausar",
    "confirmar",
    "confirm",
    "senha",
    "carregando",
    "str",
    "bool",
    "int",
    "float",
    "mostrar",
    "show",
    "limpar",
    "criarApi",
    "requisitar",
  ])
    delete metadata.builtins[name].maxArgs;
  contract(
    metadata.roots.connector.children,
    ["ip"],
    [
      { name: "address", type: "string", optional: false },
      { name: "port", type: "number", optional: false },
      { name: "timeout", type: "duration", optional: true },
    ],
    { minArgs: 2, maxArgs: 3, acceptsNamed: true },
  );
  contract(
    metadata.roots.connector.children,
    ["adb"],
    [
      { name: "address", type: "string", optional: false },
      { name: "port", type: "number", optional: true },
      { name: "timeout", type: "duration", optional: true },
    ],
    {
      minArgs: 1,
      maxArgs: 3,
      acceptsNamed: true,
      documentation:
        "Conecta ADB usando endereço + porta, ou endereço IP:porta. timeout pode ser informado por nome.",
    },
  );
  contract(
    metadata.types.ByteBuffer?.children,
    ["toString", "paraTexto"],
    [
      {
        name: "encoding",
        aliases: ["codificacao"],
        type: "string",
        optional: false,
      },
    ],
    { maxArgs: 1, acceptsNamed: true, returnType: "string" },
  );
  contract(
    metadata.types.ByteBuffer?.children,
    ["toHex", "paraHex", "toBase64", "paraBase64"],
    [],
    { maxArgs: 0, returnType: "string" },
  );
  for (const node of Object.values(metadata.types.ByteBuffer?.children || {}))
    if (node.kind === "property")
      Object.assign(node, { valueType: "number", returnType: "number" });
  // Freeze public maps at runtime, not here, so deterministic JSON stays simple.
}

if (require.main === module) {
  const text = JSON.stringify(generate(), null, 2) + "\n";
  if (process.argv.includes("--check")) {
    if (!fs.existsSync(output) || fs.readFileSync(output, "utf8") !== text) {
      console.error(
        "Public library metadata is stale. Run npm run metadata:generate.",
      );
      process.exitCode = 1;
    } else console.log("Public JLScript library metadata is current.");
  } else {
    fs.mkdirSync(path.dirname(output), { recursive: true });
    fs.writeFileSync(output, text);
    const metadata = JSON.parse(text);
    console.log(
      `Public metadata: ${metadata.imports.length} imports, ${Object.keys(metadata.types).length} object types, ${Object.keys(metadata.builtins).length} builtins.`,
    );
    for (const warning of warnings) console.warn(warning);
  }
}
module.exports = { generate, tokenize, args, extractModule };
