"""End-to-end API tests using a fake transcriber."""

from __future__ import annotations

from tests.conftest import TEST_TOKEN


def _auth() -> dict:
    return {"Authorization": f"Bearer {TEST_TOKEN}"}


def test_health(client) -> None:
    r = client.get("/health")
    assert r.status_code == 200
    body = r.json()
    assert body["status"] == "ok"
    assert body["model_loaded"] is True


def test_info(client) -> None:
    r = client.get("/info")
    assert r.status_code == 200
    body = r.json()
    assert "model" in body and "version" in body


def test_transcribe_requires_auth(client, valid_wav) -> None:
    r = client.post(
        "/transcribe",
        files={"audio": ("a.wav", valid_wav, "audio/wav")},
        data={"language": "ru"},
    )
    assert r.status_code == 401


def test_transcribe_success(client, valid_wav) -> None:
    r = client.post(
        "/transcribe",
        headers=_auth(),
        files={"audio": ("a.wav", valid_wav, "audio/wav")},
        data={"language": "ru"},
    )
    assert r.status_code == 200, r.text
    body = r.json()
    assert body["text"] == "привет, это тест"
    assert body["language"] == "ru"
    assert 900 <= body["duration_ms"] <= 1100  # 1.0s ±100ms


def test_transcribe_rejects_short_wav(client, make_wav) -> None:
    short = make_wav(duration_s=0.1)
    r = client.post(
        "/transcribe",
        headers=_auth(),
        files={"audio": ("a.wav", short, "audio/wav")},
        data={"language": "ru"},
    )
    assert r.status_code == 400
    assert "too short" in r.json()["detail"]


def test_transcribe_rejects_wrong_rate(client, make_wav) -> None:
    bad = make_wav(rate=44100, duration_s=1.0)
    r = client.post(
        "/transcribe",
        headers=_auth(),
        files={"audio": ("a.wav", bad, "audio/wav")},
        data={"language": "ru"},
    )
    assert r.status_code == 400


def test_transcribe_language_auto(client, valid_wav) -> None:
    r = client.post(
        "/transcribe",
        headers=_auth(),
        files={"audio": ("a.wav", valid_wav, "audio/wav")},
        data={"language": "auto"},
    )
    assert r.status_code == 200
    assert r.json()["language"] == "ru"  # FakeTranscriber's default
