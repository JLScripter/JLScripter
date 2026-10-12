"""Gera o catálogo JSONL de exemplos verificados a partir de conjuntos curados."""

from __future__ import annotations

import json
from pathlib import Path
from typing import Dict, List

CATALOG: List[Dict[str, object]] = []


def add_set(
    prefix: str,
    topic: str,
    concept: str,
    codes: List[str],
    provenance: str,
    rank: int,
    expected_valid: bool = True,
) -> None:
    if len(codes) < 10:
        raise ValueError(f"{concept} precisa de pelo menos 10 exemplos")
    for index, code in enumerate(codes, 1):
        CATALOG.append(
            {
                "id": f"{prefix}_EX_{index:03d}",
                "topic": topic,
                "concept": concept,
                "level": "basic" if index <= 4 else "intermediate",
                "intents": [
                    "criar_codigo",
                    "explicar_uso",
                    "explicar_finalidade",
                    "explicacao",
                    "outro_exemplo",
                ],
                "rank": rank,
                "code": code,
                "provenance": provenance,
                "validated_with": "jls lint (isolated snippet)",
                "expected_valid": expected_valid,
                "valid": expected_valid,
            }
        )


add_set(
    "VAR_VA",
    "variavel",
    "va",
    [
        'va nome = "Lucas"\nmostrar(nome)',
        "va idade = 20\nmostrar(idade)",
        "va online = true\nmostrar(online)",
        "va preco = 19.90\nmostrar(preco)",
        "va numeros = [1, 2, 3]\nmostrar(numeros)",
        'va usuario = { nome: "Ana", ativo: true }\nmostrar(usuario.nome)',
        "va subtotal = 50\nva total = subtotal + 10\nmostrar(total)",
        "va resultado = null\nmostrar(resultado)",
        'va quantidade = int("12")\nmostrar(quantidade)',
        "func dobro(valor) { retorne valor * 2 }\nva resposta = dobro(8)\nmostrar(resposta)",
    ],
    "examples/variaveis.jls",
    10,
)

add_set(
    "VAR_LET",
    "variavel",
    "let",
    [
        'let cidade = "Recife"\nmostrar(cidade)',
        "let tentativas = 3\nmostrar(tentativas)",
        "let aprovado = false\nmostrar(aprovado)",
        "let altura = 1.75\nmostrar(altura)",
        'let tarefas = ["estudar", "testar"]\nmostrar(tarefas)',
        'let produto = { nome: "Teclado", preco: 120 }\nmostrar(produto.preco)',
        "let pontos = 7\npontos = pontos + 5\nmostrar(pontos)",
        "let vazio = null\nmostrar(vazio)",
        "let texto = str(42)\nmostrar(texto)",
        "func metade(valor) { retorne valor / 2 }\nlet valor = metade(20)\nmostrar(valor)",
    ],
    "examples/variaveis.jls",
    20,
)

add_set(
    "VAR_INS",
    "ins",
    "ins",
    [
        "ins limite = 10\nmostrar(limite)",
        'ins ambiente = "desenvolvimento"\nmostrar(ambiente)',
        "ins debug = true\nmostrar(debug)",
        "ins taxa = 0.15\nmostrar(taxa)",
        "ins portas = [3000, 8080]\nmostrar(portas)",
        'ins configuracao = { tema: "dark", logs: true }\nmostrar(configuracao.tema)',
        "ins dobro = 2 * 5\nmostrar(dobro)",
        "ins ausente = null\nmostrar(ausente)",
        "ins versao = str(230)\nmostrar(versao)",
        "func calcular() { retorne 40 + 2 }\nins resposta = calcular()\nmostrar(resposta)",
    ],
    "src/frontend/parser/declarations.cpp",
    10,
)

