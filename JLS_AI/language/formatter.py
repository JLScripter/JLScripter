"""Formatador conservador: indentacao e espacos finais, sem reescrever sintaxe."""

from __future__ import annotations


class JLSFormatter:
    def __init__(self, indent: str = "    "):
        self.indent = indent

    def format(self, code: str) -> str:
        level = 0
        formatted = []
        in_block_comment = False
        for raw_line in code.replace("\r\n", "\n").replace("\r", "\n").split("\n"):
            stripped = raw_line.strip()
            if not stripped:
                if formatted and formatted[-1] != "":
                    formatted.append("")
                continue
            if stripped.startswith("}") and not in_block_comment:
                level = max(0, level - 1)
            formatted.append(self.indent * level + stripped)
            if "/*" in stripped and "*/" not in stripped:
                in_block_comment = True
            if "*/" in stripped:
                in_block_comment = False
            if not in_block_comment and stripped.endswith("{"):
                level += 1
        while formatted and formatted[-1] == "":
            formatted.pop()
        return "\n".join(formatted)
