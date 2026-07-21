from pathlib import Path

from fastapi.testclient import TestClient


def make_client(
    tmp_path: Path,
    max_upload_bytes: int = 20 * 1024 * 1024,
) -> TestClient:
    from main import create_app

    return TestClient(create_app(tmp_path, max_upload_bytes))


def test_health_check(tmp_path: Path) -> None:
    response = make_client(tmp_path).get("/health")

    assert response.status_code == 200
    assert response.json() == {"status": "ok"}
