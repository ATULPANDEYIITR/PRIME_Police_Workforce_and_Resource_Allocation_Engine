from __future__ import annotations

import os
import sys
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class Settings:
    data_dir: Path
    database_path: Path
    engine_path: Path
    secret_key: str
    bootstrap_admin_username: str = ""
    bootstrap_admin_password: str = ""
    secure_cookie: bool = True
    max_upload_bytes: int = 25 * 1024 * 1024
    session_ttl_seconds: int = 8 * 60 * 60
    allocation_timeout_seconds: int = 180
    max_concurrent_engine_processes: int = 2

    @classmethod
    def from_env(cls) -> "Settings":
        root = Path(__file__).resolve().parents[1]
        data_dir = Path(os.getenv("PRIME_DATA_DIR", str(root / "var"))).expanduser().resolve()
        default_engine = root / "build" / ("prime.exe" if sys.platform == "win32" else "prime")
        engine_path = Path(os.getenv("PRIME_EXECUTABLE", str(default_engine))).expanduser().resolve()
        secret_key = os.getenv("PRIME_SECRET_KEY", "")
        if len(secret_key.encode("utf-8")) < 32:
            raise RuntimeError("PRIME_SECRET_KEY must contain at least 32 bytes; generate a unique random secret.")
        if any(marker in secret_key.casefold() for marker in ("replace-with", "change-me", "changeme", "example-secret")):
            raise RuntimeError("PRIME_SECRET_KEY still contains a placeholder. Generate a unique random secret.")
        try:
            max_upload = int(os.getenv("PRIME_MAX_UPLOAD_BYTES", str(25 * 1024 * 1024)))
            session_ttl = int(os.getenv("PRIME_SESSION_TTL_SECONDS", str(8 * 60 * 60)))
            allocation_timeout = int(os.getenv("PRIME_ALLOCATION_TIMEOUT_SECONDS", "180"))
            max_concurrent_engine = int(os.getenv("PRIME_MAX_CONCURRENT_ENGINE_PROCESSES", "2"))
        except ValueError as exc:
            raise RuntimeError("PRIME upload, session, and timeout settings must be integers.") from exc
        if not 1024 <= max_upload <= 100 * 1024 * 1024:
            raise RuntimeError("PRIME_MAX_UPLOAD_BYTES must be between 1 KiB and 100 MiB.")
        if not 300 <= session_ttl <= 24 * 60 * 60:
            raise RuntimeError("PRIME_SESSION_TTL_SECONDS must be between 300 and 86400.")
        if not 5 <= allocation_timeout <= 1800:
            raise RuntimeError("PRIME_ALLOCATION_TIMEOUT_SECONDS must be between 5 and 1800.")
        if not 1 <= max_concurrent_engine <= 8:
            raise RuntimeError("PRIME_MAX_CONCURRENT_ENGINE_PROCESSES must be between 1 and 8.")
        secure_raw = os.getenv("PRIME_SECURE_COOKIE", "true").strip().lower()
        if secure_raw in {"1", "true", "yes"}:
            secure_cookie = True
        elif secure_raw in {"0", "false", "no"}:
            secure_cookie = False
        else:
            raise RuntimeError("PRIME_SECURE_COOKIE must be true or false.")
        return cls(
            data_dir=data_dir,
            database_path=Path(os.getenv("PRIME_DB_PATH", str(data_dir / "prime.sqlite3"))).expanduser().resolve(),
            engine_path=engine_path,
            secret_key=secret_key,
            bootstrap_admin_username=os.getenv("PRIME_BOOTSTRAP_ADMIN_USERNAME", "").strip(),
            bootstrap_admin_password=os.getenv("PRIME_BOOTSTRAP_ADMIN_PASSWORD", ""),
            secure_cookie=secure_cookie,
            max_upload_bytes=max_upload,
            session_ttl_seconds=session_ttl,
            allocation_timeout_seconds=allocation_timeout,
            max_concurrent_engine_processes=max_concurrent_engine,
        )
