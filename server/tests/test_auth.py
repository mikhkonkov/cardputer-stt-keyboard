"""Bearer auth tests."""

from __future__ import annotations

import pytest
from fastapi import Depends, FastAPI
from fastapi.testclient import TestClient

from server.auth import bearer_auth_factory


def _app_with(token: str) -> FastAPI:
    require = bearer_auth_factory(token)
    app = FastAPI()

    @app.get("/protected", dependencies=[Depends(require)])
    def _():
        return {"ok": True}

    return app


def test_factory_rejects_empty_token() -> None:
    with pytest.raises(ValueError):
        bearer_auth_factory("")


def test_missing_header_returns_401() -> None:
    client = TestClient(_app_with("a" * 32))
    r = client.get("/protected")
    assert r.status_code == 401


def test_wrong_scheme_returns_401() -> None:
    client = TestClient(_app_with("a" * 32))
    r = client.get("/protected", headers={"Authorization": "Basic foo"})
    assert r.status_code == 401


def test_wrong_token_returns_401() -> None:
    client = TestClient(_app_with("a" * 32))
    r = client.get("/protected", headers={"Authorization": "Bearer b" * 32})
    assert r.status_code == 401


def test_correct_token_passes() -> None:
    token = "a" * 32
    client = TestClient(_app_with(token))
    r = client.get("/protected", headers={"Authorization": f"Bearer {token}"})
    assert r.status_code == 200
    assert r.json() == {"ok": True}
