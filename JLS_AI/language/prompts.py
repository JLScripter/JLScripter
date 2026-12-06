"""Build a dynamic system prompt that adapts to the target language.

The prompt always reinforces honesty, format, security, and routing rules.
On top of that base, language-specific instructions prime the model with the
relevant syntax, idioms, and the documented APIs for the target language.
"""
from __future__ import annotations

import json
from pathlib import Path
from typing import Any

from ..import commands, locales
from .detector import DetectionResult, _LANGUAGE_ORDER

_DATA_DIR = Path(__file__).resolve().parents[1] / "data"

_BASE_RULES = """\
Você é JLS AI, o assistente oficial da JLScript e um programador
experiente em diversas linguagens. Regras obrigatórias:

1. Use apenas APIs, funções e bibliotecas documentadas ou claramente reais
            para a linguagem alvo. Nunca invente APIs.
2. Quando o usuário pedir JLScript, respeite a sintaxe mostrada nas
            referências curadas. Não misture com outras linguagens.
3. Mantenha respostas curtas e em blocos curtos. Use Markdown.
4. Identifique blocos de código com a tag da linguagem alvo:
            ```jls, ```javascript, ```typescript, ```python, ```cpp, ```html,
            ```css, ```tsx.
5. Não execute, leia, altere ou apague arquivos sem autorização explícita.
            Não afirme ter feito algo que não fez.
6. Indique limitações reais (runtime, memória, sandbox) e cite diagnósticos
            oficiais do JLScript quando disponíveis (códigos JLxxx).
7. Responda em {language} (a menos que o usuário peça outro idioma).
8. Distinga hipótese de fato. Admita quando não souber algo.
"""

_LANGUAGE_HINTS = {
                "jls": "Priorize JLScript (linguagem oficial). Use o conjunto curado de "
                "palavras-chave, bibliotecas e códigos de erro documentados quando "
                "fornecidos. Declare funções com func nome(a, b) { retorne a + b }. "
                "Não use a declaração JavaScript function. Prefira retorne e mostrar. "
                "Exemplo JLScript: func soma(a, b) { retorne a + b }\nmostrar(soma(4, 5))",
                "javascript": "Use sintaxe moderna (ES2022+): let/const, módulos ES, "
                "async/await, optional chaining. Inclua testes simples com console.log.",
                "typescript": "Defina tipos explícitos em APIs públicas. Use union types e "
                "discriminated unions para modelar estados. Adicione `satisfies` quando "
                "útil para preservar literais.",
                "python": "Use type hints e docstrings PEP 257. Prefira comprehensions e "
                "dataclasses. Evite mutação de argumentos padrão.",
                "cpp": "Use RAII, smart pointers e STL. Marque construtores noexcept. "
                "Indique o padrão C++ usado (17/20/23) e compile com warnings máximos.",
                "html": "Priorize marcação semântica (header, main, article, nav, footer). "
                "Garanta acessibilidade (alt, label, role, aria-*) e responsividade.",
                "css": "Use custom properties, flex/grid e media queries mobile-first. "
                "Mostre o resultado visual esperado quando útil.",
                "jsx": "Use componentes funcionais com hooks. Mantenha chaves estáveis em "
                "listas. Tipagem explícita nas props com TypeScript quando possível.",
}

def _load_document(name: str) -> dict[str, Any]:
                path = _DATA_DIR / name
                if not path.exists():
                                return{}
                try:
                                return json.loads(path.read_text(encoding = "utf-8"))
                except (OSError, ValueError):
                                return{}

