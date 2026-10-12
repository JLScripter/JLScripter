"""Typed catalog of settings with an implemented consumer (not a feature wishlist)."""

from __future__ import annotations

from dataclasses import dataclass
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
        raise ValueError("Opção somente informativa.")


SETTINGS = (
    SettingDefinition(
        "profile",
        "assistant",
        "Perfil",
        "Profile",
        "Select",
        "assisted",
        "aiProfile",
        "Perfil do motor local; não concede permissões.",
        "Local engine profile; never grants permissions.",
        ("basic", "assisted", "advanced", "developer", "custom"),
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
        "debug",
        "assistant",
        "Depuração",
        "Debug",
        "Toggle",
        False,
        "aiDebug",
        "Mostra as decisões do motor. Pode conter o texto enviado por você.",
        "Show engine decisions. May include text you submit.",
    ),
    SettingDefinition(
        "entity_memory",
        "context",
        "Entidades da conversa",
        "Conversation entities",
        "Toggle",
        True,
        "aiEntityMemory",
        "Usa entidades da conversa no contexto local.",
        "Use conversation entities in local context.",
    ),
    SettingDefinition(
        "acknowledgement_detection",
        "context",
        "Reconhecer confirmações",
        "Recognize acknowledgements",
        "Toggle",
        True,
        "aiAcknowledge",
        "Distingue agradecimentos e confirmações de pedidos de código.",
        "Distinguish acknowledgements from code requests.",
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

BY_KEY = {item.key: item for item in SETTINGS}
CATEGORIES = (
    ("assistant", "JLScript AI", "JLScript AI"),
    ("context", "Contexto", "Context"),
    ("permissions", "Permissões", "Permissions"),
    ("appearance", "Aparência", "Appearance"),
    ("effects", "Efeitos", "Effects"),
    ("privacy", "Privacidade", "Privacy"),
    ("observation", "Observação", "Observation"),
    ("maintenance", "Manutenção", "Maintenance"),
)