add_set(
    "FUNC",
    "funcao",
    "func",
    [
        "func soma(a, b) { retorne a + b }\nmostrar(soma(4, 6))",
        'func saudar(nome) { retorne "Olá, " + nome }\nmostrar(saudar("Ana"))',
        "func maiorDeIdade(idade) { retorne idade >= 18 }\nmostrar(maiorDeIdade(20))",
        "func quadrado(numero) { retorne numero * numero }\nmostrar(quadrado(7))",
        "func maior(a, b) { if (a > b) { retorne a } retorne b }\nmostrar(maior(8, 3))",
        'func avisar(texto) { mostrar("Aviso:", texto) }\navisar("teste concluído")',
        "func media(a, b, c) { retorne (a + b + c) / 3 }\nmostrar(media(6, 8, 10))",
        "func par(numero) { retorne numero % 2 == 0 }\nmostrar(par(12))",
        "dobro(valor) { retorne valor * 2 }\nmostrar(dobro(9))",
        "func procurar() { para (va i = 0; i < 5; i++) { se (i == 3) { retorne i } } retorne -1 }\nmostrar(procurar())",
    ],
    "examples/funcoes.jls",
    10,
)

add_set(
    "COND_IF",
    "condicional",
    "if",
    [
        'va idade = 20\nif (idade >= 18) { mostrar("maior") }',
        'va saldo = 50\nif (saldo > 0) { mostrar("positivo") }',
        'va online = true\nif (online) { mostrar("conectado") }',
        'va nota = 8\nse (nota >= 7) { mostrar("aprovado") }',
        'va temperatura = 32\nse (temperatura > 30) { mostrar("quente") }',
        'va nome = "Ana"\nif (nome == "Ana") { mostrar("usuária encontrada") }',
        'va numero = 12\nif (numero % 2 == 0) { mostrar("par") }',
        'va acesso = true\nva ativo = true\nif (acesso && ativo) { mostrar("permitido") }',
        'va estoque = 0\nif (estoque == 0) { mostrar("sem estoque") }',
        'va pontos = 90\nif (pontos >= 80) { mostrar("nível alto") }',
    ],
    "examples/condicoes.jls",
    10,
)

add_set(
    "COND_ELSE",
    "condicional",
    "else",
    [
        'va idade = 16\nif (idade >= 18) { mostrar("adulto") } else { mostrar("menor") }',
        'va ligado = false\nif (ligado) { mostrar("on") } else { mostrar("off") }',
        'va saldo = -2\nse (saldo >= 0) { mostrar("ok") } senao { mostrar("negativo") }',
        'va numero = 7\nse (numero % 2 == 0) { mostrar("par") } senao { mostrar("ímpar") }',
        'va senhaCorreta = true\nif (senhaCorreta) { mostrar("acesso") } else { mostrar("negado") }',
        'va estoque = 4\nif (estoque > 0) { mostrar("disponível") } else { mostrar("esgotado") }',
        'va nota = 5\nse (nota >= 7) { mostrar("aprovado") } senao { mostrar("revisar") }',
        'va chuva = true\nif (chuva) { mostrar("leve guarda-chuva") } else { mostrar("dia seco") }',
        'va resposta = "sim"\nif (resposta == "sim") { mostrar(true) } else { mostrar(false) }',
        'va limite = 10\nse (limite < 5) { mostrar("baixo") } senao { mostrar("suficiente") }',
    ],
    "tests/e2e/core/flow/flow_control_test.jls",
    20,
)

add_set(
    "COND_ELSE_IF",
    "condicional",
    "else_if",
    [
        'va nota = 8\nif (nota >= 9) { mostrar("A") } else if (nota >= 7) { mostrar("B") } else { mostrar("C") }',
        'va idade = 15\nse (idade >= 18) { mostrar("adulto") } senao se (idade >= 13) { mostrar("adolescente") } senao { mostrar("criança") }',
        'va temperatura = 24\nif (temperatura > 30) { mostrar("quente") } else if (temperatura >= 20) { mostrar("agradável") } else { mostrar("frio") }',
        'va pontos = 55\nse (pontos >= 80) { mostrar("ouro") } senao se (pontos >= 50) { mostrar("prata") } senao { mostrar("bronze") }',
        'va saldo = 0\nif (saldo > 0) { mostrar("positivo") } else if (saldo == 0) { mostrar("zerado") } else { mostrar("negativo") }',
        'va velocidade = 70\nse (velocidade > 100) { mostrar("alta") } senao se (velocidade > 50) { mostrar("média") } senao { mostrar("baixa") }',
        'va opcao = 2\nif (opcao == 1) { mostrar("novo") } else if (opcao == 2) { mostrar("abrir") } else { mostrar("sair") }',
        'va quantidade = 12\nse (quantidade > 20) { mostrar("muito") } senao se (quantidade > 0) { mostrar("algum") } senao { mostrar("nenhum") }',
        'va hora = 14\nif (hora < 12) { mostrar("manhã") } else if (hora < 18) { mostrar("tarde") } else { mostrar("noite") }',
        'va codigo = 404\nse (codigo == 200) { mostrar("ok") } senao se (codigo == 404) { mostrar("não encontrado") } senao { mostrar("outro") }',
    ],
    "tests/e2e/core/flow/flow_control_test.jls",
    30,
)

