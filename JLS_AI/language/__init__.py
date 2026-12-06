"""Lightweight language layer: detection, dynamic prompts, analyzer, formatter.

The C++ parser remains the source of truth for JLS. The new modules here
let JLS AI understand and answer about JS, TS, PY, C++, HTML, CSS and JSX
without ever leaving the official ``JLS_AI`` package.
"""
from .analyzer import AnalysisResult, JLSAnalyzer
from .detector import DetectionResult, detect, is_jlscript, iter_languages
from .formatter import JLSFormatter
from .prompts import build_system_prompt, label_for_language

__all__ = [
    "AnalysisResult",
    "DetectionResult",
    "JLSAnalyzer",
    "JLSFormatter",
    "build_system_prompt",
    "detect",
    "is_jlscript",
    "iter_languages",
    "label_for_language",
]