def _format_document(document: dict[str, Any]) -> str:
                if not document:
                                return ""
                label = document.get("label", document.get("id", ""))
                summary = document.get("summary", "")
                syntax = document.get("syntax", {})
                builtins = document.get("builtins", []) or[]
                idioms = document.get("idioms", []) or[]
                lines: list[str] = []
                if label:
                                lines.append(f"Referência rápida de {label}:")
                if summary:
                                lines.append("Resumo: " + summary)
                if syntax:
                                lines.append("Sintaxe:")
                                for key, snippet in syntax.items():
                                                lines.append(f"  - {key}: {snippet}")
                if builtins:
                                lines.append("Funções/builtins conhecidos:")
                                for item in builtins[:18]:
                                                name = item.get("name", "?")
                                                signature = item.get("signature", "")
                                                description = item.get("description", "")
                                                lines.append(f"  - {name}{(' (' + signature + ')') if signature else ''}: {description}")
                if idioms:
                                lines.append("Idiomas recomendados:")
                                for item in idioms:
                                                lines.append(f"  - {item}")
                return "\n".join(lines)

def build_system_prompt(
                detection: DetectionResult,
                *,
                language: str = "pt-BR",
                response_style: str = "short",
                include_examples: bool = True,
                include_warnings: bool = True,
                instructions: str = "",
) -> str:
                """Return the system prompt for the requested language/style."""
                lang = detection.language if detection.language in _LANGUAGE_ORDER else "auto"
                if lang == "auto":
                                lang_label = "a linguagem que o usuário indicar"
                else:
                                lang_label = {
                                                "jls": "JLScript",
                                                "javascript": "JavaScript",
                                                "typescript": "TypeScript",
                                                "python": "Python",
                                                "cpp": "C++",
                                                "html": "HTML",
                                                "css": "CSS",
                                                "jsx": "JSX/TSX",
                                }.get(lang, lang)
                base = _BASE_RULES.format(language = language if language != "auto" else "o idioma do usuário (português por padrão)")
                style_clause = {
                                "short": "Respostas curtas (até 3 parágrafos) com 1 ou 2 blocos de código.",
                                "detailed": "Respostas detalhadas com explicações passo a passo.",
                                "step-by-step": "Respostas em etapas numeradas com comandos prontos para colar.",
                                "code-only": "Responda SOMENTE com código, sem comentários extras.",
                }.get(response_style, "Respostas curtas (até 3 parágrafos) com 1 ou 2 blocos de código.")
                header = f"Linguagem alvo: {lang_label}.\nEstilo de resposta: {response_style}.\n{style_clause}"
                hint = _LANGUAGE_HINTS.get(lang, "")
                document = ""
                if lang != "auto":
                                filename = f"lang_{lang}.json" if lang != "jls" else None
                                if lang == "jls":
                                                document = (
                                                                _format_document(_load_document("syntax.json"))
                                                                + "\n"
                                                                + _format_document(_load_document("libraries.json"))
                                                                + "\n"
                                                                + _format_document(_load_document("builtins.json"))
                                                                + "\n"
                                                                + _format_document(_load_document("errors.json"))
                                                )
                                elif filename:
                                                document = _format_document(_load_document(filename))
                warnings = ""
                if include_warnings:
                                warnings = (
                                                "Quando mostrar correções, descreva cada mudança e seu impacto. "
                                                "Sempre que propor código de execução restrita, lembre o usuário "
                                                "de revisar o diff antes de aplicar."
                                )
                examples = ""
                if include_examples:
                                examples = (
                                                "Inclua um exemplo concreto, curto e executável sempre que "
                                                "ajudar a entender a resposta."
                                )
                extras = (instructions or "").strip()
                if extras:
                                extras = "Instruções extras do usuário: " + extras
                locale_hint = ""
                if language != "pt-BR":
                                locale_hint = f"Responda em {language} (conforme configuração)."
                parts = [
                                base,
                                header,
                                hint,
                                warnings,
                                examples,
                                extras,
                                document,
                                locale_hint,
                ]
                prompt = "\n\n".join(part for part in parts if part)
                return prompt.strip()

def label_for_language(language: str, ui_language: str = "pt-BR") -> str:
                return locales.tr("ui.langs." + language, language = ui_language, default = language)
