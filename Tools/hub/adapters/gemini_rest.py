"""Gemini Developer API over HTTPS: the model list (the only place that talks to Google from the PC)."""
from __future__ import annotations

import json
import urllib.error
import urllib.request

MODELS_URL = "https://generativelanguage.googleapis.com/v1beta/models"
PAGE_SIZE = 100
TIMEOUT_SECONDS = 15.0
MAX_PAGES = 20


def list_models(api_key: str) -> list[dict[str, object]]:
    """Returns every model the key can see. The key goes in a header, never in the URL, so it cannot end up in logs."""
    models: list[dict[str, object]] = []
    page_token = ""
    for _ in range(MAX_PAGES):
        url = f"{MODELS_URL}?pageSize={PAGE_SIZE}"
        if page_token:
            url += f"&pageToken={page_token}"
        request = urllib.request.Request(url, headers={"x-goog-api-key": api_key})
        try:
            with urllib.request.urlopen(request, timeout=TIMEOUT_SECONDS) as response:
                body = json.loads(response.read().decode("utf-8"))
        except urllib.error.HTTPError as error:
            if error.code in (400, 401, 403):
                raise ValueError("Google không nhận API key này (sai key hoặc chưa bật Gemini API)") from None
            raise ValueError(f"Google trả lỗi HTTP {error.code}") from None
        except urllib.error.URLError as error:
            raise ValueError(f"Không nối được tới Google: {error.reason}") from None
        models.extend(body.get("models", []))
        page_token = body.get("nextPageToken", "")
        if not page_token:
            break
    return models
