"""Renderers independentes do motor e do conteúdo estruturado."""

from __future__ import annotations

import re
from typing import Any, Dict, Iterable, List


class PlainRenderer:
    """Markdown portátil usado pelo protocolo e por clientes não interativos."""

    def render(self, sections: Iterable[Dict[str, Any]]) -> str:
        output: List[str] = []
        for section in sections:
            kind = section.get("kind", "paragraph")
            text = str(section.get("text", "")).strip()
            if kind == "code":
                language = section.get("language", "jls")
                output.append(f"```{language}\n{text}\n```")
            elif kind == "heading":
                output.append(f"{section.get('emoji', '')} {text}".strip())
            elif kind == "tip":
                output.append(f"💡 {text}")
            elif kind == "warning":
                output.append(f"⚠ {text}")
            elif kind == "success":
                output.append(f"✓ {text}")
            elif text:
                output.append(text)
        return "\n\n".join(part for part in output if part)


class TerminalRenderer:
    """Texto ANSI sem cercas Markdown; adequado ao terminal Python direto."""

    RESET = "\033[0m"
    COLORS = {
        "heading": "\033[1;35m",
        "keyword": "\033[1;36m",
        "string": "\033[32m",
        "number": "\033[33m",
        "comment": "\033[90m",
        "function": "\033[34m",
    }
    KEYWORDS = {
        "va", "let", "ins", "lista", "func", "retorne", "if", "else", "se",
        "senao", "for", "para", "while", "enquanto", "switch", "escolha",
        "case", "caso", "default", "padrao", "import", "como",
        "true", "false", "null", "pare", "break", "continuar", "continue",
    }

    def __init__(self, ansi: bool = True, emoji: bool = True):
        self.ansi = ansi
        self.emoji = emoji

    def render(self, sections: Iterable[Dict[str, Any]]) -> str:
        output: List[str] = []
        for section in sections:
            kind = section.get("kind", "paragraph")
            text = str(section.get("text", "")).strip()
            if kind == "code":
                output.append(self.highlight(text))
            elif kind == "heading":
                prefix = section.get("emoji", "") + " " if self.emoji else ""
                output.append(self._color("heading", prefix + text))
            elif kind == "tip":
                output.append(("💡 " if self.emoji else "Dica: ") + text)
            elif kind == "warning":
                output.append(("⚠ " if self.emoji else "Aviso: ") + text)
            elif kind == "success":
                output.append(("✓ " if self.emoji else "Concluído: ") + text)
            elif text:
                output.append(text)
        return "\n\n".join(part for part in output if part)

    def highlight(self, code: str) -> str:
        if not self.ansi:
            return code
        token_pattern = re.compile(
            r"//[^\n]*|/\*[\s\S]*?\*/|'(?:\\.|[^'\\])*'|\"(?:\\.|[^\"\\])*\"|"
            r"`(?:\\.|[^`\\])*`|\b\d+(?:\.\d+)?\b|\b[A-Za-z_]\w*(?=\s*\()|\b[A-Za-z_]\w*\b"
        )

        def color(match: re.Match[str]) -> str:
            value = match.group(0)
            if value.startswith(("//", "/*")):
                category = "comment"
            elif value.startswith(("'", '"', "`")):
                category = "string"
            elif value[0].isdigit():
                category = "number"
            elif value in self.KEYWORDS:
                category = "keyword"
            elif match.end() < len(code) and re.match(r"\s*\(", code[match.end() :]):
                category = "function"
            else:
                return value
            return self._color(category, value)

        return token_pattern.sub(color, code)

    def _color(self, category: str, text: str) -> str:
        if not self.ansi:
            return text
        return self.COLORS.get(category, "") + text + self.RESET


class VSCodeRenderer:
    """Contrato futuro: mantém Markdown e seções para Webview sem incluir ANSI."""

    def render(self, sections: Iterable[Dict[str, Any]]) -> Dict[str, Any]:
        values = list(sections)
        return {"markdown": PlainRenderer().render(values), "sections": values}