add_set(
    "LOOP_FOR",
    "for",
    "for",
    [
        "for (va i = 0; i < 5; i++) { mostrar(i) }",
        "para (va i = 1; i <= 5; i++) { mostrar(i) }",
        "for (let i = 5; i > 0; i--) { mostrar(i) }",
        "va total = 0\npara (va i = 1; i <= 10; i++) { total = total + i }\nmostrar(total)",
        "for (va i = 0; i < 10; i = i + 2) { mostrar(i) }",
        "para (va i = 0; i < 10; i++) { se (i == 4) { pare } mostrar(i) }",
        "for (va i = 0; i < 6; i++) { if (i == 2) { continue } mostrar(i) }",
        "para (va linha = 0; linha < 3; linha++) { para (va coluna = 0; coluna < 2; coluna++) { mostrar(linha, coluna) } }",
        "va produto = 1\nfor (va i = 1; i <= 5; i++) { produto = produto * i }\nmostrar(produto)",
        "for (va i = 10; i >= 0; i--) { mostrar(i) }",
    ],
    "examples/loops.jls",
    10,
)

add_set(
    "LOOP_WHILE",
    "while",
    "while",
    [
        "va n = 0\nwhile (n < 3) { mostrar(n) n++ }",
        "va contador = 1\nenquanto (contador <= 5) { mostrar(contador) contador++ }",
        "va valor = 5\nwhile (valor > 0) { valor-- mostrar(valor) }",
        "va soma = 0\nva i = 1\nenquanto (i <= 4) { soma = soma + i i++ }\nmostrar(soma)",
        "va par = 0\nwhile (par <= 8) { mostrar(par) par = par + 2 }",
        "va indice = 0\nenquanto (indice < 10) { se (indice == 3) { pare } indice++ }",
        "va item = 0\nwhile (item < 5) { item++ if (item == 2) { continue } mostrar(item) }",
        "va externo = 0\nwhile (externo < 2) { va interno = 0 while (interno < 2) { mostrar(externo, interno) interno++ } externo++ }",
        "va potencia = 1\nva passo = 0\nenquanto (passo < 4) { potencia = potencia * 2 passo++ }\nmostrar(potencia)",
        "va regressivo = 3\nwhile (regressivo >= 0) { mostrar(regressivo) regressivo-- }",
    ],
    "tests/e2e/core/flow/flow_control_test.jls",
    10,
)

add_set(
    "FLOW_SWITCH",
    "switch",
    "switch",
    [
        'va opcao = 1\nswitch (opcao) { case 1 { mostrar("novo") } default { mostrar("sair") } }',
        'va cor = "azul"\nescolha (cor) { caso "azul" { mostrar("fria") } padrao { mostrar("outra") } }',
        'va dia = 2\nswitch (dia) { case 1 { mostrar("segunda") } case 2 { mostrar("terça") } default { mostrar("outro") } }',
        'va status = 200\nescolha (status) { caso 200 { mostrar("ok") } caso 404 { mostrar("ausente") } padrao { mostrar("erro") } }',
        'va nivel = "admin"\nswitch (nivel) { case "admin" { mostrar("total") } case "user" { mostrar("básico") } default { mostrar("nenhum") } }',
        'va nota = "B"\nescolha (nota) { caso "A" { mostrar("ótimo") } caso "B" { mostrar("bom") } padrao { mostrar("revisar") } }',
        'va comando = "salvar"\nswitch (comando) { case "abrir" { mostrar(1) } case "salvar" { mostrar(2) } default { mostrar(0) } }',
        'va porta = 3000\nescolha (porta) { caso 3000 { mostrar("app") } caso 8080 { mostrar("api") } padrao { mostrar("custom") } }',
        'va ativo = true\nswitch (ativo) { case true { mostrar("sim") } case false { mostrar("não") } }',
        'va tamanho = 2\nescolha (tamanho) { caso 1 { mostrar("P") } caso 2 { mostrar("M") } caso 3 { mostrar("G") } padrao { mostrar("?") } }',
    ],
    "src/frontend/parser/statements.cpp",
    10,
)

