"""Native terminal settings UI; no browser, shell, external package or telemetry."""

from __future__ import annotations

import os
import re
import shutil
import sys
import textwrap
from pathlib import Path

from ..core.conversations import HistoryCache
from ..core.settings import SettingsManager
from ..core.settings_schema import BY_KEY, SETTINGS


class TerminalKeys:
    """Restore console modes/cursor even on cancellation or persistence failure."""

    def __enter__(self):
        self.saved = []
        if os.name == "nt":
            import ctypes
            from ctypes import wintypes as wt

            self.kernel = ctypes.WinDLL("kernel32", use_last_error=True)
            self.kernel.GetStdHandle.argtypes = [wt.DWORD]
            self.kernel.GetStdHandle.restype = wt.HANDLE
            self.kernel.GetConsoleMode.argtypes = [wt.HANDLE, ctypes.POINTER(wt.DWORD)]
            self.kernel.SetConsoleMode.argtypes = [wt.HANDLE, wt.DWORD]
            try:
                for kind in (-10, -11):
                    handle = self.kernel.GetStdHandle(kind)
                    mode = wt.DWORD()
                    if not self.kernel.GetConsoleMode(handle, ctypes.byref(mode)):
                        raise OSError("Terminal interativo não disponível.")
                    updated = (
                        mode.value & ~(0x1 | 0x2 | 0x4 | 0x40 | 0x200)
                        if kind == -10
                        else mode.value | 0x4
                    )
                    if not self.kernel.SetConsoleMode(handle, updated):
                        raise OSError("Não foi possível preparar o terminal.")
                    self.saved.append((handle, mode.value))
            except BaseException:
                self._restore()
                raise
        else:
            import termios
            import tty

            self.previous = termios.tcgetattr(sys.stdin.fileno())
            tty.setraw(sys.stdin.fileno())
        sys.stdout.write("\x1b[?1049h\x1b[?25l")
        sys.stdout.flush()
        return self

    def _restore(self):
        if os.name == "nt":
            for handle, mode in reversed(self.saved):
                self.kernel.SetConsoleMode(handle, mode)
        else:
            import termios

            termios.tcsetattr(sys.stdin.fileno(), termios.TCSADRAIN, self.previous)

    def __exit__(self, *_):
        try:
            sys.stdout.write("\x1b[0m\x1b[?25h\x1b[?1049l")
            sys.stdout.flush()
        finally:
            self._restore()

    @staticmethod
    def read() -> str:
        if os.name == "nt":
            import msvcrt

            key = msvcrt.getwch()
            if key in {"\x00", "\xe0"}:
                return {
                    "H": "up",
                    "P": "down",
                    "K": "left",
                    "M": "right",
                    "G": "home",
                    "O": "end",
                }.get(msvcrt.getwch(), "")
        else:
            import select

            key = sys.stdin.read(1)
            if key == "\x1b" and select.select([sys.stdin], [], [], 0.05)[0]:
                sequence = sys.stdin.read(1)
                if (
                    sequence in {"[", "O"}
                    and select.select([sys.stdin], [], [], 0.05)[0]
                ):
                    return {
                        "A": "up",
                        "B": "down",
                        "C": "right",
                        "D": "left",
                        "H": "home",
                        "F": "end",
                    }.get(sys.stdin.read(1), "")
        return {
            "\r": "enter",
            "\n": "enter",
            "\x1b": "escape",
            "\x03": "quit",
            "\x04": "quit",
            "\x08": "backspace",
            "\x7f": "backspace",
        }.get(key, key)


