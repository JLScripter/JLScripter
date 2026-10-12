"""Configuração central compartilhada com o ConfigManager do JLShell."""

from __future__ import annotations

import hashlib
import json
import os
import tempfile
import time
from contextlib import contextmanager
from pathlib import Path
from typing import Any, Dict, Optional

from .features import FeatureRegistry
from .settings_schema import BY_KEY, SETTINGS, SettingDefinition

BOOL_TRUE = {"1", "true", "on", "ligar", "ligado", "ativa", "ativo", "yes", "sim"}
BOOL_FALSE = {
    "0",
    "false",
    "off",
    "desligar",
    "desligado",
    "inativa",
    "inativo",
    "no",
    "nao",
    "não",
}
PROFILE_NAMES = {
    "basic": "basic",
    "basico": "basic",
    "básico": "basic",
    "assisted": "assisted",
    "assistido": "assisted",
    "advanced": "advanced",
    "avancado": "advanced",
    "avançado": "advanced",
    "developer": "developer",
    "desenvolvedor": "developer",
    "custom": "custom",
    "personalizado": "custom",
}
LANGUAGE_NAMES = {
    "auto": "auto",
    "automatico": "auto",
    "automático": "auto",
    "pt": "pt-BR",
    "pt-br": "pt-BR",
    "portugues": "pt-BR",
    "português": "pt-BR",
    "en": "en-US",
    "en-us": "en-US",
    "english": "en-US",
    "ingles": "en-US",
    "inglês": "en-US",
}
DIAGNOSTIC_NAMES = {
    "off": "off",
    "desligado": "off",
    "native": "native",
    "nativo": "native",
    "ai": "ai",
    "ia": "ai",
    "both": "both",
    "ambos": "both",
}


PROFILE_DEFAULTS: Dict[str, Dict[str, Any]] = {
    "basic": {
        "agent_enabled": True,
        "native_diagnostics": True,
        "ai_diagnostics": False,
        "debug": False,
        "watch": False,
        "notifications": False,
        "suggestions": False,
        "auto_explain": False,
        "auto_fix": False,
        "context_memory": True,
        "entity_memory": False,
        "rule_inspector": False,
    },
    "assisted": {
        "agent_enabled": True,
        "native_diagnostics": True,
        "ai_diagnostics": True,
        "debug": False,
        "watch": False,
        "notifications": False,
        "suggestions": True,
        "auto_explain": True,
        "auto_fix": False,
        "context_memory": True,
        "entity_memory": True,
        "rule_inspector": False,
    },
    "advanced": {
        "agent_enabled": True,
        "native_diagnostics": True,
        "ai_diagnostics": True,
        "debug": False,
        "watch": False,
        "notifications": False,
        "suggestions": True,
        "auto_explain": True,
        "auto_fix": False,
        "context_memory": True,
        "entity_memory": True,
        "rule_inspector": True,
    },
    "developer": {
        "agent_enabled": True,
        "native_diagnostics": True,
        "ai_diagnostics": True,
        "debug": True,
        "watch": False,
        "notifications": False,
        "suggestions": True,
        "auto_explain": True,
        "auto_fix": False,
        "context_memory": True,
        "entity_memory": True,
        "rule_inspector": True,
    },
}


CONFIG_KEYS = {
    "agent_enabled": "aiAgentEnabled",
    "native_diagnostics": "aiNativeDiagnostics",
    "ai_diagnostics": "aiDiagnosticsEnabled",
    "typing_effect": "aiTypingEffect",
    "spinner": "aiSpinner",
    "emoji": "aiEmoji",
    "colors": "noColor",
    "debug": "aiDebug",
    "watch": "aiWatch",
    "watch_code": "aiWatchCode",
    "watch_terminal": "aiWatchTerminal",
    "watch_errors": "aiWatchErrors",
    "watch_tests": "aiWatchTests",
    "watch_files": "aiWatchFiles",
    "notifications": "aiNotifications",
    "notify_errors": "aiNotifyErrors",
    "suggestions": "aiSuggestions",
    "auto_explain": "aiAutoExplain",
    "auto_fix": "aiAutoFix",
    "context_memory": "aiContextMemory",
    "entity_memory": "aiEntityMemory",
    "avoid_repetition": "aiAvoidRepetition",
    "acknowledgement_detection": "aiAcknowledge",
    "follow_up_detection": "aiFollowUp",
    "rule_inspector": "aiRuleInspector",
    "verbose": "aiVerbose",
}


