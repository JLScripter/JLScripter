"""Compatibilidade com ``src/application/ai/jlai_engine.cpp``."""

from __future__ import annotations

import base64
import json
from typing import Any, Dict

from ..core.response import AIResponse


def decode_request(encoded: str) -> Dict[str, Any]:
    try:
        raw = base64.b64decode(encoded, validate=True).decode("utf-8")
        payload = json.loads(raw)
    except (ValueError, UnicodeError, json.JSONDecodeError) as error:
        raise ValueError(f"Payload de protocolo invalido: {error}") from error
    if not isinstance(payload, dict):
        raise ValueError("Payload de protocolo precisa ser um objeto JSON.")
    return payload


def encode_response(response: AIResponse) -> str:
    return json.dumps(
        response.to_dict(compatibility=True), ensure_ascii=False, separators=(",", ":")
    )


def encode_error(message: str) -> str:
    return json.dumps(
        {"type": "response", "sucesso": False, "resposta": "", "erro": message},
        ensure_ascii=False,
        separators=(",", ":"),
    )
