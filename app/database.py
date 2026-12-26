from __future__ import annotations

import os
import sqlite3
from contextlib import contextmanager
from typing import Iterator

from app.config import Settings


SCHEMA = """
CREATE TABLE IF NOT EXISTS users (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    username TEXT NOT NULL UNIQUE COLLATE NOCASE,
    password_hash TEXT NOT NULL,
    role TEXT NOT NULL CHECK (role IN ('admin', 'planner', 'viewer')),
    disabled INTEGER NOT NULL DEFAULT 0 CHECK (disabled IN (0, 1)),
    created_at TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS sessions (
    token_hash TEXT PRIMARY KEY,
    csrf_hash TEXT NOT NULL,
    user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
    expires_at INTEGER NOT NULL,
    created_at TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS sessions_user_idx ON sessions(user_id);
CREATE INDEX IF NOT EXISTS sessions_expiry_idx ON sessions(expires_at);
CREATE TABLE IF NOT EXISTS plans (
    id TEXT PRIMARY KEY,
    name TEXT NOT NULL,
    officers_path TEXT NOT NULL,
    demand_path TEXT NOT NULL,
    officer_count INTEGER NOT NULL,
    demand_rows INTEGER NOT NULL,
    created_by INTEGER NOT NULL REFERENCES users(id),
    created_at TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS plans_created_idx ON plans(created_at DESC);
CREATE TABLE IF NOT EXISTS allocation_runs (
    id TEXT PRIMARY KEY,
    plan_id TEXT NOT NULL REFERENCES plans(id) ON DELETE CASCADE,
    created_by INTEGER NOT NULL REFERENCES users(id),
    status TEXT NOT NULL CHECK (status IN ('completed', 'failed')),
    minimum_rest_hours REAL NOT NULL,
    assigned_count INTEGER NOT NULL DEFAULT 0,
    unfilled_slots INTEGER NOT NULL DEFAULT 0,
    output_dir TEXT NOT NULL,
    error_message TEXT,
    created_at TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS runs_plan_idx ON allocation_runs(plan_id, created_at DESC);
CREATE TABLE IF NOT EXISTS audit_events (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    actor_user_id INTEGER REFERENCES users(id),
    action TEXT NOT NULL,
    resource_type TEXT NOT NULL,
    resource_id TEXT NOT NULL,
    details_json TEXT NOT NULL DEFAULT '{}',
    created_at TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS audit_created_idx ON audit_events(created_at DESC);
CREATE TABLE IF NOT EXISTS login_attempts (
    identity_hash TEXT PRIMARY KEY,
    attempts INTEGER NOT NULL,
    window_started INTEGER NOT NULL,
    locked_until INTEGER NOT NULL DEFAULT 0
);
"""


@contextmanager
def connect(settings: Settings) -> Iterator[sqlite3.Connection]:
    settings.database_path.parent.mkdir(parents=True, exist_ok=True)
    connection = sqlite3.connect(settings.database_path, timeout=30)
    connection.row_factory = sqlite3.Row
    connection.execute("PRAGMA foreign_keys = ON")
    connection.execute("PRAGMA busy_timeout = 30000")
    try:
        yield connection
        connection.commit()
    except Exception:
        connection.rollback()
        raise
    finally:
        connection.close()


def initialize_database(settings: Settings, hash_password) -> None:
    # The app process keeps a restrictive umask for all subsequent uploads,
    # SQLite sidecars, and generated reports.
    os.umask(0o077)
    settings.data_dir.mkdir(parents=True, exist_ok=True, mode=0o700)
    settings.database_path.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
    os.chmod(settings.data_dir, 0o700)
    os.chmod(settings.database_path.parent, 0o700)
    with connect(settings) as connection:
        schema_version = connection.execute("PRAGMA user_version").fetchone()[0]
        if schema_version > 1:
            raise RuntimeError(
                f"Database schema version {schema_version} is newer than this application supports."
            )
        connection.execute("PRAGMA journal_mode = WAL")
        connection.executescript(SCHEMA)
        if schema_version < 1:
            connection.execute("PRAGMA user_version = 1")
        connection.execute("DELETE FROM sessions WHERE expires_at <= strftime('%s','now')")
        user_count = connection.execute("SELECT COUNT(*) FROM users").fetchone()[0]
        if user_count == 0:
            username = settings.bootstrap_admin_username
            password = settings.bootstrap_admin_password
            if not username or not password:
                raise RuntimeError(
                    "No application users exist. Set PRIME_BOOTSTRAP_ADMIN_USERNAME and "
                    "PRIME_BOOTSTRAP_ADMIN_PASSWORD for the first startup."
                )
            if (
                len(username) < 3 or len(username) > 80
                or not all(char.isascii() and (char.isalnum() or char in "_.-") for char in username)
                or len(password) < 12 or len(password) > 256
                or any(marker in password.casefold() for marker in ("replace-with", "change-me", "changeme", "example-password"))
            ):
                raise RuntimeError(
                    "Set a valid 3-80 character bootstrap username and a unique 12-256 character password; "
                    "placeholder credentials are not accepted."
                )
            from datetime import datetime, timezone
            connection.execute(
                "INSERT INTO users(username, password_hash, role, created_at) VALUES (?, ?, 'admin', ?)",
                (username, hash_password(password), datetime.now(timezone.utc).isoformat()),
            )
    if settings.database_path.exists():
        os.chmod(settings.database_path, 0o600)