def ensure_plain_path(path: Path) -> None:
    """Reject symbolic links and Windows junctions before reading/writing settings."""
    absolute = Path(os.path.abspath(path))
    for part in (absolute, *absolute.parents):
        try:
            attributes = part.lstat()
        except FileNotFoundError:
            continue
        if part.is_symlink() or getattr(attributes, "st_file_attributes", 0) & 0x400:
            raise PermissionError(
                "Links/reparse points não são permitidos na configuração da JLS AI."
            )


@contextmanager
def settings_lock(path: Path):
    ensure_plain_path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    lock = Path(str(path) + ".lock")
    deadline = time.monotonic() + 2
    while True:
        try:
            descriptor = os.open(lock, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
            break
        except FileExistsError:
            if time.monotonic() >= deadline:
                raise OSError(
                    "Configuração ocupada; tente novamente. Nenhum valor foi salvo."
                )
            time.sleep(0.02)
    try:
        os.close(descriptor)
        yield
    finally:
        lock.unlink()


def atomic_write(path: Path, text: str) -> None:
    ensure_plain_path(path)
    descriptor, name = tempfile.mkstemp(
        prefix=path.name + ".", suffix=".tmp", dir=path.parent
    )
    temporary = Path(name)
    try:
        with os.fdopen(descriptor, "w", encoding="utf-8", newline="\n") as stream:
            stream.write(text)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temporary, path)
    finally:
        temporary.unlink(missing_ok=True)


