"""Picks the Gemini models that can run the Live API out of the answer of models.list (pure logic, no network).

Each model in the answer has `name` ("models/..."), `displayName` and `supportedGenerationMethods`. A model can be used by
the board when that list contains "bidiGenerateContent" (the Live API method).
"""
from __future__ import annotations

from dataclasses import dataclass

LIVE_METHOD = "bidiGenerateContent"


@dataclass(frozen=True)
class GeminiModel:
    name: str           # "models/<id>", the form the board stores and the Live setup message needs
    display_name: str

    def label(self) -> str:
        return f"{self.display_name}  ({self.name})" if self.display_name else self.name


def filter_live_models(models: list[dict[str, object]]) -> list[GeminiModel]:
    result: list[GeminiModel] = []
    for model in models:
        methods = model.get("supportedGenerationMethods", [])
        name = model.get("name")
        if not isinstance(name, str) or not isinstance(methods, list) or LIVE_METHOD not in methods:
            continue
        display_name = model.get("displayName", "")
        result.append(GeminiModel(name=name, display_name=display_name if isinstance(display_name, str) else ""))
    return sorted(result, key=lambda item: item.name)
