from __future__ import annotations

import os
import stat
from pathlib import Path

import pytest
from fastapi.testclient import TestClient

os.environ.setdefault("PRIME_SECRET_KEY", "test-only-secret-key-not-for-deployment-0123456789")
os.environ.setdefault("PRIME_SECURE_COOKIE", "false")

from app.config import Settings
from app.main import create_app


ROOT = Path(__file__).resolve().parents[1]
SAMPLE_OFFICERS = ROOT / "data" / "sample_officers.csv"
SAMPLE_DEMAND = ROOT / "data" / "sample_demand.csv"
ENGINE_CANDIDATES = [
    ROOT / "build" / "prime",
    ROOT / "build" / "prime.exe",
    ROOT / "build" / "Release" / "prime.exe",
]


def engine_path() -> Path:
    for candidate in ENGINE_CANDIDATES:
        if candidate.is_file():
            return candidate
    pytest.skip("The CMake workflow must build PRIME before running web application tests.")


@pytest.fixture
def application_client(tmp_path):
    data_dir = tmp_path / "private-data"
    settings = Settings(
        data_dir=data_dir,
        database_path=data_dir / "prime.sqlite3",
        engine_path=engine_path(),
        secret_key="integration-test-secret-key-not-for-production-0000000000",
        bootstrap_admin_username="prime-admin",
        bootstrap_admin_password="Correct-Horse-Battery-Example-42",
        secure_cookie=False,
        max_upload_bytes=25 * 1024 * 1024,
        session_ttl_seconds=3600,
        allocation_timeout_seconds=60,
    )
    application = create_app(settings)
    with TestClient(application) as client:
        yield client, settings


def sign_in(client: TestClient, username: str = "prime-admin",
            password: str = "Correct-Horse-Battery-Example-42") -> str:
    response = client.post("/api/v1/auth/login", json={"username": username, "password": password})
    assert response.status_code == 200, response.text
    csrf = client.cookies.get("prime_csrf")
    assert csrf
    return csrf


def sample_files():
    return {
        "officers_file": ("roster.csv", SAMPLE_OFFICERS.read_bytes(), "text/csv"),
        "demand_file": ("demand.csv", SAMPLE_DEMAND.read_bytes(), "text/csv"),
    }


def create_sample_plan(client: TestClient, csrf: str) -> dict:
    response = client.post(
        "/api/v1/plans",
        data={"name": "Integration test scenario"},
        files=sample_files(),
        headers={"X-CSRF-Token": csrf},
    )
    assert response.status_code == 201, response.text
    return response.json()


def test_settings_reject_placeholder_signing_secret(monkeypatch):
    monkeypatch.setenv("PRIME_SECRET_KEY", "replace-with-a-unique-random-secret-at-least-32-bytes")
    with pytest.raises(RuntimeError, match="placeholder"):
        Settings.from_env()


def test_bootstrap_rejects_placeholder_password(tmp_path):
    data_dir = tmp_path / "placeholder-data"
    settings = Settings(
        data_dir=data_dir,
        database_path=data_dir / "prime.sqlite3",
        engine_path=engine_path(),
        secret_key="unique-test-signing-secret-with-sufficient-length-000001",
        bootstrap_admin_username="prime-admin",
        bootstrap_admin_password="replace-with-a-unique-password-at-least-12-characters",
        secure_cookie=False,
        max_upload_bytes=25 * 1024 * 1024,
        session_ttl_seconds=3600,
        allocation_timeout_seconds=60,
    )
    with pytest.raises(RuntimeError, match="placeholder credentials"):
        with TestClient(create_app(settings)):
            pass


def test_health_routes_and_security_headers(application_client):
    client, _ = application_client
    assert client.get("/health/live").json() == {"status": "alive"}
    ready = client.get("/health/ready")
    assert ready.status_code == 200, ready.text
    assert client.get("/").status_code == 200
    assert ready.headers["x-content-type-options"] == "nosniff"
    assert len(ready.headers["x-request-id"]) == 32