class SettingsManager:
    def __init__(
        self,
        path: Optional[Path] = None,
        registry: Optional[FeatureRegistry] = None,
        workspace_root: Optional[Path] = None,
    ):
        configured = os.environ.get("JLS_CONFIG_PATH") or os.environ.get(
            "JLS_AI_SETTINGS_PATH"
        )
        self.path = Path(
            path
            or (Path(configured) if configured else Path.home() / ".jls" / "config.txt")
        ).absolute()
        self.workspace_root = (
            workspace_root or self.find_workspace(Path.cwd())
        ).resolve()
        self.workspace_id = hashlib.sha256(
            os.path.normcase(str(self.workspace_root)).encode("utf-8")
        ).hexdigest()[:24]
        self.project_path = self.workspace_root / ".jls" / "ai" / "settings.json"
        self.registry = registry or FeatureRegistry()
        self.values: Dict[str, str] = {}
        self.session_overrides: Dict[str, Any] = {}
        self.temporary_overrides: Dict[str, Any] = {}
        self.project_values: Dict[str, Any] = {}
        self.issues: list[str] = []
        self._baseline: Dict[str, str] = {}
        self.load()

    @staticmethod
    def find_workspace(near: Path) -> Path:
        for parent in (near, *near.parents):
            if (
                (parent / "jls.json").is_file()
                or (parent / "jls.project").is_file()
                or (parent / ".git").is_dir()
            ):
                return parent
        return near

    @staticmethod
    def _read_global(path: Path) -> Dict[str, str]:
        ensure_plain_path(path)
        if not path.exists():
            return {}
        if path.stat().st_size > 256 * 1024:
            raise ValueError("Arquivo de configuração excede 256 KiB.")
        values = {}
        for line in path.read_text(encoding="utf-8-sig").splitlines():
            if "=" in line and not line.lstrip().startswith("#"):
                key, value = line.split("=", 1)
                values[key.strip()] = value.strip()
        return values

    def load(self) -> None:
        self.values = {}
        self.project_values = {}
        self.issues.clear()
        try:
            self.values = self._read_global(self.path)
            ensure_plain_path(self.project_path)
            if self.project_path.exists():
                if self.project_path.stat().st_size > 64 * 1024:
                    raise ValueError("Configuração do projeto excede 64 KiB.")
                document = json.loads(self.project_path.read_text(encoding="utf-8-sig"))
                if (
                    not isinstance(document, dict)
                    or document.get("schema") != 1
                    or not isinstance(document.get("settings"), dict)
                ):
                    raise ValueError(
                        "Configuração do projeto inválida (schema 1 requerido)."
                    )
                for key, value in document["settings"].items():
                    item = BY_KEY.get(key)
                    if item and not item.global_only:
                        try:
                            parsed = item.validate(value)
                            if item.kind == "Permission" and parsed == "allow":
                                raise ValueError(
                                    "Projeto não pode conceder permissões."
                                )
                            self.project_values[key] = parsed
                        except ValueError as error:
                            self.issues.append(f"{key}: {error}")
        except (OSError, ValueError, UnicodeError) as error:
            self.issues.append(str(error))
        self._baseline = self.values.copy()

    def storage_key(self, item: SettingDefinition) -> str:
        return (
            item.storage + "." + self.workspace_id
            if item.kind == "Permission"
            else item.storage
        )

    def effective(self, key: str) -> tuple[Any, str]:
        item = BY_KEY[key]
        for source, values in (
            ("override", self.temporary_overrides),
            ("session", self.session_overrides),
            ("project", self.project_values),
        ):
            if key in values:
                return item.validate(values[key]), source
        raw = self.values.get(self.storage_key(item))
        if raw is not None:
            if key == "profile":
                raw = PROFILE_NAMES.get(raw.casefold(), raw)
            elif key == "language":
                raw = LANGUAGE_NAMES.get(raw.casefold(), raw)
            try:
                value = item.validate(raw)
                return (not value if key == "colors" else value), "global"
            except ValueError:
                pass
        if item.kind == "Toggle" and key in PROFILE_DEFAULTS.get(self.profile, {}):
            return PROFILE_DEFAULTS[self.profile][key], "default"
        return item.default, "default"

    def get(self, key: str) -> Any:
        return self.effective(key)[0]

    def set(
        self, key: str, value: Any, scope: str = "global", *, confirmed: bool = False
    ) -> None:
        item = BY_KEY.get(key)
        if item is None:
            raise ValueError("Opção desconhecida.")
        parsed = item.validate(value)
        if scope not in {"global", "project", "session", "override"}:
            raise ValueError("Escopo inválido.")
        if item.global_only and scope != "global":
            raise ValueError(
                "Esta opção pertence ao terminal global; use escopo global."
            )
        if item.kind == "Permission":
            if scope == "project" and parsed == "allow":
                raise PermissionError(
                    "Um arquivo de projeto não pode autorizar acesso. Use global ou sessão, com confirmação."
                )
            if parsed == "allow" and not confirmed:
                raise PermissionError(
                    "Autorizar exige confirmação explícita para este workspace."
                )
        if scope == "global":
            old = self.values.copy()
            self.values[self.storage_key(item)] = (
                str(int(not parsed if key == "colors" else parsed))
                if isinstance(parsed, bool)
                else parsed
            )
            try:
                self.save()
            except (OSError, ValueError):
                self.values = old
                raise
        elif scope == "project":
            with settings_lock(self.project_path):
                current = {}
                if self.project_path.exists():
                    document = json.loads(self.project_path.read_text(encoding="utf-8"))
                    current = document["settings"]
                current[key] = parsed
                atomic_write(
                    self.project_path,
                    json.dumps(
                        {"schema": 1, "settings": current}, ensure_ascii=False, indent=2
                    )
                    + "\n",
                )
            self.load()
        else:
            target = (
                self.session_overrides
                if scope == "session"
                else self.temporary_overrides
            )
            target[key] = parsed

    def export_file(self, path: Path) -> None:
        if path.exists():
            raise FileExistsError("Exportação não sobrescreve arquivos existentes.")
        # An allowlist: never export legacy endpoints, tokens, code, paths or grants.
        values = {
            item.key: self.get(item.key)
            for item in SETTINGS
            if item.kind != "Permission"
        }
        with settings_lock(path):
            if path.exists():
                raise FileExistsError("Destino já existe.")
            atomic_write(
                path,
                json.dumps(
                    {"schema": 1, "settings": values}, ensure_ascii=False, indent=2
                )
                + "\n",
            )

    def import_file(self, path: Path, scope: str, *, confirmed: bool = False) -> None:
        if not confirmed:
            raise PermissionError("Importar exige confirmação.")
        ensure_plain_path(path)
        if path.stat().st_size > 64 * 1024:
            raise ValueError("Importação excede 64 KiB.")
        doc = json.loads(path.read_text(encoding="utf-8-sig"))
        if (
            not isinstance(doc, dict)
            or doc.get("schema") != 1
            or not isinstance(doc.get("settings"), dict)
        ):
            raise ValueError("Formato de importação inválido.")
        validated = {}
        for key, value in doc["settings"].items():
            item = BY_KEY.get(key)
            if item is None or item.kind == "Permission":
                raise ValueError(
                    "Importação não pode conter opções desconhecidas ou permissões."
                )
            if item.global_only and scope != "global":
                raise ValueError("Importação contém opções globais; selecione global.")
            validated[key] = item.validate(value)
        if scope != "global":
            raise ValueError("Importação V1 somente para escopo global.")
        old = self.values.copy()
        try:
            for key, value in validated.items():
                item = BY_KEY[key]
                self.values[item.storage] = (
                    str(int(not value if key == "colors" else value))
                    if isinstance(value, bool)
                    else value
                )
            self.save()
        except (OSError, ValueError):
            self.values = old
            raise

    def reset(self, scope: str, *, confirmed: bool = False) -> None:
        if not confirmed:
            raise PermissionError("Reset exige confirmação.")
        if scope == "session":
            self.session_overrides.clear()
            self.temporary_overrides.clear()
            return
        if scope == "project":
            with settings_lock(self.project_path):
                atomic_write(self.project_path, '{"schema":1,"settings":{}}\n')
            self.project_values.clear()
            return
        if scope != "global":
            raise ValueError("Escopo inválido.")
        old = self.values.copy()
        for item in SETTINGS:
            self.values.pop(self.storage_key(item), None)
        try:
            self.save()
        except (OSError, ValueError):
            self.values = old
            raise

    @property
    def profile(self) -> str:
        return self.get("profile")

    @property
    def language(self) -> str:
        return self.get("language")

    @property
    def diagnostics(self) -> str:
        explicit = self.values.get("aiDiagnostics")
        if explicit:
            return DIAGNOSTIC_NAMES.get(explicit.casefold(), "both")
        native = self.feature("native_diagnostics")
        ai = self.feature("ai_diagnostics")
        return (
            "both" if native and ai else "native" if native else "ai" if ai else "off"
        )

    def feature(self, key: str, flag_override: Any = None) -> bool:
        # No native watcher/apply system exists yet. Legacy flags cannot simulate one.
        if key in {"watch", "auto_fix"}:
            return False
        if flag_override is not None:
            parsed = self.parse_bool(flag_override)
            if parsed is not None:
                return parsed
        if key in BY_KEY:
            return bool(self.get(key))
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
        if key in {"watch", "auto_fix"} and parsed:
            raise ValueError(
                "Watcher/correção automática ainda não implementados; nenhuma observação ou alteração foi ativada."
            )
        if key in BY_KEY:
            self.set(key, parsed, "global" if persistent else "session")
            return True
        if persistent:
            previous = self.values.copy()
            config_key = CONFIG_KEYS[key]
            self.values[config_key] = (
                "0"
                if key == "colors" and parsed
                else ("1" if key == "colors" else ("1" if parsed else "0"))
            )
            if key == "colors":
                self.values[config_key] = "0" if parsed else "1"
            try:
                self.save()
            except (OSError, ValueError):
                self.values = previous
                raise
        else:
            self.session_overrides[key] = parsed
        return True

    def set_profile(self, value: str) -> Optional[str]:
        profile = PROFILE_NAMES.get(value.casefold())
        if not profile:
            return None
        self.set("profile", profile)
        return profile

    def set_language(self, value: str) -> Optional[str]:
        language = LANGUAGE_NAMES.get(value.casefold())
        if not language:
            return None
        self.set("language", language)
        return language

    def set_diagnostics(self, value: str) -> Optional[str]:
        mode = DIAGNOSTIC_NAMES.get(value.casefold())
        if not mode:
            return None
        previous = self.values.copy()
        self.values["aiDiagnostics"] = mode
        self.values[CONFIG_KEYS["native_diagnostics"]] = (
            "1" if mode in {"native", "both"} else "0"
        )
        self.values[CONFIG_KEYS["ai_diagnostics"]] = (
            "1" if mode in {"ai", "both"} else "0"
        )
        try:
            self.save()
        except (OSError, ValueError):
            self.values = previous
            raise
        return mode

    def save(self) -> None:
        with settings_lock(self.path):
            current = self._read_global(self.path)
            for key in self._baseline.keys() - self.values.keys():
                current.pop(key, None)
            for key, value in self.values.items():
                if key not in self._baseline or value != self._baseline[key]:
                    if any(c in key + value for c in "\r\n\0"):
                        raise ValueError("Valor de configuração inválido.")
                    current[key] = value
            text = "".join(f"{key}={value}\n" for key, value in sorted(current.items()))
            atomic_write(self.path, text)
            self.values = current
            self._baseline = current.copy()

    @staticmethod
    def parse_bool(value: Any) -> Optional[bool]:
        normalized = str(value).strip().casefold()
        if normalized in BOOL_TRUE:
            return True
        if normalized in BOOL_FALSE:
            return False
        return None
