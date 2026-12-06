"""Single terminal presenter: no spinner thread or simulated typing delay."""

import os
import sys
from .. import locales
from .stream_markdown import StreamMarkdown


class TerminalUI:
    COLORS = {
        "title": "1;36",
        "hint": "90",
        "success": "32",
        "warning": "33",
        "error": "31",
    }

    def __init__(self, assistant):
        self.ai = assistant
        self.language = assistant.settings.language
        self.ansi = bool(
            sys.stdout.isatty()
            and assistant.settings.get("colors")
            and not os.environ.get("NO_COLOR")
        )
        if sys.stdout.isatty() and os.name == "nt":
            import ctypes
            from ctypes import wintypes

            kernel = ctypes.windll.kernel32
            kernel.GetStdHandle.restype = wintypes.HANDLE
            kernel.GetConsoleMode.argtypes = [
                wintypes.HANDLE,
                ctypes.POINTER(wintypes.DWORD),
            ]
            kernel.SetConsoleMode.argtypes = [wintypes.HANDLE, wintypes.DWORD]
            handle = kernel.GetStdHandle(-11)
            mode = wintypes.DWORD()
            if kernel.GetConsoleMode(handle, ctypes.byref(mode)):
                kernel.SetConsoleMode(handle, mode.value | 4)

    def tr(self, key, default=None):
        return locales.tr(key, language=self.language, default=default)

    def clear(self):
        if sys.stdout.isatty():
            sys.stdout.write("\033[2J\033[3J\033[H")
            sys.stdout.flush()

    def color(self, text, style="title"):
        return f"\033[{self.COLORS[style]}m{text}\033[0m" if self.ansi else text

    def notice(self, text, style="hint"):
        print(self.color(text, style), flush=True)

    def header(self):
        print("\n" + self.color("JLS AI"))
        self.notice(
            self.tr("ui.header", default="assistente JLScript · multi-linguagem")
        )
        self.notice(
            self.tr(
                "ui.header_hint",
                default="/help · /agent · /exec · /config · /memory · /cache · /lang · /role · sair",
            )
        )
        print()

    def reply(self, message, session, approved, role="chat"):
        print("\n" + self.color("JLS AI") + "\n", flush=True)
        renderer = StreamMarkdown(sys.stdout, ansi=self.ansi)
        try:
            for event in self.ai.stream(
                message, session=session, approved=approved, role=role
            ):
                if event.type == "delta":
                    renderer.feed(event.content)
                elif event.type == "metadata" and event.stats.get("fallback"):
                    self.notice(
                        "Usando o provedor de reserva: "
                        + event.stats.get("provider", "")
                    )
                elif event.type == "metadata" and event.stats.get("language"):
                    language = event.stats.get("language")
                    if language and language != "auto":
                        self.notice("Linguagem alvo: " + language)
        finally:
            renderer.finish()
            print()
