"""Adaptadores de protocolo para JLShell e eventos do editor."""

from .jlshell import decode_request, encode_response
from .vscode import VSCodeBridge

__all__ = ["VSCodeBridge", "decode_request", "encode_response"]