def test_end_to_end_plan_validation_allocation_and_download(application_client):
    client, _ = application_client
    csrf = sign_in(client)
    plan = create_sample_plan(client, csrf)
    assert plan["officer_count"] == 6
    assert plan["demand_rows"] == 4
    assert plan["status"] == "validated"

    allocation = client.post(
        "/api/v1/plans/" + plan["id"] + "/allocate",
        json={"minimum_rest_hours": 0},
        headers={"X-CSRF-Token": csrf},
    )
    assert allocation.status_code == 200, allocation.text
    result = allocation.json()
    assert result["status"] == "completed"
    assert result["assigned_count"] == 5
    assert result["unfilled_slots"] == 0

    assignments = client.get(result["assignments_url"])
    unfilled = client.get(result["unfilled_url"])
    assert assignments.status_code == 200
    assert unfilled.status_code == 200
    assert "officer_id" in assignments.text.splitlines()[0]
    assert "remaining_count" in unfilled.text.splitlines()[0]
    assert len(assignments.text.splitlines()) == 6
    assert len(unfilled.text.splitlines()) == 1

    metrics = client.get("/api/v1/metrics").json()
    assert metrics == {"plans": 1, "completed_runs": 1, "assigned_slots": 5, "unfilled_slots": 0}
    detail = client.get("/api/v1/plans/" + plan["id"]).json()
    assert len(detail["runs"]) == 1


def test_scenario_storage_permissions_are_private(application_client):
    client, settings = application_client
    csrf = sign_in(client)
    plan = create_sample_plan(client, csrf)
    scenario_dir = settings.data_dir / "plans" / plan["id"]
    officers = scenario_dir / "input" / "officers.csv"
    if os.name == "posix":
        assert stat.S_IMODE(settings.data_dir.stat().st_mode) == 0o700
        assert stat.S_IMODE((settings.data_dir / "plans").stat().st_mode) == 0o700
        assert stat.S_IMODE(scenario_dir.stat().st_mode) == 0o700
        assert stat.S_IMODE(settings.database_path.stat().st_mode) == 0o600
        assert stat.S_IMODE(officers.stat().st_mode) == 0o600


def test_csrf_rbac_and_account_disable_revokes_sessions(application_client):
    admin_client, _ = application_client
    csrf = sign_in(admin_client)

    missing_csrf = admin_client.post(
        "/api/v1/users",
        json={"username": "read-only", "password": "Long-Enough-Example-Password-1", "role": "viewer"},
    )
    assert missing_csrf.status_code == 403

    created = admin_client.post(
        "/api/v1/users",
        json={"username": "read-only", "password": "Long-Enough-Example-Password-1", "role": "viewer"},
        headers={"X-CSRF-Token": csrf},
    )
    assert created.status_code == 201, created.text
    viewer_id = created.json()["id"]

    app = admin_client.app
    with TestClient(app) as viewer_client:
        viewer_csrf = sign_in(viewer_client, "read-only", "Long-Enough-Example-Password-1")
        assert viewer_client.get("/api/v1/plans").status_code == 200
        assert viewer_client.get("/api/v1/users").status_code == 403
        assert viewer_client.get("/api/v1/audit").status_code == 403
        denied = viewer_client.post(
            "/api/v1/plans",
            data={"name": "Not allowed"},
            files=sample_files(),
            headers={"X-CSRF-Token": viewer_csrf},
        )
        assert denied.status_code == 403

        disabled = admin_client.patch(
            "/api/v1/users/" + str(viewer_id),
            json={"disabled": True},
            headers={"X-CSRF-Token": csrf},
        )
        assert disabled.status_code == 200
        assert viewer_client.get("/api/v1/plans").status_code == 401

    with TestClient(app) as disabled_client:
        response = disabled_client.post(
            "/api/v1/auth/login",
            json={"username": "read-only", "password": "Long-Enough-Example-Password-1"},
        )
        assert response.status_code == 401


