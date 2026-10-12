"""Workspace-scoped authorization. Autonomy never overrides this boundary."""

from __future__ import annotations

from .settings import SettingsManager


class PermissionManager:
    def __init__(self, settings: SettingsManager):
        self.settings = settings

    def require(self, operation: str) -> None:
        value = self.settings.get(operation)
        if value != "allow":
            if self.settings.language == "en-US":
                state = "denied" if value == "deny" else "awaiting approval"
                raise PermissionError(f"Permission {operation}: {state}. Open jls config > Permissions and approve this workspace explicitly. Nothing was executed.")
            state = "negada" if value == "deny" else "aguardando autorização"
            raise PermissionError(
                f"Permissão {operation}: {state}. Abra jls config > Permissões "
                "e autorize este workspace explicitamente. Nenhuma ação foi executada."
            )

    def status(self) -> dict[str, str]:
        return {key: self.settings.get(key) for key in ("read_file", "execute")}
