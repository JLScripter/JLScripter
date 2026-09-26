"""Configuração central compartilhada com o ConfigManager do JLShell."""

from __future__ import annotations

import os
from pathlib import Path
from typing import Any, Dict, Optional

from .features import FeatureRegistry


BOOL_TRUE = {"1", "true", "on", "ligar", "ligado", "ativa", "ativo", "yes"}
BOOL_FALSE = {"0", "false", "off", "desligar", "desligado", "inativa", "inativo", "no"}
PROFILE_NAMES = {
    "basic": "basic", "basico": "basic", "básico": "basic",
    "assisted": "assisted", "assistido": "assisted",
    "advanced": "advanced", "avancado": "advanced", "avançado": "advanced",
    "developer": "developer", "desenvolvedor": "developer",
    "custom": "custom", "personalizado": "custom",
}
LANGUAGE_NAMES = {
    "auto": "auto", "automatico": "auto", "automático": "auto",
    "pt": "pt-BR", "pt-br": "pt-BR", "portugues": "pt-BR", "português": "pt-BR",
    "en": "en-US", "en-us": "en-US", "english": "en-US", "ingles": "en-US", "inglês": "en-US",
}
DIAGNOSTIC_NAMES = {
    "off": "off", "desligado": "off",
    "native": "native", "nativo": "native",
    "ai": "ai", "ia": "ai",
    "both": "both", "ambos": "both",
}


PROFILE_DEFAULTS: Dict[str, Dict[str, Any]] = {
    "basic": {
        "agent_enabled": True, "native_diagnostics": True, "ai_diagnostics": False, "debug": False,
        "watch": False, "notifications": False, "suggestions": False,
        "auto_explain": False, "auto_fix": False, "context_memory": True,
        "entity_memory": False, "rule_inspector": False,
    },
    "assisted": {
        "agent_enabled": True, "native_diagnostics": True, "ai_diagnostics": True, "debug": False,
        "watch": True, "notifications": False, "suggestions": True,
        "auto_explain": True, "auto_fix": False, "context_memory": True,
        "entity_memory": True, "rule_inspector": False,
    },
    "advanced": {
        "agent_enabled": True, "native_diagnostics": True, "ai_diagnostics": True, "debug": False,
        "watch": True, "notifications": False, "suggestions": True,
        "auto_explain": True, "auto_fix": False, "context_memory": True,
        "entity_memory": True, "rule_inspector": True,
    },
    "developer": {
        "agent_enabled": True, "native_diagnostics": True, "ai_diagnostics": True, "debug": True,
        "watch": True, "notifications": False, "suggestions": True,
        "auto_explain": True, "auto_fix": False, "context_memory": True,
        "entity_memory": True, "rule_inspector": True,
    },
}


CONFIG_KEYS = {
    "agent_enabled": "aiAgentEnabled",
    "native_diagnostics": "aiNativeDiagnostics", "ai_diagnostics": "aiDiagnosticsEnabled",
    "typing_effect": "aiTypingEffect", "spinner": "aiSpinner", "emoji": "aiEmoji",
    "colors": "noColor", "debug": "aiDebug", "watch": "aiWatch",
    "watch_code": "aiWatchCode", "watch_terminal": "aiWatchTerminal",
    "watch_errors": "aiWatchErrors", "watch_tests": "aiWatchTests",
    "watch_files": "aiWatchFiles", "notifications": "aiNotifications",
    "notify_errors": "aiNotifyErrors", "suggestions": "aiSuggestions",
    "auto_explain": "aiAutoExplain", "auto_fix": "aiAutoFix",
    "context_memory": "aiContextMemory", "entity_memory": "aiEntityMemory",
    "avoid_repetition": "aiAvoidRepetition", "acknowledgement_detection": "aiAcknowledge",
    "follow_up_detection": "aiFollowUp", "rule_inspector": "aiRuleInspector",
    "verbose": "aiVerbose",
}