def test_user_can_rotate_password_and_old_sessions_are_revoked(application_client):
    client, _ = application_client
    csrf = sign_in(client)
    changed = client.post(
        "/api/v1/auth/password",
        json={
            "current_password": "Correct-Horse-Battery-Example-42",
            "new_password": "New-Strong-Password-Example-57",
        },
        headers={"X-CSRF-Token": csrf},
    )
    assert changed.status_code == 200, changed.text
    assert changed.json()["status"] == "password_changed"
    assert client.get("/api/v1/auth/me").status_code == 401

    old_login = client.post(
        "/api/v1/auth/login",
        json={"username": "prime-admin", "password": "Correct-Horse-Battery-Example-42"},
    )
    assert old_login.status_code == 401
    new_login = client.post(
        "/api/v1/auth/login",
        json={"username": "prime-admin", "password": "New-Strong-Password-Example-57"},
    )
    assert new_login.status_code == 200


def test_administrator_cannot_disable_own_active_account(application_client):
    client, _ = application_client
    csrf = sign_in(client)
    users = client.get("/api/v1/users").json()["items"]
    admin_id = next(item["id"] for item in users if item["role"] == "admin")
    response = client.patch(
        "/api/v1/users/" + str(admin_id),
        json={"disabled": True},
        headers={"X-CSRF-Token": csrf},
    )
    assert response.status_code == 400
    assert "cannot disable your own active administrator account" in response.json()["detail"].lower()


def test_invalid_roster_is_not_saved(application_client):
    client, _ = application_client
    csrf = sign_in(client)
    files = sample_files()
    files["officers_file"] = ("bad.csv", b"id,name\nA,Alex\n", "text/csv")
    response = client.post(
        "/api/v1/plans",
        data={"name": "Invalid source"},
        files=files,
        headers={"X-CSRF-Token": csrf},
    )
    assert response.status_code == 422
    assert client.get("/api/v1/plans").json()["items"] == []


def test_non_utf8_upload_is_rejected(application_client):
    client, _ = application_client
    csrf = sign_in(client)
    files = sample_files()
    files["officers_file"] = ("roster.csv", bytes((0xFF, 0xFE, 0xFA)), "text/csv")
    response = client.post(
        "/api/v1/plans", data={"name": "Invalid encoding"}, files=files,
        headers={"X-CSRF-Token": csrf},
    )
    assert response.status_code == 422
    assert "UTF-8" in response.json()["detail"]
    assert client.get("/api/v1/plans").json()["items"] == []


def test_login_rate_limit_is_persisted(application_client):
    client, _ = application_client
    for _ in range(5):
        response = client.post(
            "/api/v1/auth/login",
            json={"username": "prime-admin", "password": "Not-The-Password"},
        )
        assert response.status_code == 401
    locked = client.post(
        "/api/v1/auth/login",
        json={"username": "prime-admin", "password": "Correct-Horse-Battery-Example-42"},
    )
    assert locked.status_code == 429


def test_upload_size_limit(tmp_path):
    data_dir = tmp_path / "small-upload-data"
    settings = Settings(
        data_dir=data_dir,
        database_path=data_dir / "prime.sqlite3",
        engine_path=engine_path(),
        secret_key="upload-limit-test-secret-key-0000000000000000000000",
        bootstrap_admin_username="prime-admin",
        bootstrap_admin_password="Correct-Horse-Battery-Example-42",
        secure_cookie=False,
        max_upload_bytes=32,
        session_ttl_seconds=3600,
        allocation_timeout_seconds=60,
    )
    with TestClient(create_app(settings)) as client:
        csrf = sign_in(client)
        files = {
            "officers_file": ("roster.csv", b"x" * 64, "text/csv"),
            "demand_file": ("demand.csv", b"x", "text/csv"),
        }
        response = client.post(
            "/api/v1/plans", data={"name": "Oversized"}, files=files,
            headers={"X-CSRF-Token": csrf},
        )
        assert response.status_code == 413
