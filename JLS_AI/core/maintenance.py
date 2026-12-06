"""Conversation and inference cache maintenance; never remove credentials or model files."""

import gc
import uuid
from .settings import ensure_plain_path, atomic_write, settings_lock
from .conversations import Conversations


class Maintenance:
    def __init__(self, assistant):
        self.ai = assistant

    def info(self):
        info = self.ai.history.info()
        if (
            not self.ai.preferences.persist_history
            and (self.ai.directory / "conversations.sqlite3").exists()
        ):
            disk = Conversations(self.ai.directory)
            try:
                saved = disk.info()
                info = {key: info[key] + saved[key] for key in info}
            finally:
                disk.close()
        return {
            **info,
            "history_on_disk": self.ai.preferences.persist_history,
            "local_model_loaded": bool(
                self.ai._local_pool.active and self.ai._local_pool.active.process
            ),
            "provider_sessions": len(self.ai._chains),
        }

    def clear_current(self, session):
        if not session:
            raise ValueError("Use memory clear na conversa ou informe uma sessão.")
        self.ai.clear_session(session)
        if (
            not self.ai.preferences.persist_history
            and (self.ai.directory / "conversations.sqlite3").exists()
        ):
            disk = Conversations(self.ai.directory)
            try:
                disk.delete(session)
            finally:
                disk.close()

    def clear_history(self):
        removed = self.ai.history.clear_all()
        if (
            not self.ai.preferences.persist_history
            and (self.ai.directory / "conversations.sqlite3").exists()
        ):
            disk = Conversations(self.ai.directory)
            try:
                removed += disk.clear_all()
            finally:
                disk.close()
        return removed

    def clear_cache(self):
        path = self.ai.directory / "cache-revision"
        ensure_plain_path(path)
        with settings_lock(path):
            atomic_write(path, uuid.uuid4().hex)
        self.ai.refresh_cache()
        gc.collect()
        return "Cache limpo. Modelo local liberado nesta sessão; outros workers atualizam no próximo pedido."
