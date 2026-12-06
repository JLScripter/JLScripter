"""Typed catalog of settings with an implemented consumer (not a feature wishlist)."""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any


@dataclass(frozen=True)
class SettingDefinition:
    key: str
    category: str
    title: str
    title_en: str
    kind: str
    default: Any
    storage: str
    description: str
    description_en: str
    choices: tuple[str, ...] = ()
    global_only: bool = False
    critical: bool = False
    min_value: int | None = None
    max_value: int | None = None

    def validate(self, value: Any) -> Any:
        if self.kind == "Toggle":
            if isinstance(value, bool):
                return value
            normalized = str(value).strip().casefold()
            if normalized in {
                "1",
                "true",
                "on",
                "sim",
                "yes",
                "ligar",
                "ligado",
                "ativo",
                "ativa",
            }:
                return True
            if normalized in {
                "0",
                "false",
                "off",
                "não",
                "nao",
                "no",
                "desligar",
                "desligado",
                "inativo",
                "inativa",
            }:
                return False
            raise ValueError("Use on/off, sim/não ou true/false.")
        if self.kind in {"Select", "Permission"}:
            if not isinstance(value, str) or value not in self.choices:
                raise ValueError("Valores permitidos: " + ", ".join(self.choices))
            return value
        if self.kind == "Text":
            if (
                not isinstance(value, str)
                or not 1 <= len(value) <= 48
                or any(ord(c) < 32 or ord(c) == 127 for c in value)
            ):
                raise ValueError(
                    "Texto deve ter 1 a 48 caracteres, sem controles ou quebras de linha."
                )
            return value
        if self.kind == "Integer":
            if isinstance(value, bool):
                raise ValueError("Informe um número inteiro.")
            if isinstance(value, int):
                number = value
            elif isinstance(value, str):
                try:
                    number = int(value.strip())
                except ValueError as error:
                    raise ValueError("Informe um número inteiro.") from error
            else:
                raise ValueError("Informe um número inteiro.")
            if self.min_value is not None and number < self.min_value:
                raise ValueError(f"Valor mínimo: {self.min_value}.")
            if self.max_value is not None and number > self.max_value:
                raise ValueError(f"Valor máximo: {self.max_value}.")
            return number
        raise ValueError("Opção somente informativa.")