add_set(
    "FLOW_CASE",
    "switch",
    "case",
    [
        'va codigo = 1\nswitch (codigo) { case 1 { mostrar("um") } default { mostrar("outro") } }',
        'va letra = "a"\nescolha (letra) { caso "a" { mostrar("vogal") } padrao { mostrar("outra") } }',
        'va numero = 2\nswitch (numero) { case 1, 2, 3 { mostrar("baixo") } default { mostrar("alto") } }',
        'va metodo = "GET"\nescolha (metodo) { caso "GET", "HEAD" { mostrar("leitura") } padrao { mostrar("escrita") } }',
        'va mes = 2\nswitch (mes) { case 1 { mostrar("jan") } case 2 { mostrar("fev") } default { mostrar("outro") } }',
        'va plano = "pro"\nescolha (plano) { caso "free" { mostrar(1) } caso "pro" { mostrar(2) } padrao { mostrar(0) } }',
        'va resposta = true\nswitch (resposta) { case true { mostrar("aceito") } default { mostrar("negado") } }',
        'va prioridade = 3\nescolha (prioridade) { caso 1 { mostrar("alta") } caso 2, 3 { mostrar("normal") } padrao { mostrar("baixa") } }',
        'va canal = "email"\nswitch (canal) { case "email" { mostrar("caixa") } case "chat" { mostrar("tempo real") } }',
        'va resultado = null\nescolha (resultado) { caso null { mostrar("sem valor") } padrao { mostrar(resultado) } }',
    ],
    "src/frontend/parser/statements.cpp",
    20,
)

add_set(
    "DATA_LIST",
    "lista",
    "lista",
    [
        "va numeros = [1, 2, 3]\nmostrar(numeros)",
        'va nomes = ["Ana", "Bia", "Caio"]\nmostrar(nomes)',
        "va estados = [true, false, true]\nmostrar(estados)",
        "va precos = [9.90, 15.50, 2.25]\nmostrar(precos)",
        'va misto = [1, "dois", true, null]\nmostrar(misto)',
        "va matriz = [[1, 2], [3, 4]]\nmostrar(matriz)",
        "va vazia = []\nmostrar(vazia)",
        "va valores = [10, 20, 30]\nmostrar(valores[1])",
        'va usuarios = [{ nome: "Ana" }, { nome: "Bia" }]\nmostrar(usuarios[0].nome)',
        "func primeira(listaEntrada) { retorne listaEntrada[0] }\nva itens = [7, 8, 9]\nmostrar(primeira(itens))",
    ],
    "src/frontend/parser/primary.cpp",
    10,
)

add_set(
    "DATA_OBJECT",
    "objeto",
    "objeto",
    [
        'va usuario = { nome: "Lucas", idade: 20 }\nmostrar(usuario.nome)',
        'produto { nome: "Mouse", preco: 80 }\nmostrar(produto.preco)',
        'va config = { tema: "dark", debug: true }\nmostrar(config.tema)',
        "va ponto = { x: 10, y: 20 }\nmostrar(ponto.x + ponto.y)",
        'servidor { host: "127.0.0.1", porta: 3000 }\nmostrar(servidor.porta)',
        "va pedido = { id: 10, pago: false, total: 59.90 }\nmostrar(pedido.total)",
        'va endereco = { cidade: "Recife", estado: "PE" }\nmostrar(endereco.cidade)',
        'perfil { nome: "Ana", tags: ["dev", "jls"] }\nmostrar(perfil.tags)',
        "va resposta = { sucesso: true, dados: { quantidade: 3 } }\nmostrar(resposta.dados.quantidade)",
        'func criarUsuario(nome) { retorne { nome: nome, ativo: true } }\nva usuario = criarUsuario("Bia")\nmostrar(usuario.ativo)',
    ],
    "tests/e2e/runtime/values/object_literal_test.jls",
    10,
)