class SettingsManager:
    def __init__(self, path: Optional[Path] = None, registry: Optional[FeatureRegistry] = None):
        configured = os.environ.get("JLS_AI_SETTINGS_PATH")
        self.path = path or (Path(configured) if configured else Path.home() / ".jls" / "config.txt")
        self.registry = registry or FeatureRegistry()
        self.values: Dict[str, str] = {}
        self.session_overrides: Dict[str, Any] = {}
        self.load()

    def load(self) -> None:
        self.values = {}
        if not self.path.is_file():
            return
        try:
            for line in self.path.read_text(encoding="utf-8").splitlines():
                if "=" in line:
                    key, value = line.split("=", 1)
                    self.values[key.strip()] = value.strip()
        except OSError:
            return

    @property
    def profile(self) -> str:
        return PROFILE_NAMES.get(self.values.get("aiProfile", "assisted").casefold(), "assisted")

    @property
    def language(self) -> str:
        return LANGUAGE_NAMES.get(self.values.get("aiLanguage", "auto").casefold(), "auto")

    @property
    def diagnostics(self) -> str:
        explicit = self.values.get("aiDiagnostics")
        if explicit:
            return DIAGNOSTIC_NAMES.get(explicit.casefold(), "both")
        native = self.feature("native_diagnostics")
        ai = self.feature("ai_diagnostics")
        return "both" if native and ai else "native" if native else "ai" if ai else "off"

    def feature(self, key: str, flag_override: Any = None) -> bool:
        if flag_override is not None:
            parsed = self.parse_bool(flag_override)
            if parsed is not None:
                return parsed
        if key in self.session_overrides:
            return bool(self.session_overrides[key])
        config_key = CONFIG_KEYS.get(key)
        if config_key in self.values:
            parsed = self.parse_bool(self.values[config_key])
            if parsed is not None:
                return not parsed if key == "colors" else parsed
        defaults = PROFILE_DEFAULTS.get(self.profile, PROFILE_DEFAULTS["assisted"])
        if key in defaults:
            return bool(defaults[key])
        item = self.registry.get(key)
        return item.default_enabled if item else False

    def set_feature(self, key: str, value: Any, persistent: bool = True) -> bool:
        parsed = self.parse_bool(value)
        if parsed is None or not self.registry.get(key):
            return False
        if persistent:
            config_key = CONFIG_KEYS[key]
            self.values[config_key] = "0" if key == "colors" and parsed else (
                "1" if key == "colors" else ("1" if parsed else "0")
            )
            if key == "colors":
                self.values[config_key] = "0" if parsed else "1"
            self.save()
        else:
            self.session_overrides[key] = parsed
        return True

    def set_profile(self, value: str) -> Optional[str]:
        profile = PROFILE_NAMES.get(value.casefold())
        if not profile:
            return None
        self.values["aiProfile"] = profile
        for config_key in CONFIG_KEYS.values():
            if config_key not in {"aiTypingEffect", "aiSpinner", "aiEmoji", "noColor"}:
                self.values.pop(config_key, None)
        self.save()
        return profile

    def set_language(self, value: str) -> Optional[str]:
        language = LANGUAGE_NAMES.get(value.casefold())
        if not language:
            return None
        self.values["aiLanguage"] = language
        self.save()
        return language

    def set_diagnostics(self, value: str) -> Optional[str]:
        mode = DIAGNOSTIC_NAMES.get(value.casefold())
        if not mode:
            return None
        self.values["aiDiagnostics"] = mode
        self.values[CONFIG_KEYS["native_diagnostics"]] = "1" if mode in {"native", "both"} else "0"
        self.values[CONFIG_KEYS["ai_diagnostics"]] = "1" if mode in {"ai", "both"} else "0"
        self.save()
        return mode

    def save(self) -> None:
        try:
            self.path.parent.mkdir(parents=True, exist_ok=True)
            text = "".join(f"{key}={value}\n" for key, value in sorted(self.values.items()))
            temporary = self.path.with_suffix(self.path.suffix + ".tmp")
            temporary.write_text(text, encoding="utf-8")
            temporary.replace(self.path)
        except OSError:
            return

    @staticmethod
    def parse_bool(value: Any) -> Optional[bool]:
        normalized = str(value).strip().casefold()
        if normalized in BOOL_TRUE:
            return True
        if normalized in BOOL_FALSE:
            return False
        return None
