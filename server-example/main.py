import os
from datetime import UTC, datetime
from pathlib import Path
from uuid import uuid4

from fastapi import FastAPI, HTTPException, Request, status
from pydantic import BaseModel
from starlette.concurrency import run_in_threadpool

DEFAULT_MAX_UPLOAD_BYTES = 20 * 1024 * 1024
HEIF_BRANDS = {b"heic", b"heix", b"hevc", b"hevx", b"mif1", b"msf1"}


class UploadResponse(BaseModel):
    filename: str
    size: int
    media_type: str


def detect_image_type(data: bytes) -> tuple[str, str] | None:
    if data.startswith(b"\xff\xd8\xff"):
        return ".jpg", "image/jpeg"
    if data.startswith(b"\x89PNG\r\n\x1a\n"):
        return ".png", "image/png"
    if data.startswith((b"GIF87a", b"GIF89a")):
        return ".gif", "image/gif"
    if len(data) >= 12 and data[:4] == b"RIFF" and data[8:12] == b"WEBP":
        return ".webp", "image/webp"
    if len(data) >= 12 and data[4:8] == b"ftyp" and data[8:12] in HEIF_BRANDS:
        return ".heic", "image/heic"
    return None


def write_image(upload_dir: Path, suffix: str, data: bytes) -> str:
    upload_dir.mkdir(parents=True, exist_ok=True)
    timestamp = datetime.now(UTC).strftime("%Y%m%dT%H%M%S.%fZ")
    filename = f"{timestamp}-{uuid4().hex}{suffix}"
    with (upload_dir / filename).open("xb") as image_file:
        image_file.write(data)
    return filename


def create_app(
    upload_dir: Path | str = "uploads",
    max_upload_bytes: int = DEFAULT_MAX_UPLOAD_BYTES,
) -> FastAPI:
    if max_upload_bytes <= 0:
        raise ValueError("max_upload_bytes must be positive")

    destination = Path(upload_dir)
    application = FastAPI(title="HarmonyOS Photo Upload Endpoint")

    @application.get("/health")
    async def health() -> dict[str, str]:
        return {"status": "ok"}

    @application.post("/upload", response_model=UploadResponse, status_code=201)
    async def upload(request: Request) -> UploadResponse:
        chunks: list[bytes] = []
        size = 0

        async for chunk in request.stream():
            size += len(chunk)
            if size > max_upload_bytes:
                raise HTTPException(
                    status_code=status.HTTP_413_CONTENT_TOO_LARGE,
                    detail="image is too large",
                )
            chunks.append(chunk)

        data = b"".join(chunks)
        if not data:
            raise HTTPException(
                status_code=status.HTTP_400_BAD_REQUEST,
                detail="request body is empty",
            )

        detected = detect_image_type(data)
        if detected is None:
            raise HTTPException(
                status_code=status.HTTP_415_UNSUPPORTED_MEDIA_TYPE,
                detail="unsupported image format",
            )

        suffix, media_type = detected
        filename = await run_in_threadpool(write_image, destination, suffix, data)
        return UploadResponse(filename=filename, size=size, media_type=media_type)

    return application


app = create_app(
    upload_dir=os.getenv("PHOTO_UPLOAD_DIR", "uploads"),
    max_upload_bytes=int(
        os.getenv("PHOTO_MAX_UPLOAD_BYTES", str(DEFAULT_MAX_UPLOAD_BYTES))
    ),
)
