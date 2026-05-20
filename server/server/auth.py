"""Bearer-token auth.

Use:
    require_token = bearer_auth_factory(cfg.token)

    @app.post("/x", dependencies=[Depends(require_token)])
    def x(): ...

Comparison is constant-time. Empty / wrong-prefix / mismatched tokens all
return the same 401 to avoid timing or schema fingerprinting.
"""

from __future__ import annotations

import hmac
from collections.abc import Callable

from fastapi import Header, HTTPException

UNAUTHORIZED_DETAIL = "Invalid or missing Bearer token."


def bearer_auth_factory(expected_token: str) -> Callable[[str | None], None]:
    if not expected_token:
        raise ValueError("auth: expected_token must not be empty.")
    expected_bytes = expected_token.encode("utf-8")

    def _require(
        authorization: str | None = Header(default=None, alias="Authorization"),
    ) -> None:
        if not authorization or not authorization.startswith("Bearer "):
            raise HTTPException(status_code=401, detail=UNAUTHORIZED_DETAIL)
        provided = authorization.removeprefix("Bearer ").strip().encode("utf-8")
        if not hmac.compare_digest(provided, expected_bytes):
            raise HTTPException(status_code=401, detail=UNAUTHORIZED_DETAIL)

    return _require
