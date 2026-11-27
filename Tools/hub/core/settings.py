"""Settings remembered between runs."""
from __future__ import annotations

from dataclasses import asdict, dataclass, field, fields


@dataclass
class AppSettings:
    selected_tool: str = ""
    # Each tool keeps its own remembered values here, keyed by tool_id.
    tool_values: dict[str, dict[str, object]] = field(default_factory=dict)

    def to_dict(self) -> dict[str, object]:
        return asdict(self)

    @classmethod
    def from_dict(cls, data: dict[str, object]) -> AppSettings:
        known = {item.name for item in fields(cls)}
        return cls(**{key: value for key, value in data.items() if key in known})
