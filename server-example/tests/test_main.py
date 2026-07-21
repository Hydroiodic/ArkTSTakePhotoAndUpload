from pathlib import Path

import pytest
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


IMAGE_CASES = [
    (b"\xff\xd8\xff\xe0jpeg", ".jpg", "image/jpeg"),
    (b"\x89PNG\r\n\x1a\npng", ".png", "image/png"),
    (b"GIF89agif", ".gif", "image/gif"),
    (b"RIFF\x04\x00\x00\x00WEBPwebp", ".webp", "image/webp"),
    (b"\x00\x00\x00\x18ftypheicdata", ".heic", "image/heic"),
]


@pytest.mark.parametrize(("payload", "suffix", "media_type"), IMAGE_CASES)
def test_uploads_supported_image(
    tmp_path: Path,
    payload: bytes,
    suffix: str,
    media_type: str,
) -> None:
    response = make_client(tmp_path).post("/upload", content=payload)

    assert response.status_code == 201
    result = response.json()
    assert result["size"] == len(payload)
    assert result["media_type"] == media_type
    assert result["filename"].endswith(suffix)
    assert (tmp_path / result["filename"]).read_bytes() == payload


def test_rejects_empty_body(tmp_path: Path) -> None:
    response = make_client(tmp_path).post("/upload", content=b"")
    assert response.status_code == 400


def test_rejects_unknown_image_format(tmp_path: Path) -> None:
    response = make_client(tmp_path).post("/upload", content=b"not-an-image")
    assert response.status_code == 415


def test_rejects_image_over_limit(tmp_path: Path) -> None:
    response = make_client(tmp_path, max_upload_bytes=4).post(
        "/upload", content=b"\xff\xd8\xff\xe0too-large"
    )
    assert response.status_code == 413
    assert list(tmp_path.iterdir()) == []
