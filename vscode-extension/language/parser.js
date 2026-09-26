const cache = new Map();

function stripCommentsAndStrings(text) {
  return text
    .replace(/\/\*[\s\S]*?\*\//g, "")
    .replace(/\/\/.*$/gm, "")
    .replace(/(["'`])(?:\\.|(?!\1)[^\\])*\1/g, "");
}

function lineScope(source, offset) {
  const text = stripCommentsAndStrings(source.slice(0, offset));
  const stack = [];
  const opener =
    /(?:\b(?:func|se|if|senao|else|enquanto|while|para|for|escolha|switch)\b[^{}]*)?\{|}/g;
  let match;
  while ((match = opener.exec(text))) {
    if (match[0] === "}") stack.pop();
    else stack.push(match.index);
  }
  return stack.length;
}

function visibleBefore(symbol, offset, depth) {
  return symbol.offset <= offset && symbol.depth <= depth;
}

function analyzeText(text) {
  const code = stripCommentsAndStrings(text);
  const symbols = {
    variables: [],
    functions: [],
    objects: new Map(),
    imports: [],
    aliases: new Map(),
  };
  const seen = new Set();
  const depthAt = (index) => lineScope(text, index);
  const add = (group, value) => {
    const key = `${group}:${value.name}`;
    if (!seen.has(key)) {
      seen.add(key);
      symbols[group].push(value);
    }
  };

  for (const match of code.matchAll(/\b(?:va|let|ins)\s+([A-Za-z_]\w*)/g))
    add("variables", {
      name: match[1],
      constant: /^ins\b/.test(match[0]),
      offset: match.index,
      depth: depthAt(match.index),
    });
  for (const match of code.matchAll(
    /\b(?:func\s+)?([A-Za-z_]\w*)\s*\(([^)]*)\)\s*\{/g,
  )) {
    if (["func", "se", "if", "para", "for", "enquanto", "while", "switch", "escolha"].includes(match[1]))
      continue;
    add("functions", {
      name: match[1],
      parameters: match[2]
        .split(",")
        .map((item) => item.trim())
        .filter(Boolean),
      offset: match.index,
      depth: depthAt(match.index),
    });
  }
  for (const match of code.matchAll(/\b([A-Za-z_]\w*)\s*\{([\s\S]*?)\}/g)) {
    const name = match[1];
    if (
      [
        "func",
        "se",
        "if",
        "senao",
        "else",
        "enquanto",
        "while",
        "para",
        "for",
        "import",
      ].includes(name)
    )
      continue;
    const properties = [...match[2].matchAll(/\b([A-Za-z_]\w*)\s*:/g)].map(
      (item) => item[1],
    );
    if (properties.length) symbols.objects.set(name, [...new Set(properties)]);
  }
  for (const match of code.matchAll(/#([A-Za-z_]\w*)/g))
    symbols.imports.push(match[1]);
  for (const match of code.matchAll(/#([A-Za-z_]\w*)\s+como\s+([A-Za-z_]\w*)/g))
    symbols.aliases.set(match[2], match[1]);
  return symbols;
}

function analyze(document) {
  const cached = cache.get(document.uri.toString());
  if (cached && cached.version === document.version) return cached.symbols;
  const symbols = analyzeText(document.getText());
  cache.set(document.uri.toString(), { version: document.version, symbols });
  return symbols;
}

function clear(document) {
  cache.delete(document.uri.toString());
}
function visibleSymbols(document, position) {
  const offset = document.offsetAt(position);
  const depth = lineScope(document.getText(), offset);
  return analyze(document).variables.filter((symbol) =>
    visibleBefore(symbol, offset, depth),
  );
}

module.exports = { analyze, analyzeText, clear, visibleSymbols };
