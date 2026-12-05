"""
HTTP vs HTTPS checks for the ESP32 web server (Playwright + stdlib ssl).

Layer: smoke / HIL - needs a live board.
- The HTTP baseline runs whenever ESP_HOST is set.
- The HTTPS checks run only when ESP_HTTPS=1 (set it once the TLS endpoint is
  deployed), so they do not red-flag while the board still serves plain HTTP.

The board uses a self-signed / project-CA certificate, so the browser context
ignores cert-trust errors on purpose - we assert that TLS *serves a certificate*
and that the page renders, not that a public CA trusts it.

Setup:
    pip install pytest pytest-playwright
    playwright install chromium

Run:
    $env:ESP_HOST = "lab8-esp32.local"      # HTTP baseline only
    $env:ESP_HTTPS = "1"                     # also run the HTTPS checks
    pytest tests/smoke-tests/test_web_https_e2e.py
"""
import os
import re
import ssl
import pytest
from playwright.sync_api import expect

ESP_HOST = os.environ.get("ESP_HOST", "lab8-esp32.local")
HTTP_ENABLED = bool(os.environ.get("ESP_HOST"))
HTTPS_ENABLED = HTTP_ENABLED and os.environ.get("ESP_HTTPS") == "1"
HTTPS_PORT = int(os.environ.get("ESP_HTTPS_PORT", "443"))

pytestmark = pytest.mark.smoke

HTTP_URL = f"http://{ESP_HOST}"
HTTPS_URL = f"https://{ESP_HOST}" + ("" if HTTPS_PORT == 443 else f":{HTTPS_PORT}")


@pytest.mark.skipif(not HTTP_ENABLED, reason="ESP_HOST not set - no board")
def test_http_serves_page(page):
    """Baseline: the board serves the page over plain HTTP (current firmware)."""
    resp = page.goto(HTTP_URL, wait_until="domcontentloaded", timeout=10_000)
    assert resp is not None and resp.ok, f"HTTP {resp.status if resp else '??'}"
    expect(page.get_by_text(re.compile(r"movement monitor", re.I))).to_be_visible()


@pytest.mark.skipif(not HTTPS_ENABLED, reason="ESP_HTTPS != 1 - TLS endpoint not deployed yet")
def test_https_presents_certificate():
    """TLS actually serves a certificate (self-signed / project CA is fine)."""
    # get_server_certificate does not verify against a public CA, so it works
    # with the board's self-signed / custom-CA cert.
    pem = ssl.get_server_certificate((ESP_HOST, HTTPS_PORT))
    assert "BEGIN CERTIFICATE" in pem, "no certificate returned over TLS"


@pytest.mark.skipif(not HTTPS_ENABLED, reason="ESP_HTTPS != 1 - TLS endpoint not deployed yet")
def test_https_serves_page(browser):
    """The same page renders over HTTPS (cert-trust errors ignored for self-signed)."""
    context = browser.new_context(ignore_https_errors=True)
    try:
        page = context.new_page()
        resp = page.goto(HTTPS_URL, wait_until="domcontentloaded", timeout=10_000)
        assert resp is not None and resp.ok, f"HTTPS {resp.status if resp else '??'}"
        assert resp.url.startswith("https://"), f"not served over TLS: {resp.url}"
        expect(page.get_by_text(re.compile(r"movement monitor", re.I))).to_be_visible()
    finally:
        context.close()


# --- Optional, enable once the firmware's HTTP->HTTPS policy is decided ---
# @pytest.mark.skipif(not HTTPS_ENABLED, reason="ESP_HTTPS != 1")
# def test_http_redirects_to_https(browser):
#     """If the design is HTTPS-only, plain HTTP should redirect (not serve) over TLS."""
#     context = browser.new_context(ignore_https_errors=True)
#     try:
#         page = context.new_page()
#         resp = page.goto(HTTP_URL, wait_until="domcontentloaded", timeout=10_000)
#         assert resp.url.startswith("https://"), f"HTTP did not redirect to HTTPS: {resp.url}"
#     finally:
#         context.close()