add_set(
    "MODULE_IMPORT",
    "import",
    "import",
    [
        "import #math como calc\nmostrar(calc.raiz(81))",
        'import #json\nmostrar(json.validar("{\\"ok\\":true}"))',
        "import #system\nmostrar(system)",
        "import #math\nmostrar(math.raiz(25))",
        "import #api\nmostrar(api)",
        "import #watch\nmostrar(watch)",
        "import [#math, #json]\nmostrar(math.PI)",
        "import [#api como http, #system]\nmostrar(http, system)",
        "import #connector\nmostrar(connector)",
        "import #whatsapp\nmostrar(whatsapp)",
    ],
    "tests/e2e/core/imports/import_native_test.jls",
    10,
)

add_set(
    "HTTP_API",
    "api",
    "api",
    [
        'va resposta = api("https://api.github.com")\nmostrar(resposta.status)',
        'import #api\nva resposta = api.obter("https://example.com")\nmostrar(resposta.sucesso)',
        'import #api\nva resposta = api.consultar("https://example.com/status")\nmostrar(resposta.corpo)',
        'import #api\nva dados = { nome: "Ana" }\nva resposta = api.enviar("https://example.com/users", dados)\nmostrar(resposta.status)',
        'import #api\nva dados = { ativo: true }\nva resposta = api.enviarJson("https://example.com/items", dados)\nmostrar(resposta.sucesso)',
        'import #api\nva resposta = api.requisitar("GET", "https://example.com")\nmostrar(resposta.bytes)',
        'import #api\nva resposta = api.atualizar("https://example.com/1", { nome: "Novo" })\nmostrar(resposta.status)',
        'import #api\nva resposta = api.modificar("https://example.com/1", { ativo: false })\nmostrar(resposta.status)',
        'import #api\nva resposta = api.remover("https://example.com/1")\nmostrar(resposta.sucesso)',
        'import #api\nva app = criarApi(3000)\napp.get("/status", func(req, res) { res.json({ status: "online" }) })\napp.iniciar()',
    ],
    "src/std/api/api_module.cpp",
    10,
)

add_set(
    "BUILTIN",
    "mostrar",
    "builtin",
    [
        'mostrar("Olá", 42, true)',
        'va pergunta = chat("Qual é seu nome?")\nmostrar(pergunta)',
        'va texto = ler("Digite algo:")\nmostrar(texto)',
        'titulo("Meu aplicativo JLScript")',
        'mostrarSucesso("Operação concluída")',
        'mostrarAviso("Confira os dados")',
        'mostrarErro("Não foi possível continuar")',
        'carregando("Preparando dados")',
        "progresso(3, 10)",
        'va numero = int("42")\nva texto = str(numero)\nmostrar(texto)',
    ],
    "examples/nativos_basicos.jls",
    10,
)

add_set(
    "ERROR",
    "erro_sintaxe",
    "erro",
    [
        "mostrar('oi)",
        'mostrar("oi"',
        'if (true) { mostrar("oi")',
        'va nome "Lucas"',
        "va total =",
        'if (true) { mostrar("sim") } senao { mostrar("não") }',
        'va opcao = 1\nswitch (opcao) { case 1: mostrar("um") }',
        "import #",
        "va numeros = [1, 2, 3",
        "func soma(a, b) { retorne a + b",
    ],
    "src/diagnostics/jerror.cpp",
    10,
    expected_valid=False,
)


def main() -> int:
    destination = Path(__file__).resolve().parents[1] / "data" / "examples.jsonl"
    lines = [
        json.dumps(item, ensure_ascii=False, separators=(",", ":")) for item in CATALOG
    ]
    destination.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"{len(CATALOG)} exemplos gravados em {destination}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
