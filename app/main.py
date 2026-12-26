from __future__ import annotations

import csv
import hashlib
import hmac
import json
import shutil
import subprocess
import threading
import time
import uuid
from contextlib import asynccontextmanager
from datetime import datetime, timezone
from pathlib import Path
from typing import Literal

from fastapi import Depends, FastAPI, File, Form, HTTPException, Request, UploadFile
from fastapi.responses import FileResponse, JSONResponse
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel, Field

from app.config import Settings
from app.database import connect, initialize_database
from app.observability import configure_logging
from app.security import hash_client_identity, hash_password, new_token, token_hash, verify_password


SESSION_COOKIE = "prime_session"
CSRF_COOKIE = "prime_csrf"
_DUMMY_PASSWORD_HASH = hash_password("PRIME-Dummy-Password-For-Timing-Only")


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat()


def public_user(row: dict) -> dict:
    return {"id": row["id"], "username": row["username"], "role": row["role"]}


def audit(connection, actor_id: int, action: str, resource_type: str,
          resource_id: str, details: dict | None = None) -> None:
    connection.execute(
        """INSERT INTO audit_events(actor_user_id, action, resource_type, resource_id,
           details_json, created_at) VALUES (?, ?, ?, ?, ?, ?)""",
        (actor_id, action, resource_type, resource_id,
         json.dumps(details or {}, separators=(",", ":"), sort_keys=True), utc_now()),
    )


def count_csv_rows(path: Path) -> int:
    with path.open("r", encoding="utf-8-sig", newline="") as handle:
        return sum(1 for _ in csv.DictReader(handle))


def count_unfilled_slots(path: Path) -> int:
    with path.open("r", encoding="utf-8-sig", newline="") as handle:
        return sum(int(row["remaining_count"]) for row in csv.DictReader(handle))


class LoginPayload(BaseModel):
    username: str = Field(min_length=1, max_length=80)
    password: str = Field(min_length=1, max_length=256)


class PasswordChangePayload(BaseModel):
    current_password: str = Field(min_length=1, max_length=256)
    new_password: str = Field(min_length=12, max_length=256)


class UserCreatePayload(BaseModel):
    username: str = Field(min_length=3, max_length=80, pattern=r"^[A-Za-z0-9_.-]+$")
    password: str = Field(min_length=12, max_length=256)
    role: Literal["admin", "planner", "viewer"]


class UserDisablePayload(BaseModel):
    disabled: bool


class AllocationPayload(BaseModel):
    minimum_rest_hours: float = Field(default=0.0, ge=0.0, le=168.0, allow_inf_nan=False)