class SettingsTUI:
    def __init__(self, settings: SettingsManager):
        self.settings = settings
        self.scope = "global"
        self.page = "main"
        self.selected = 0
        self.history: list[tuple[str, int, str]] = []
        self.search = ""
        self.message = ""
        self.cache = HistoryCache(settings)
        self.cache_snapshot: dict = {}

    @property
    def english(self) -> bool:
        return self.settings.language == "en-US"

    def t(self, pt: str, en: str) -> str:
        return en if self.english else pt

    def label(self, item) -> str:
        return item.title_en if self.english else item.title

    def entries(self) -> list[tuple[str, str]]:
        if self.page == "main":
            return [
                ("language", self.t("Idioma", "Language")),
                ("assistant", self.t("Assistente", "Assistant")),
                ("copilot", self.t("Copilot", "Copilot")),
                ("execution", self.t("Execução", "Execution")),
                ("cache", "Cache"),
                ("theme", self.t("Tema", "Theme")),
                ("permissions", self.t("Permissões", "Permissions")),
                ("restore", self.t("Restaurar", "Reset")),
                ("close", "Close"),
            ]
        back = ("back", self.t("Voltar", "Back"))
        if self.page == "assistant":
            return [
                ("option:default_role", self.label(BY_KEY["default_role"])),
                ("option:default_language", self.label(BY_KEY["default_language"])),
                ("option:code_block_lang", self.label(BY_KEY["code_block_lang"])),
                ("option:include_examples", self.label(BY_KEY["include_examples"])),
                ("option:include_warnings", self.label(BY_KEY["include_warnings"])),
                ("option:explain_examples", self.label(BY_KEY["explain_examples"])),
                ("option:fix_verification", self.label(BY_KEY["fix_verification"])),
                ("option:diagnostics_verbose", self.label(BY_KEY["diagnostics_verbose"])),
                back,
            ]
        if self.page == "copilot":
            return [
                ("option:copilot_enabled", self.label(BY_KEY["copilot_enabled"])),
                ("option:copilot_debounce", self.label(BY_KEY["copilot_debounce"])),
                ("option:copilot_max_chars", self.label(BY_KEY["copilot_max_chars"])),
                ("option:copilot_auto_apply", self.label(BY_KEY["copilot_auto_apply"])),
                back,
            ]
        if self.page == "execution":
            return [
                ("option:run_timeout", self.label(BY_KEY["run_timeout"])),
                back,
            ]
        if self.page == "language":
            return [
                ("choice:auto", self.t("Automático", "Automatic")),
                ("choice:pt-BR", "Português"),
                ("choice:en-US", "English"),
                back,
            ]
        if self.page == "cache":
            return [
                ("cache_info", self.t("Ver cache", "View cache")),
                ("cache_clear", self.t("Limpar cache", "Clear cache")),
                back,
            ]
        if self.page == "cache_info":
            return [back]
        if self.page == "theme":
            return [
                ("choice:dark", self.t("Escuro", "Dark")),
                ("choice:light", self.t("Claro", "Light")),
                ("choice:mono", self.t("Monocromático", "Monochrome")),
                ("option:colors", self.t("Cores", "Colors")),
                *[
                    ("option:" + key, self.label(BY_KEY[key]))
                    for key in (
                        "typing_effect",
                        "typing_speed",
                        "spinner",
                        "emoji",
                        "name",
                    )
                ],
                back,
            ]
        if self.page == "permissions":
            return [
                ("option:read_file", self.label(BY_KEY["read_file"])),
                ("option:execute", self.label(BY_KEY["execute"])),
                ("option:write_file", self.label(BY_KEY["write_file"])),
                ("scope", self.t("Escopo da configuração", "Settings scope")),
                back,
            ]
        if self.page == "restore":
            return [
                ("reset", self.t("Restaurar configurações", "Reset settings")),
                ("export", self.t("Exportar configurações", "Export settings")),
                ("import", self.t("Importar configurações", "Import settings")),
                back,
            ]
        if self.page == "scope":
            return [
                ("scope:global", "Global"),
                ("scope:project", self.t("Projeto", "Project")),
                ("scope:session", self.t("Sessão do menu", "Menu session")),
                back,
            ]
        if self.page == "search":
            return [
                ("option:" + item.key, self.label(item))
                for item in SETTINGS
                if self.search.casefold()
                in (item.key + item.title + item.title_en).casefold()
            ] + [back]
        if self.page.startswith("value:"):
            item = BY_KEY[self.page.split(":", 1)[1]]
            if item.kind == "Toggle":
                return [
                    ("choice:true", self.t("Ligado", "On")),
                    ("choice:false", self.t("Desligado", "Off")),
                    back,
                ]
            if item.kind == "Permission":
                return [
                    ("choice:deny", self.t("Negar", "Deny")),
                    ("choice:ask", self.t("Perguntar", "Ask")),
                    ("choice:allow", self.t("Permitir", "Allow")),
                    back,
                ]
            if item.kind == "Integer":
                return [
                    ("integer", self.t("Editar número", "Edit number")),
                    back,
                ]
            return [("choice:" + value, value) for value in item.choices] + [back]
        return [back]

    def open_page(self, page: str) -> None:
        self.history.append((self.page, self.selected, self.search))
        self.page, self.selected = page, 0
        key = (
            page.split(":", 1)[1]
            if page.startswith("value:")
            else page if page in {"language", "theme"} else None
        )
        if key:
            value = self.settings.get(key)
            value = str(value).lower() if isinstance(value, bool) else str(value)
            for index, entry in enumerate(self.entries()):
                if entry[0] == "choice:" + value:
                    self.selected = index
                    break
                if (
                    entry[0] == "integer"
                    and BY_KEY[key].kind == "Integer"
                ):
                    self.selected = index
                    break

    def go_back(self) -> None:
        if self.history:
            self.page, self.selected, self.search = self.history.pop()

    def color(self, text: str, role: str = "muted") -> str:
        if (
            not self.settings.get("colors")
            or self.settings.get("theme") == "mono"
            or "NO_COLOR" in os.environ
            or "JLS_NO_COLOR" in os.environ
        ):
            return text
        light = self.settings.get("theme") == "light"
        palette = {
            "title": "1;34" if light else "1;36",
            "selected": "1;34" if light else "1;96",
            "muted": "30" if light else "90",
            "success": "32",
            "error": "31",
        }
        return "\x1b[" + palette[role] + "m" + text + "\x1b[0m"

    @staticmethod
    def clip(line: str, width: int) -> str:
        output, remaining = [], width
        for part in re.split(r"(\x1b\[[0-9;]*m)", line):
            if part.startswith("\x1b["):
                output.append(part)
            elif remaining > 0:
                output.append(part[:remaining])
                remaining -= min(len(part), remaining)
        return "".join(output)

    def draw(self, lines: list[str]) -> None:
        width, height = shutil.get_terminal_size((96, 30))
        width = max(20, width - 2)
        visible = lines[: max(3, height - 1)]
        sys.stdout.write(
            "\x1b[H\x1b[2J"
            + "\r\n".join(self.clip(line, width) for line in visible)
            + "\x1b[0m"
        )
        sys.stdout.flush()

    def render(self) -> None:
        width, height = shutil.get_terminal_size((96, 30))
        lines = [self.color("JLS AI config", "title"), ""]
        titles = {
            "language": self.t("Idioma", "Language"),
            "cache": "Cache",
            "cache_info": "Cache",
            "theme": self.t("Tema", "Theme"),
            "permissions": self.t("Permissões", "Permissions"),
            "restore": self.t("Restaurar", "Reset"),
            "scope": self.t("Escopo", "Scope"),
            "search": self.t("Busca", "Search"),
            "assistant": self.t("Assistente", "Assistant"),
            "copilot": self.t("Copilot", "Copilot"),
            "execution": self.t("Execução", "Execution"),
        }
        if self.page != "main":
            title = (
                self.label(BY_KEY[self.page.split(":", 1)[1]])
                if self.page.startswith("value:")
                else titles.get(self.page, self.page)
            )
            lines.extend([self.color(title, "title"), ""])
        if self.page == "cache_info":
            lines.extend(
                [
                    self.t("Arquivos", "Files")
                    + f": {self.cache_snapshot.get('files', 0)}",
                    self.t("Tamanho", "Size")
                    + f": {self.cache_snapshot.get('bytes', 0)} bytes",
                    self.t(
                        "Somente cache de conversas locais da JLS AI.",
                        "Only JLS AI's local conversation cache.",
                    ),
                    "",
                ]
            )
        items = self.entries()
        self.selected = max(0, min(self.selected, len(items) - 1))
        window = max(1, height - len(lines) - 6)
        begin = max(0, self.selected - window + 1)
        for index in range(begin, min(len(items), begin + window)):
            label = items[index][1][: max(10, width - 8)]
            lines.append(
                self.color(
                    "  " + label + ("  <" if index == self.selected else ""),
                    "selected" if index == self.selected else "muted",
                )
            )
        if self.settings.issues:
            lines.append(self.t("Aviso: ", "Warning: ") + self.settings.issues[0])
        lines.extend(
            [
                "",
                self.color(
                    self.message,
                    (
                        "error"
                        if self.message.startswith(("Não salvo", "Not saved"))
                        else "success"
                    ),
                ),
                "",
                self.color(
                    self.t(
                        "↑↓ selecionar · Enter abrir · Esc voltar",
                        "↑↓ select · Enter open · Esc back",
                    )
                ),
            ]
        )
        self.draw(lines)

    def confirm(self, text: str) -> bool:
        selected = 1  # Safe default; Y requires an explicit selection, then Enter.
        while True:
            self.draw(
                [
                    self.color("JLS AI config", "title"),
                    "",
                    self.color(self.t("Confirmação", "Confirmation"), "title"),
                    "",
                    *textwrap.wrap(
                        text, max(18, shutil.get_terminal_size((96, 30)).columns - 3)
                    ),
                    "",
                    self.color(
                        "  Y" + ("  <" if selected == 0 else ""),
                        "selected" if selected == 0 else "muted",
                    ),
                    self.color(
                        "  N" + ("  <" if selected == 1 else ""),
                        "selected" if selected == 1 else "muted",
                    ),
                    "",
                    self.color(
                        self.t(
                            "↑↓ escolher · Enter confirmar · Esc cancelar",
                            "↑↓ choose · Enter confirm · Esc cancel",
                        )
                    ),
                ]
            )
            key = TerminalKeys.read()
            if key == "quit":
                raise KeyboardInterrupt
            if key == "escape":
                return False
            if key in {"up", "down", "left", "right", " "}:
                selected = 1 - selected
            elif key.casefold() in {"y", "s", "n"}:
                selected = 1 if key.casefold() == "n" else 0
            elif key == "enter":
                return selected == 0

    def prompt(self, title: str) -> str | None:
        value = ""
        while True:
            self.draw(
                [
                    self.color("JLS AI config", "title"),
                    "",
                    title,
                    "",
                    "> " + value,
                    "",
                    self.t("Enter aceitar · Esc cancelar", "Enter accept · Esc cancel"),
                ]
            )
            key = TerminalKeys.read()
            if key == "quit":
                raise KeyboardInterrupt
            if key == "escape":
                return None
            if key == "enter":
                return value
            if key == "backspace":
                value = value[:-1]
            elif len(key) == 1 and key.isprintable() and len(value) < 500:
                value += key

    def save_option(self, key: str, value) -> None:
        item = BY_KEY[key]
        if item.kind == "Permission" and value == "allow":
            if not self.confirm(
                (item.description_en if self.english else item.description)
                + "\n"
                + str(self.settings.workspace_root)
            ):
                self.message = self.t(
                    "Cancelado. Nada foi alterado.", "Cancelled. Nothing changed."
                )
                return
        self.settings.set(key, value, self.scope, confirmed=True)
        self.message = self.t("Salvo", "Saved") + f": {key} ({self.scope})"

    def activate(self, key: str) -> bool:
        if key == "close":
            return True
        if key == "back":
            self.go_back()
        elif key in {
            "language",
            "cache",
            "theme",
            "permissions",
            "restore",
            "scope",
            "assistant",
            "copilot",
            "execution",
        }:
            self.open_page(key)
        elif key == "cache_info":
            self.cache_snapshot = self.cache.cache_info()
            self.open_page("cache_info")
        elif key == "cache_clear":
            if self.confirm(
                self.t(
                    "Limpar o cache de conversas locais da JLS AI? Código e arquivos de outros programas serão preservados.",
                    "Clear JLS AI's local conversation cache? Source and other apps' files will be preserved.",
                )
            ):
                removed = self.cache.clear_all()
                remaining = self.cache.cache_info()
                self.message = (
                    self.t("Cache limpo", "Cache cleared")
                    + f": {removed} "
                    + self.t("arquivos removidos.", "files removed.")
                )
                if remaining["files"] or remaining["errors"]:
                    self.message = self.t(
                        "Não salvo: nem todo cache pôde ser removido.",
                        "Not saved: some cache could not be removed.",
                    )
            else:
                self.message = self.t(
                    "Cancelado. Nada foi alterado.", "Cancelled. Nothing changed."
                )
        elif key == "reset":
            if self.confirm(
                self.t("Restaurar configurações", "Reset settings")
                + f" ({self.scope})? "
                + self.t(
                    "As permissões deste workspace serão revogadas. Nenhum código será apagado.",
                    "Grants for this workspace will be revoked. No source code will be deleted.",
                )
            ):
                self.settings.reset(self.scope, confirmed=True)
                self.message = self.t(
                    "Configurações restauradas.", "Settings restored."
                )
            else:
                self.message = self.t(
                    "Cancelado. Nada foi alterado.", "Cancelled. Nothing changed."
                )
        elif key in {"export", "import"}:
            filename = self.prompt(self.t("Caminho do arquivo JSON", "JSON file path"))
            if filename:
                path = Path(filename).expanduser().absolute()
                if key == "export":
                    self.settings.export_file(path)
                    self.message = self.t(
                        "Exportado sem segredos/permissões.",
                        "Exported without secrets/permissions.",
                    )
                elif self.confirm(
                    self.t(
                        "Importar substituirá opções globais. Permissões não podem ser importadas.",
                        "Import replaces global options. Permissions cannot be imported.",
                    )
                ):
                    self.settings.import_file(path, self.scope, confirmed=True)
                    self.message = self.t(
                        "Importação validada e salva.", "Import validated and saved."
                    )
        elif key.startswith("scope:"):
            self.scope = key.split(":", 1)[1]
            self.go_back()
        elif key.startswith("option:"):
            option = key.split(":", 1)[1]
            if BY_KEY[option].kind == "Text":
                value = self.prompt(self.label(BY_KEY[option]))
                if value is not None:
                    self.save_option(option, value)
            else:
                self.open_page("value:" + option)
        elif key.startswith("choice:"):
            option = (
                self.page.split(":", 1)[1]
                if self.page.startswith("value:")
                else self.page
            )
            value = key.split(":", 1)[1]
            if value == "integer":
                current = self.settings.get(option)
                typed = self.prompt(
                    self.label(BY_KEY[option]) + f" ({current})"
                )
                if typed is not None and typed.strip():
                    try:
                        parsed = BY_KEY[option].validate(typed)
                    except ValueError as error:
                        self.message = self.t("Não salvo: ", "Not saved: ") + str(error)
                        return False
                    self.save_option(option, parsed)
            else:
                self.save_option(option, value)
        return False

    def run(self) -> int:
        if not sys.stdin.isatty() or not sys.stdout.isatty():
            # No hanging key reads in pipes/CI. Never change settings non-interactively.
            print("JLS AI config (read-only; interactive terminal required)")
            for item in SETTINGS:
                value, source = self.settings.effective(item.key)
                print(f"{item.key} = {value} ({source})")
            print("Cloud: configure a chave com jls ai login; preferências com jls ai config.")
            for issue in self.settings.issues:
                print("Warning: " + issue)
            return 0 if not self.settings.issues else 1
        try:
            with TerminalKeys():
                while True:
                    self.render()
                    key = TerminalKeys.read()
                    items = self.entries()
                    if key in {"quit", "q"}:
                        return 0
                    if key == "escape":
                        if self.history:
                            self.go_back()
                        else:
                            return 0
                    elif key in {"g", "p", "s"}:
                        self.scope = {"g": "global", "p": "project", "s": "session"}[
                            key
                        ]
                    elif key in {"up", "down"} and items:
                        self.selected = (
                            self.selected + (1 if key == "down" else -1)
                        ) % len(items)
                    elif key == "home":
                        self.selected = 0
                    elif key == "end":
                        self.selected = len(items) - 1
                    elif key == "/":
                        value = self.prompt(
                            self.t("Buscar opção por nome", "Search settings by name")
                        )
                        if value is not None:
                            self.search = value
                            self.open_page("search")
                    elif key == "left":
                        self.go_back()
                    elif key in {"enter", " ", "right"} and items:
                        try:
                            if self.activate(items[self.selected][0]):
                                return 0
                        except (OSError, ValueError, UnicodeError, KeyError) as error:
                            self.message = self.t("Não salvo: ", "Not saved: ") + str(
                                error
                            )
        except KeyboardInterrupt:
            return 0


def settings_main() -> int:
    try:
        return SettingsTUI(SettingsManager()).run()
    except (OSError, ValueError) as error:
        print("JLS AI config: " + str(error), file=sys.stderr)
        return 1
