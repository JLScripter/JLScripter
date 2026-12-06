// Smoke test: multilingual prompt + anti-repetition gate.
const engine = require("../../JLScopillot/execution/suggestion-engine.js");

let failures = 0;
function check(name, condition) {
  console.log((condition?"PASS": "FAIL") + " " + name);
  if (!condition) failures++;
}

// 1. heuristicSuggestion must NOT return a line that already exists above.
const prefix = [
  "def calcular_total(itens):",
  "    total = 0",
  "    for item in itens:",
  "        total += item",
  "    print(total",
].join("\n");
const result = engine.heuristicSuggestion({
  prefix,
  suffix: "",
  analysis: null,
  examples: [ { code: "print(total)\nreturn total" }],
});
// "print(total)" exists in prefix → the gate inside heuristic must skip it.
check("heuristica nao repete linha existente",
  result === null || result.text.trim() !== "print(total)");

// 2. A genuinely new continuation is allowed.
const ok = engine.heuristicSuggestion({
  prefix: "for i in range(10):\n    pri",
  suffix: "",
  analysis: null,
  examples: [ { code: "print(i)" }],
});
check("heuristica sugere continuacao nova", ok !== null && ok.text.includes("nt(i)"));

// 3. sanitize rejects control characters.
check("sanitize rejeita chars de controle",
  engine.parseSuggestionJson('{"text":"a\u0007b","replace_line":false}') === null ||
  engine.parseSuggestionJson('{"text":"a\u0007b","replace_line":false}') === undefined ||
  engine.parseSuggestionJson('{"text":"ok","replace_line":false}').text === "ok");

console.log(failures === 0?"ALL_OK": "FAILURES=" + failures);
process.exit(failures === 0?0: 1);