SETTINGS = (
SettingDefinition("write_file","permissions","Aplicar diff","Apply diff","Permission","ask","aiPermissionWrite","Exige diff e confirmação separados.","Requires diff and separate confirmation.",("deny","ask","allow"),critical=True),
SettingDefinition(
        "default_role",
        "assistant",
        "Papel padrão",
        "Default role",
        "Select",
        "chat",
        "aiDefaultRole",
        "Papel do modelo para novas conversas: chat, code ou agent.",
        "Default model role for new chats: chat, code or agent.",
        ("chat", "code", "agent"),
    ),
SettingDefinition(
        "default_language",
        "assistant",
        "Idioma do código padrão",
        "Default code language",
        "Select",
        "auto",
        "aiDefaultLanguage",
        "Linguagem assumida quando o pedido não permite inferir com confiança.",
        "Fallback language when the prompt does not provide a strong signal.",
        ("auto", "jls", "javascript", "typescript", "python", "cpp", "html", "css", "jsx"),
    ),
SettingDefinition(
        "code_block_lang",
        "assistant",
        "Linguagem do bloco de código",
        "Code block language",
        "Select",
        "auto",
        "aiCodeBlockLang",
        "Identificador usado em ```... ao colar código nas respostas.",
        "Identifier used in ```... fences for code snippets.",
        (
            "auto",
            "jls",
            "javascript",
            "typescript",
            "python",
            "cpp",
            "html",
            "css",
            "tsx",
        ),
    ),
SettingDefinition(
        "include_examples",
        "assistant",
        "Incluir exemplos",
        "Include examples",
        "Toggle",
        True,
        "aiIncludeExamples",
        "Respostas incluem um exemplo curto e executável sempre que ajuda.",
        "Replies include a short runnable example when helpful.",
    ),
SettingDefinition(
        "include_warnings",
        "assistant",
        "Incluir avisos",
        "Include warnings",
        "Toggle",
        True,
        "aiIncludeWarnings",
        "Respostas descrevem pegadinhas, trade-offs e impactos de cada mudança.",
        "Replies mention pitfalls, trade-offs and impacts of each change.",
    ),
SettingDefinition(
        "explain_examples",
        "assistant",
        "Explicar com exemplos",
        "Explain with examples",
        "Toggle",
        True,
        "aiExplainExamples",
        "Acrescenta um exemplo comentado após explicações conceituais.",
        "Adds an annotated example after conceptual explanations.",
    ),
SettingDefinition(
        "fix_verification",
        "assistant",
        "Validar correções",
        "Validate fixes",
        "Toggle",
        True,
        "aiFixVerification",
        "Antes de propor um diff, executa jls lint quando disponível.",
        "Runs jls lint when available before proposing a diff.",
    ),
SettingDefinition(
        "diagnostics_verbose",
        "assistant",
        "Diagnóstico verboso",
        "Verbose diagnostics",
        "Toggle",
        False,
        "aiDiagnosticsVerbose",
        "Mostra cada etapa do diagnóstico do compilador e da análise local.",
        "Prints every step of the compiler and local analysis diagnostics.",
    ),
SettingDefinition(
        "copilot_enabled",
        "copilot",
        "Copilot no editor",
        "Editor copilot",
        "Toggle",
        True,
        "aiCopilotEnabled",
        "Aceita sugestões inline do Copilot JLScript.",
        "Accepts inline suggestions from the JLScript Copilot.",
    ),
SettingDefinition(
        "copilot_debounce",
        "copilot",
        "Debounce do Copilot",
        "Copilot debounce",
        "Integer",
        350,
        "aiCopilotDebounce",
        "Tempo mínimo entre pedidos ao provedor enquanto o usuário digita.",
        "Minimum interval between provider requests while typing.",
        min_value=100,
        max_value=2000,
    ),
SettingDefinition(
        "copilot_max_chars",
        "copilot",
        "Limite do Copilot",
        "Copilot max chars",
        "Integer",
        4000,
        "aiCopilotMaxChars",
        "Tamanho máximo do prefixo enviado ao Copilot.",
        "Maximum prefix length sent to the Copilot.",
        min_value=200,
        max_value=8000,
    ),
SettingDefinition(
        "copilot_auto_apply",
        "copilot",
        "Copilot auto aplicar",
        "Copilot auto apply",
        "Toggle",
        False,
        "aiCopilotAutoApply",
        "Permite que o Copilot aplique sozinho quando o usuário aceita com Tab.",
        "Lets the Copilot apply by itself when the user accepts with Tab.",
    ),
SettingDefinition(
        "run_timeout",
        "execution",
        "Tempo limite de execução",
        "Run timeout",
        "Integer",
        10,
        "aiRunTimeout",
        "Tempo máximo (segundos) ao executar trechos com o Copilot.",
        "Maximum seconds when running snippets with the Copilot.",
        min_value=1,
        max_value=60,
    ),
SettingDefinition(
        "language",
        "assistant",
        "Idioma",
        "Language",
        "Select",
        "auto",
        "aiLanguage",
        "Idioma das respostas e deste menu.",
        "Language of replies and this menu.",
        ("auto", "pt-BR", "en-US"),
    ),
SettingDefinition(
        "read_file",
        "permissions",
        "Ler arquivo .jls",
        "Read .jls file",
        "Permission",
        "ask",
        "aiPermissionRead",
        "Somente neste workspace, sem links ou arquivos sensíveis. ask bloqueia até autorizar no menu.",
        "Only this workspace, no links or sensitive files. ask blocks until approved in this menu.",
        ("deny", "ask", "allow"),
        critical=True,
    ),
SettingDefinition(
        "execute",
        "permissions",
        "Executar código/testes",
        "Execute code/tests",
        "Permission",
        "ask",
        "aiPermissionExecute",
        "Código pode acessar rede, arquivos e dispositivos. Não é sandbox; autorize apenas código confiável.",
        "Code can access network, files and devices. Not a sandbox; only approve trusted code.",
        ("deny", "ask", "allow"),
        critical=True,
    ),
SettingDefinition(
        "name",
        "appearance",
        "Nome do assistente",
        "Assistant name",
        "Text",
        "JLS_AI",
        "aiName",
        "Nome mostrado pelo JLShell.",
        "Name displayed by JLShell.",
        global_only=True,
    ),
SettingDefinition(
        "theme",
        "appearance",
        "Tema",
        "Theme",
        "Select",
        "dark",
        "tema",
        "Tema do terminal: escuro, claro ou monocromático.",
        "Terminal theme: dark, light or monochrome.",
        ("dark", "light", "mono"),
        global_only=True,
    ),
SettingDefinition(
        "colors",
        "appearance",
        "Cores",
        "Colors",
        "Toggle",
        True,
        "noColor",
        "Cores ANSI da interface e respostas.",
        "ANSI colors in the interface and replies.",
        global_only=True,
    ),
SettingDefinition(
        "typing_effect",
        "effects",
        "Efeito de digitação",
        "Typing effect",
        "Toggle",
        True,
        "aiTypingEffect",
        "Anima a resposta no JLShell.",
        "Animate replies in JLShell.",
        global_only=True,
    ),
SettingDefinition(
        "typing_speed",
        "effects",
        "Velocidade",
        "Typing speed",
        "Select",
        "normal",
        "aiTypingSpeed",
        "Velocidade da digitação no JLShell.",
        "Typing speed in JLShell.",
        ("fast", "normal", "slow"),
        global_only=True,
    ),
SettingDefinition(
        "spinner",
        "effects",
        "Indicador de atividade",
        "Activity indicator",
        "Toggle",
        True,
        "aiSpinner",
        "Indicador enquanto a resposta é calculada.",
        "Indicator while computing a reply.",
        global_only=True,
    ),
SettingDefinition(
        "emoji",
        "effects",
        "Emojis",
        "Emoji",
        "Toggle",
        True,
        "aiEmoji",
        "Símbolos nas respostas do terminal.",
        "Symbols in terminal replies.",
        global_only=True,
    ),
)
BY_KEY = {item.key:item for item in SETTINGS}