def create_app(settings: Settings | None = None) -> FastAPI:
    config = settings or Settings.from_env()
    logger = configure_logging()
    engine_slots = threading.BoundedSemaphore(config.max_concurrent_engine_processes)

    @asynccontextmanager
    async def lifespan(application: FastAPI):
        config.data_dir.mkdir(parents=True, exist_ok=True)
        initialize_database(config, hash_password)
        (config.data_dir / "plans").mkdir(parents=True, exist_ok=True, mode=0o700)
        import os
        os.chmod(config.data_dir / "plans", 0o700)
        yield

    application = FastAPI(
        title="PRIME Workforce Planning",
        version="1.1.0",
        description=(
            "Secure, local-first workforce planning interface for the PRIME C++ allocation engine. "
            "Outputs are recommendations and require authorized human review."
        ),
        docs_url="/api/docs",
        redoc_url=None,
        openapi_url="/api/openapi.json",
        lifespan=lifespan,
    )
    application.state.settings = config
    static_dir = Path(__file__).resolve().parent / "static"
    application.mount("/assets", StaticFiles(directory=static_dir), name="assets")

    @application.middleware("http")
    async def security_headers(request: Request, call_next):
        request_id = uuid.uuid4().hex
        request.state.request_id = request_id
        started_at = time.monotonic()
        content_length = request.headers.get("content-length")
        if request.url.path == "/api/v1/plans" and content_length:
            try:
                if int(content_length) > (config.max_upload_bytes * 2 + 1_000_000):
                    response = JSONResponse(
                        status_code=413, content={"detail": "Upload request exceeds the configured size limit."}
                    )
                else:
                    response = None
            except ValueError:
                response = JSONResponse(
                    status_code=400, content={"detail": "Invalid Content-Length header."}
                )
        else:
            response = None
        try:
            if response is None:
                response = await call_next(request)
        except Exception:
            logger.exception(
                "http.request_failed",
                extra={"request_id": request_id, "method": request.method, "path": request.url.path},
            )
            raise

        response.headers["X-Request-ID"] = request_id
        response.headers["X-Content-Type-Options"] = "nosniff"
        response.headers["X-Frame-Options"] = "DENY"
        response.headers["Referrer-Policy"] = "no-referrer"
        response.headers["Permissions-Policy"] = "camera=(), microphone=(), geolocation=()"
        response.headers["Content-Security-Policy"] = (
            "default-src 'self'; script-src 'self'; style-src 'self'; img-src 'self' data:; "
            "object-src 'none'; base-uri 'self'; frame-ancestors 'none'; form-action 'self'"
        )
        if request.url.path.startswith("/api/") or request.url.path in {"/", "/index.html"}:
            response.headers["Cache-Control"] = "no-store"
        logger.info(
            "http.request",
            extra={
                "request_id": request_id,
                "method": request.method,
                "path": request.url.path,
                "status_code": response.status_code,
                "duration_ms": round((time.monotonic() - started_at) * 1000, 2),
            },
        )
        return response

    def current_user(request: Request) -> dict:
        token = request.cookies.get(SESSION_COOKIE, "")
        if not token or len(token) > 256:
            raise HTTPException(status_code=401, detail="Authentication required.")
        now = int(time.time())
        with connect(config) as connection:
            row = connection.execute(
                """SELECT u.id, u.username, u.role, u.disabled, s.token_hash, s.csrf_hash,
                          s.expires_at
                   FROM sessions s JOIN users u ON u.id = s.user_id
                   WHERE s.token_hash = ?""",
                (token_hash(token),),
            ).fetchone()
            if row is None or row["expires_at"] <= now or row["disabled"]:
                connection.execute("DELETE FROM sessions WHERE token_hash = ?", (token_hash(token),))
                raise HTTPException(status_code=401, detail="Session expired. Sign in again.")
            return dict(row)

    def require_roles(*roles: str):
        def dependency(user: dict = Depends(current_user)) -> dict:
            if user["role"] not in roles:
                raise HTTPException(status_code=403, detail="Your account is not permitted to perform this action.")
            return user
        return dependency

    def require_csrf(request: Request, user: dict = Depends(current_user)) -> None:
        supplied = request.headers.get("x-csrf-token", "")
        cookie = request.cookies.get(CSRF_COOKIE, "")
        if not supplied or not cookie or not hmac.compare_digest(supplied, cookie):
            raise HTTPException(status_code=403, detail="CSRF token is missing or invalid.")
        if not hmac.compare_digest(hashlib.sha256(supplied.encode("utf-8")).hexdigest(), user["csrf_hash"]):
            raise HTTPException(status_code=403, detail="CSRF token is missing or invalid.")

    def run_engine(arguments: list[str], timeout: int = 60) -> subprocess.CompletedProcess:
        operation = arguments[0] if arguments else "unknown"
        if not config.engine_path.is_file():
            logger.error("prime.engine_missing", extra={"operation": operation})
            raise HTTPException(status_code=503, detail="PRIME engine executable is unavailable. Build the application first.")
        if not engine_slots.acquire(timeout=5):
            logger.warning("prime.engine_capacity_reached", extra={"operation": operation})
            raise HTTPException(status_code=503, detail="PRIME is processing other plans. Retry shortly.")
        started_at = time.monotonic()
        try:
            try:
                result = subprocess.run(
                    [str(config.engine_path), *arguments],
                    capture_output=True,
                    text=True,
                    encoding="utf-8",
                    errors="replace",
                    timeout=timeout,
                    check=False,
                    shell=False,
                )
            except subprocess.TimeoutExpired as exc:
                logger.warning(
                    "prime.engine_timeout",
                    extra={"operation": operation, "elapsed_ms": round((time.monotonic() - started_at) * 1000, 2)},
                )
                raise HTTPException(status_code=504, detail="PRIME engine exceeded its execution time limit.") from exc
            except OSError as exc:
                logger.error("prime.engine_start_failed", extra={"operation": operation})
                raise HTTPException(status_code=503, detail="PRIME engine could not be started.") from exc
            elapsed_ms = round((time.monotonic() - started_at) * 1000, 2)
            if result.returncode != 0:
                logger.warning(
                    "prime.engine_rejected",
                    extra={"operation": operation, "elapsed_ms": elapsed_ms, "return_code": result.returncode},
                )
                message = (result.stderr or result.stdout or "PRIME engine rejected the request").strip()
                raise HTTPException(status_code=422, detail=message[-2000:])
            logger.info(
                "prime.engine_completed",
                extra={"operation": operation, "elapsed_ms": elapsed_ms, "return_code": result.returncode},
            )
            return result
        finally:
            engine_slots.release()

    def find_plan(connection, plan_id: str):
        row = connection.execute("SELECT * FROM plans WHERE id = ?", (plan_id,)).fetchone()
        if row is None:
            raise HTTPException(status_code=404, detail="Planning scenario was not found.")
        return row

    @application.get("/", include_in_schema=False)
    def index():
        return FileResponse(static_dir / "index.html")

    @application.get("/health/live", tags=["health"])
    def live():
        return {"status": "alive"}

    @application.get("/health/ready", tags=["health"])
    def ready():
        try:
            with connect(config) as connection:
                connection.execute("SELECT 1").fetchone()
            engine_ready = config.engine_path.is_file()
        except Exception:
            engine_ready = False
        if not engine_ready:
            raise HTTPException(status_code=503, detail="Database or PRIME engine is not ready.")
        return {"status": "ready", "engine": "available", "database": "available"}

    @application.post("/api/v1/auth/login", tags=["authentication"])
    def login(payload: LoginPayload, request: Request):
        now = int(time.time())
        client_ip = request.client.host if request.client else "unknown"
        identity_hash = hash_client_identity(
            config.secret_key, client_ip + "|" + payload.username.strip().casefold()
        )
        with connect(config) as connection:
            attempt = connection.execute(
                "SELECT attempts, window_started, locked_until FROM login_attempts WHERE identity_hash = ?",
                (identity_hash,),
            ).fetchone()
            if attempt and attempt["locked_until"] > now:
                raise HTTPException(status_code=429, detail="Too many sign-in attempts. Try again later.")
            if attempt is None or now - attempt["window_started"] >= 900:
                attempts = 0
                window_started = now
            else:
                attempts = attempt["attempts"]
                window_started = attempt["window_started"]

            user = connection.execute(
                "SELECT * FROM users WHERE username = ? COLLATE NOCASE", (payload.username.strip(),)
            ).fetchone()
            password_ok = verify_password(payload.password, user["password_hash"] if user else _DUMMY_PASSWORD_HASH)
            if user is None or user["disabled"] or not password_ok:
                attempts += 1
                locked_until = now + 900 if attempts >= 5 else 0
                connection.execute(
                    """INSERT INTO login_attempts(identity_hash, attempts, window_started, locked_until)
                       VALUES (?, ?, ?, ?) ON CONFLICT(identity_hash) DO UPDATE SET
                       attempts = excluded.attempts, window_started = excluded.window_started,
                       locked_until = excluded.locked_until""",
                    (identity_hash, attempts, window_started, locked_until),
                )
                connection.commit()
                raise HTTPException(status_code=401, detail="Invalid username or password.")
            connection.execute("DELETE FROM login_attempts WHERE identity_hash = ?", (identity_hash,))
            connection.execute("DELETE FROM sessions WHERE expires_at <= ?", (now,))
            session_token = new_token()
            csrf_token = new_token()
            expires_at = now + config.session_ttl_seconds
            connection.execute(
                "INSERT INTO sessions(token_hash, csrf_hash, user_id, expires_at, created_at) VALUES (?, ?, ?, ?, ?)",
                (token_hash(session_token), hashlib.sha256(csrf_token.encode("utf-8")).hexdigest(),
                 user["id"], expires_at, utc_now()),
            )
            audit(connection, user["id"], "auth.login", "user", str(user["id"]))
            response_user = public_user(dict(user))

        response = JSONResponse({"user": response_user, "expires_at": expires_at})
        response.set_cookie(
            SESSION_COOKIE, session_token, max_age=config.session_ttl_seconds, httponly=True,
            secure=config.secure_cookie, samesite="strict", path="/",
        )
        response.set_cookie(
            CSRF_COOKIE, csrf_token, max_age=config.session_ttl_seconds, httponly=False,
            secure=config.secure_cookie, samesite="strict", path="/",
        )
        return response

    @application.get("/api/v1/auth/me", tags=["authentication"])
    def me(user: dict = Depends(current_user)):
        return {"user": public_user(user)}

    @application.post("/api/v1/auth/logout", tags=["authentication"])
    def logout(user: dict = Depends(current_user), _: None = Depends(require_csrf)):
        with connect(config) as connection:
            connection.execute("DELETE FROM sessions WHERE token_hash = ?", (user["token_hash"],))
            audit(connection, user["id"], "auth.logout", "user", str(user["id"]))
        response = JSONResponse({"status": "signed_out"})
        response.delete_cookie(SESSION_COOKIE, path="/", secure=config.secure_cookie, httponly=True, samesite="strict")
        response.delete_cookie(CSRF_COOKIE, path="/", secure=config.secure_cookie, httponly=False, samesite="strict")
        return response

    @application.post("/api/v1/auth/password", tags=["authentication"])
    def change_password(payload: PasswordChangePayload,
                        user: dict = Depends(current_user), _: None = Depends(require_csrf)):
        with connect(config) as connection:
            record = connection.execute("SELECT password_hash FROM users WHERE id = ?", (user["id"],)).fetchone()
            if record is None or not verify_password(payload.current_password, record["password_hash"]):
                raise HTTPException(status_code=400, detail="Current password is incorrect.")
            connection.execute(
                "UPDATE users SET password_hash = ? WHERE id = ?",
                (hash_password(payload.new_password), user["id"]),
            )
            connection.execute("DELETE FROM sessions WHERE user_id = ?", (user["id"],))
            audit(connection, user["id"], "auth.password_change", "user", str(user["id"]))
        response = JSONResponse({"status": "password_changed", "message": "Sign in again with your new password."})
        response.delete_cookie(SESSION_COOKIE, path="/", secure=config.secure_cookie,
                               httponly=True, samesite="strict")
        response.delete_cookie(CSRF_COOKIE, path="/", secure=config.secure_cookie,
                               httponly=False, samesite="strict")
        return response

    @application.get("/api/v1/users", tags=["administration"])
    def list_users(user: dict = Depends(require_roles("admin"))):
        with connect(config) as connection:
            rows = connection.execute(
                "SELECT id, username, role, disabled, created_at FROM users ORDER BY username"
            ).fetchall()
        return {"items": [dict(row) for row in rows]}

    @application.post("/api/v1/users", status_code=201, tags=["administration"])
    def create_user(payload: UserCreatePayload, user: dict = Depends(require_roles("admin")),
                    _: None = Depends(require_csrf)):
        try:
            with connect(config) as connection:
                cursor = connection.execute(
                    "INSERT INTO users(username, password_hash, role, created_at) VALUES (?, ?, ?, ?)",
                    (payload.username, hash_password(payload.password), payload.role, utc_now()),
                )
                new_id = cursor.lastrowid
                audit(connection, user["id"], "user.create", "user", str(new_id), {"role": payload.role})
                row = connection.execute(
                    "SELECT id, username, role, disabled, created_at FROM users WHERE id = ?", (new_id,)
                ).fetchone()
        except Exception as exc:
            if "UNIQUE constraint failed" in str(exc):
                raise HTTPException(status_code=409, detail="That username is already in use.") from exc
            raise
        return dict(row)

    @application.patch("/api/v1/users/{target_user_id}", tags=["administration"])
    def disable_user(target_user_id: int, payload: UserDisablePayload,
                    user: dict = Depends(require_roles("admin")), _: None = Depends(require_csrf)):
        if target_user_id == user["id"] and payload.disabled:
            raise HTTPException(status_code=400, detail="You cannot disable your own active administrator account.")
        with connect(config) as connection:
            target = connection.execute("SELECT * FROM users WHERE id = ?", (target_user_id,)).fetchone()
            if target is None:
                raise HTTPException(status_code=404, detail="User was not found.")
            if payload.disabled and target["role"] == "admin" and not target["disabled"]:
                active_admins = connection.execute(
                    "SELECT COUNT(*) FROM users WHERE role = 'admin' AND disabled = 0"
                ).fetchone()[0]
                if active_admins <= 1:
                    raise HTTPException(status_code=400, detail="The last active administrator cannot be disabled.")
            connection.execute("UPDATE users SET disabled = ? WHERE id = ?", (int(payload.disabled), target_user_id))
            if payload.disabled:
                connection.execute("DELETE FROM sessions WHERE user_id = ?", (target_user_id,))
            audit(connection, user["id"], "user.disable" if payload.disabled else "user.enable",
                  "user", str(target_user_id))
            updated = connection.execute(
                "SELECT id, username, role, disabled, created_at FROM users WHERE id = ?", (target_user_id,)
            ).fetchone()
        return dict(updated)

    @application.get("/api/v1/metrics", tags=["planning"])
    def metrics(user: dict = Depends(require_roles("admin", "planner", "viewer"))):
        with connect(config) as connection:
            plans = connection.execute("SELECT COUNT(*) FROM plans").fetchone()[0]
            runs = connection.execute("SELECT COUNT(*) FROM allocation_runs WHERE status = 'completed'").fetchone()[0]
            latest = connection.execute(
                "SELECT COALESCE(SUM(assigned_count), 0), COALESCE(SUM(unfilled_slots), 0) "
                "FROM allocation_runs WHERE status = 'completed'"
            ).fetchone()
        return {"plans": plans, "completed_runs": runs,
                "assigned_slots": latest[0], "unfilled_slots": latest[1]}

    @application.get("/api/v1/plans", tags=["planning"])
    def list_plans(user: dict = Depends(require_roles("admin", "planner", "viewer"))):
        with connect(config) as connection:
            rows = connection.execute(
                """SELECT p.id, p.name, p.officer_count, p.demand_rows, p.created_at,
                          u.username AS created_by,
                          (SELECT COUNT(*) FROM allocation_runs r WHERE r.plan_id = p.id AND r.status = 'completed') AS run_count
                   FROM plans p JOIN users u ON u.id = p.created_by
                   ORDER BY p.created_at DESC LIMIT 200"""
            ).fetchall()
        return {"items": [dict(row) for row in rows]}

    @application.post("/api/v1/plans", status_code=201, tags=["planning"])
    def create_plan(name: str = Form(..., max_length=100),
                    officers_file: UploadFile = File(...),
                    demand_file: UploadFile = File(...),
                    user: dict = Depends(require_roles("admin", "planner")),
                    _: None = Depends(require_csrf)):
        normalized_name = " ".join(name.split())
        if not normalized_name or any(ord(char) < 32 for char in normalized_name):
            raise HTTPException(status_code=422, detail="Scenario name is required and cannot contain control characters.")
        officer_content = officers_file.file.read(config.max_upload_bytes + 1)
        demand_content = demand_file.file.read(config.max_upload_bytes + 1)
        if not officer_content or not demand_content:
            raise HTTPException(status_code=422, detail="Both CSV files must contain data.")
        if len(officer_content) > config.max_upload_bytes or len(demand_content) > config.max_upload_bytes:
            raise HTTPException(status_code=413, detail="Each CSV file exceeds the configured upload limit.")
        try:
            officer_content.decode("utf-8-sig")
            demand_content.decode("utf-8-sig")
        except UnicodeDecodeError as exc:
            raise HTTPException(status_code=422, detail="Uploaded CSV files must use UTF-8 encoding.") from exc
        plan_id = str(uuid.uuid4())
        plan_dir = config.data_dir / "plans" / plan_id
        input_dir = plan_dir / "input"
        input_dir.mkdir(parents=True, exist_ok=False, mode=0o700)
        officers_path = input_dir / "officers.csv"
        demand_path = input_dir / "demand.csv"
        officers_path.write_bytes(officer_content)
        demand_path.write_bytes(demand_content)
        try:
            validation = run_engine(
                ["validate", "--officers", str(officers_path), "--demand", str(demand_path)],
                timeout=60,
            )
            import re
            match = re.search(r"Input valid: (\d+) officers and (\d+) demand rows", validation.stdout)
            if not match:
                raise HTTPException(status_code=502, detail="PRIME validation completed without a recognizable summary.")
            officer_count, demand_rows = int(match.group(1)), int(match.group(2))
        except Exception:
            shutil.rmtree(plan_dir, ignore_errors=True)
            raise
        with connect(config) as connection:
            connection.execute(
                """INSERT INTO plans(id, name, officers_path, demand_path, officer_count,
                   demand_rows, created_by, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?)""",
                (plan_id, normalized_name, str(officers_path), str(demand_path),
                 officer_count, demand_rows, user["id"], utc_now()),
            )
            audit(connection, user["id"], "plan.create", "plan", plan_id,
                  {"officer_count": officer_count, "demand_rows": demand_rows})
        return {"id": plan_id, "name": normalized_name, "officer_count": officer_count,
                "demand_rows": demand_rows, "status": "validated"}

    @application.get("/api/v1/plans/{plan_id}", tags=["planning"])
    def get_plan(plan_id: str, user: dict = Depends(require_roles("admin", "planner", "viewer"))):
        with connect(config) as connection:
            plan = find_plan(connection, plan_id)
            runs = connection.execute(
                """SELECT id, status, minimum_rest_hours, assigned_count, unfilled_slots, created_at
                   FROM allocation_runs WHERE plan_id = ? ORDER BY created_at DESC""",
                (plan_id,),
            ).fetchall()
        return {"plan": {
            "id": plan["id"], "name": plan["name"], "officer_count": plan["officer_count"],
            "demand_rows": plan["demand_rows"], "created_at": plan["created_at"],
        }, "runs": [dict(row) for row in runs]}

    @application.post("/api/v1/plans/{plan_id}/allocate", tags=["planning"])
    def allocate_plan(plan_id: str, payload: AllocationPayload,
                      user: dict = Depends(require_roles("admin", "planner")),
                      _: None = Depends(require_csrf)):
        with connect(config) as connection:
            plan = find_plan(connection, plan_id)
            plan_data = dict(plan)
        run_id = str(uuid.uuid4())
        run_dir = config.data_dir / "plans" / plan_id / "runs" / run_id
        run_dir.mkdir(parents=True, exist_ok=False, mode=0o700)
        assignments_path = run_dir / "assignments.csv"
        unfilled_path = run_dir / "unfilled.csv"
        command = [
            "allocate", "--officers", plan_data["officers_path"],
            "--demand", plan_data["demand_path"],
            "--output", str(assignments_path),
            "--unfilled-output", str(unfilled_path),
            "--minimum-rest-hours", format(payload.minimum_rest_hours, ".12g"),
        ]
        try:
            run_engine(command, timeout=config.allocation_timeout_seconds)
            assigned_count = count_csv_rows(assignments_path)
            unfilled_slots = count_unfilled_slots(unfilled_path)
        except HTTPException as exc:
            shutil.rmtree(run_dir, ignore_errors=True)
            raise exc
        with connect(config) as connection:
            connection.execute(
                """INSERT INTO allocation_runs(id, plan_id, created_by, status,
                   minimum_rest_hours, assigned_count, unfilled_slots, output_dir, created_at)
                   VALUES (?, ?, ?, 'completed', ?, ?, ?, ?, ?)""",
                (run_id, plan_id, user["id"], payload.minimum_rest_hours,
                 assigned_count, unfilled_slots, str(run_dir), utc_now()),
            )
            audit(connection, user["id"], "allocation.complete", "allocation_run", run_id,
                  {"assigned_count": assigned_count, "unfilled_slots": unfilled_slots,
                   "minimum_rest_hours": payload.minimum_rest_hours})
        return {"id": run_id, "plan_id": plan_id, "status": "completed",
                "assigned_count": assigned_count, "unfilled_slots": unfilled_slots,
                "assignments_url": f"/api/v1/runs/{run_id}/assignments.csv",
                "unfilled_url": f"/api/v1/runs/{run_id}/unfilled.csv"}

    def report_file(run_id: str, filename: str):
        with connect(config) as connection:
            row = connection.execute(
                "SELECT output_dir, status FROM allocation_runs WHERE id = ?", (run_id,)
            ).fetchone()
        if row is None or row["status"] != "completed":
            raise HTTPException(status_code=404, detail="Allocation report was not found.")
        directory = Path(row["output_dir"]).resolve()
        try:
            directory.relative_to((config.data_dir / "plans").resolve())
        except ValueError as exc:
            raise HTTPException(status_code=404, detail="Allocation report was not found.") from exc
        path = directory / filename
        if not path.is_file():
            raise HTTPException(status_code=404, detail="Allocation report was not found.")
        return FileResponse(path, media_type="text/csv", filename=filename,
                            headers={"Cache-Control": "no-store"})

    @application.get("/api/v1/runs/{run_id}/assignments.csv", tags=["reports"])
    def download_assignments(run_id: str, user: dict = Depends(require_roles("admin", "planner", "viewer"))):
        return report_file(run_id, "assignments.csv")

    @application.get("/api/v1/runs/{run_id}/unfilled.csv", tags=["reports"])
    def download_unfilled(run_id: str, user: dict = Depends(require_roles("admin", "planner", "viewer"))):
        return report_file(run_id, "unfilled.csv")

    @application.get("/api/v1/audit", tags=["administration"])
    def list_audit(limit: int = 100, user: dict = Depends(require_roles("admin"))):
        if not 1 <= limit <= 500:
            raise HTTPException(status_code=422, detail="limit must be between 1 and 500.")
        with connect(config) as connection:
            rows = connection.execute(
                """SELECT a.id, a.action, a.resource_type, a.resource_id, a.details_json,
                          a.created_at, u.username AS actor
                   FROM audit_events a LEFT JOIN users u ON u.id = a.actor_user_id
                   ORDER BY a.id DESC LIMIT ?""",
                (limit,),
            ).fetchall()
        return {"items": [
            {"id": row["id"], "action": row["action"], "resource_type": row["resource_type"],
             "resource_id": row["resource_id"], "details": json.loads(row["details_json"]),
             "created_at": row["created_at"], "actor": row["actor"]}
            for row in rows
        ]}

    return application


app = create_app()
