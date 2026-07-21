from pathlib import Path

from fastapi import FastAPI

DEFAULT_MAX_UPLOAD_BYTES = 20 * 1024 * 1024


def create_app(
    upload_dir: Path | str = "uploads",
    max_upload_bytes: int = DEFAULT_MAX_UPLOAD_BYTES,
) -> FastAPI:
    del upload_dir, max_upload_bytes
    application = FastAPI(title="HarmonyOS Photo Upload Endpoint")

    @application.get("/health")
    async def health() -> dict[str, str]:
        return {"status": "ok"}

    return application


app = create_app()
