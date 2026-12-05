"""
End-to-end smoke test of the ESP32 "Lab 8 - movement monitor" web page (Playwright).

Layer: smoke / HIL - needs a live board serving its web page.
Runs on the HIL-server (headless Chromium) or locally with a board on the LAN.
Skips itself when ESP_HOST is unset, so `pytest` stays safe to run anywhere.

Setup (once):
    pip install pytest pytest-playwright
    playwright install chromium

Run:
    # Windows (Bonjour resolves .local out of the box):
    $env:ESP_HOST = "lab8-esp32.local"
    pytest tests/smoke-tests/test_web_status_e2e.py
    # Linux / HIL-server: for .local names install avahi + libnss-mdns,
    # or use the board's reserved IP instead:
    ESP_HOST=192.168.32.50 pytest tests/smoke-tests/test_web_status_e2e.py

Selectors are text-based and match the rendered page as of firmware v8.7.x.
"""
import os
import re
import time
import pytest
from playwright.sync_api import expect

ESP_HOST = os.environ.get("ESP_HOST", "lab8-esp32.local")
ENABLED = bool(os.environ.get("ESP_HOST"))      # only run when explicitly pointed at a board

pytestmark = [
    pytest.mark.smoke,
    pytest.mark.skipif(not ENABLED, reason="ESP_HOST not set - no board"),
]

BASE_URL = f"http://{ESP_HOST}"


def _uptime_seconds(page) -> int:
    """Read the 'Uptime <N> s' value from the subtitle."""
    text = page.get_by_text(re.compile(r"Uptime\s+\d+\s*s")).first.inner_text()
    m = re.search(r"Uptime\s+(\d+)\s*s", text)
    assert m, f"could not parse uptime from {text!r}"
    return int(m.group(1))


def test_page_loads(page):
    """The page responds and shows its heading."""
    resp = page.goto(BASE_URL, wait_until="domcontentloaded", timeout=10_000)
    assert resp is not None and resp.ok, f"HTTP {resp.status if resp else '??'} from {BASE_URL}"
    expect(page.get_by_text(re.compile(r"movement monitor", re.I))).to_be_visible()


def test_version_shown(page):
    """A firmware version (vX.Y.Z) is displayed next to the title."""
    page.goto(BASE_URL, wait_until="domcontentloaded", timeout=10_000)
    expect(page.get_by_text(re.compile(r"v\d+\.\d+\.\d+")).first).to_be_visible()


def test_status_cards_present(page):
    """The four link/PIR status cards render with their labels."""
    page.goto(BASE_URL, wait_until="domcontentloaded", timeout=10_000)
    for label in ("Link A", "Link B", "Link C", "PIR at B"):
        expect(page.get_by_text(re.compile(re.escape(label), re.I)).first).to_be_visible()


def test_sections_present(page):
    """The three data sections render."""
    page.goto(BASE_URL, wait_until="domcontentloaded", timeout=10_000)
    for heading in ("Signal strength", "Spread", "Bandwidth test"):
        expect(page.get_by_text(re.compile(re.escape(heading), re.I)).first).to_be_visible()


def test_uptime_increases(page):
    """The page is live: uptime grows between two reads (board is running, page updates)."""
    page.goto(BASE_URL, wait_until="domcontentloaded", timeout=10_000)
    first = _uptime_seconds(page)
    time.sleep(3)
    page.reload(wait_until="domcontentloaded")
    second = _uptime_seconds(page)
    assert second > first, f"uptime did not advance: {first} -> {second} (board hung or page static?)"
