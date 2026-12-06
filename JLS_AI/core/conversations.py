"""Bounded, transactional conversations across short-lived Python processes."""

from __future__ import annotations

import json
import sqlite3
import time
import uuid
from contextlib import contextmanager
from pathlib import Path

from .settings import ensure_plain_path


class HistoryCache:
    """Settings UI adapter over the actual bounded conversation store."""

    def __init__(self, settings):
        self.directory = settings.path.parent / "ai-v2"

    def cache_info(self):
        store = Conversations(self.directory)
        try:
            path = self.directory / "conversations.sqlite3"
            return {
                "files": len(store.list()),
                "bytes": path.stat().st_size,
                "errors": 0,
            }
        finally:
            store.close()

    def clear_all(self):
        store = Conversations(self.directory)
        try:
            return store.clear_all()
        finally:
            store.close()


class Conversations:
    def __init__(self, directory: Path, persist=True):
        path = directory / "conversations.sqlite3"
        if persist:
            for candidate in (path, Path(str(path) + "-wal"), Path(str(path) + "-shm")):
                ensure_plain_path(candidate)
            directory.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(str(path) if persist else ":memory:", timeout=2)
        self.db.execute("PRAGMA foreign_keys=ON")
        self.db.execute(
            "CREATE TABLE IF NOT EXISTS conversations (id TEXT PRIMARY KEY, title TEXT NOT NULL, updated REAL NOT NULL, messages TEXT NOT NULL)"
        )
        self.db.execute(
            "CREATE TABLE IF NOT EXISTS leases (id TEXT PRIMARY KEY, token TEXT NOT NULL, expires REAL NOT NULL)"
        )
        with self.db:
            self.db.execute(
                "DELETE FROM conversations WHERE updated < ?",
                (time.time() - 7 * 86400,),
            )

    @contextmanager
    def generation(self, session):
        token = uuid.uuid4().hex
        try:
            with self.db:
                self.db.execute("DELETE FROM leases WHERE expires < ?", (time.time(),))
                self.db.execute(
                    "INSERT INTO leases VALUES (?, ?, ?)",
                    (session, token, time.time() + 320),
                )
        except sqlite3.IntegrityError:
            raise ValueError("Essa conversa já tem uma geração em andamento.") from None
        try:
            yield
        finally:
            with self.db:
                self.db.execute(
                    "DELETE FROM leases WHERE id=? AND token=?", (session, token)
                )

    def close(self):
        self.db.close()

    @staticmethod
    def validate_messages(messages):
        if not isinstance(messages, list) or len(messages) > 120:
            raise ValueError("Histórico deve conter no máximo 120 mensagens.")
        for message in messages:
            if not isinstance(message, dict) or set(message) - {
                "role",
                "content",
                "partial",
            }:
                raise ValueError("Mensagem de histórico inválida.")
            if message.get("role") not in {"user", "assistant"} or not isinstance(
                message.get("content"), str
            ):
                raise ValueError("Papel ou conteúdo inválido.")
            if (
                len(message["content"]) > 128000
                or type(message.get("partial", False)) is not bool
            ):
                raise ValueError("Mensagem excedeu o limite.")
        if len(json.dumps(messages).encode("utf-8")) > 512000:
            raise ValueError("Conversa excedeu 500 KiB.")
        return messages

    def get(self, session):
        row = self.db.execute(
            "SELECT messages FROM conversations WHERE id=?", (session,)
        ).fetchone()
        return self.validate_messages(json.loads(row[0])) if row else []

    def save(self, session, messages, title=None):
        if not isinstance(session, str) or not 1 <= len(session) <= 120:
            raise ValueError("Identificador de conversa inválido.")
        self.validate_messages(messages)
        if title is not None and (
            not isinstance(title, str) or not 1 <= len(title) <= 110
        ):
            raise ValueError("Título inválido.")
        title = title or next(
            (m["content"][:70] for m in messages if m["role"] == "user"),
            "Nova conversa",
        )
        with self.db:
            if (
                self.db.execute("SELECT count(*) FROM conversations").fetchone()[0]
                >= 45
            ):
                if not self.db.execute(
                    "SELECT 1 FROM conversations WHERE id=?", (session,)
                ).fetchone():
                    raise ValueError(
                        "Limite de 45 conversas atingido; exporte ou exclua uma conversa."
                    )
            self.db.execute(
                "INSERT INTO conversations VALUES (?, ?, ?, ?) ON CONFLICT(id) DO UPDATE SET updated=excluded.updated, messages=excluded.messages",
                (session, title, time.time(), json.dumps(messages, ensure_ascii=False)),
            )

    def list(self, search=""):
        rows = self.db.execute(
            "SELECT id,title,updated FROM conversations ORDER BY updated DESC"
        ).fetchall()
        return [
            dict(zip(("id", "title", "updated"), row))
            for row in rows
            if search.casefold() in row[1].casefold()
        ]

    def rename(self, session, title):
        if not isinstance(title, str) or not 1 <= len(title.strip()) <= 110:
            raise ValueError("Título inválido.")
        with self.db:
            self.db.execute(
                "UPDATE conversations SET title=? WHERE id=?", (title.strip(), session)
            )

    def delete(self, session):
        with self.db:
            if self.db.execute("SELECT 1 FROM leases WHERE id=? AND expires>?",(session,time.time())).fetchone():
                raise ValueError("Essa conversa tem uma resposta em andamento. Aguarde para limpar.")
            self.db.execute("DELETE FROM conversations WHERE id=?", (session,))

    def clear_all(self):
        with self.db:
            self.db.execute("DELETE FROM leases WHERE expires < ?",(time.time(),))
            if self.db.execute("SELECT count(*) FROM leases").fetchone()[0]:
                raise ValueError("Há uma resposta em andamento. Aguarde antes de limpar o histórico.")
            count=self.db.execute("SELECT count(*) FROM conversations").fetchone()[0]
            self.db.execute("DELETE FROM conversations")
        return count

    def info(self):
        rows=self.db.execute("SELECT messages FROM conversations").fetchall()
        return {"conversations":len(rows),"messages":sum(len(json.loads(r[0])) for r in rows)}

    def export(self, session):
        return {"schema": 1, "messages": self.get(session)}

    def import_document(self, document):
        if (
            not isinstance(document, dict)
            or set(document) != {"schema", "messages"}
            or document["schema"] != 1
        ):
            raise ValueError("Formato de importação inválido.")
        session = uuid.uuid4().hex
        self.save(session, self.validate_messages(document["messages"]))
        return session
