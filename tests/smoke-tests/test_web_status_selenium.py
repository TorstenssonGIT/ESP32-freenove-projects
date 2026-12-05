"""
Selenium baseline for the ESP32 "movement monitor" web page - extensible to a
real Android device later.

Why this exists alongside the Playwright tests: Selenium/WebDriver can drive a
*real* mobile browser on a physical device (via adb), which is where it beats
Playwright. This file is the base to grow that from.

Layer: smoke / HIL - needs a live board.
Opt-in: runs only when SELENIUM=1 (and ESP_HOST) is set, so it does not require
selenium/chromedriver for the default `pytest` run.

Targets (env SELENIUM_TARGET):
  local   (default) - headless Chrome on the host / HIL-server
  android           - real Chrome on an adb-connected Android tablet

Setup:
    pip install selenium                    # Selenium 4 auto-fetches chromedriver
    # android target also needs: adb, device with USB debugging, Chrome installed
    #   adb connect <tablet-ip>:5555  (or USB)  ->  adb devices

Run:
    $env:ESP_HOST = "lab8-esp32.local"
    $env:SELENIUM = "1"
    # local (host browser):
    pytest tests/smoke-tests/test_web_status_selenium.py
    # real Android tablet:
    $env:SELENIUM_TARGET = "android"
    pytest tests/smoke-tests/test_web_status_selenium.py
"""
import os
import re
import time
import pytest

ESP_HOST = os.environ.get("ESP_HOST", "lab8-esp32.local")
ENABLED = bool(os.environ.get("ESP_HOST")) and os.environ.get("SELENIUM") == "1"
TARGET = os.environ.get("SELENIUM_TARGET", "local")      # "local" | "android"
BASE_URL = f"http://{ESP_HOST}"

pytestmark = [
    pytest.mark.smoke,
    pytest.mark.skipif(not ENABLED, reason="set SELENIUM=1 and ESP_HOST to run"),
]


@pytest.fixture
def driver():
    """Build a WebDriver for the chosen target; quit it on teardown."""
    from selenium import webdriver

    opts = webdriver.ChromeOptions()
    if TARGET == "android":
        # Drive the real Chrome on an adb-connected Android device.
        opts.add_experimental_option("androidPackage", "com.android.chrome")
        serial = os.environ.get("ANDROID_SERIAL")
        if serial:
            opts.add_experimental_option("androidDeviceSerial", serial)
    else:
        opts.add_argument("--headless=new")
        opts.add_argument("--no-sandbox")

    d = webdriver.Chrome(options=opts)       # Selenium Manager fetches the driver
    d.set_page_load_timeout(15)
    try:
        yield d
    finally:
        d.quit()


def _uptime_seconds(driver) -> int:
    from selenium.webdriver.common.by import By
    from selenium.webdriver.support.ui import WebDriverWait
    from selenium.webdriver.support import expected_conditions as EC

    el = WebDriverWait(driver, 10).until(
        EC.visibility_of_element_located((By.XPATH, "//*[contains(text(), 'Uptime')]"))
    )
    m = re.search(r"Uptime\s+(\d+)\s*s", el.text)
    assert m, f"could not parse uptime from {el.text!r}"
    return int(m.group(1))


def test_page_loads(driver):
    """The page responds and shows its heading."""
    from selenium.webdriver.common.by import By
    from selenium.webdriver.support.ui import WebDriverWait
    from selenium.webdriver.support import expected_conditions as EC

    driver.get(BASE_URL)
    WebDriverWait(driver, 10).until(
        EC.visibility_of_element_located(
            (By.XPATH, "//*[contains(translate(., 'MOVEMENT', 'movement'), 'movement monitor')]")
        )
    )


def test_uptime_increases(driver):
    """The page is live: uptime grows between two reads."""
    driver.get(BASE_URL)
    first = _uptime_seconds(driver)
    time.sleep(3)
    driver.refresh()
    second = _uptime_seconds(driver)
    assert second > first, f"uptime did not advance: {first} -> {second}"


# --- Grow from here ---
# * status cards: find "Link A", "Link B", "Link C", "PIR at B" by XPath text.
# * sections: "Signal strength", "Spread", "Bandwidth test".
# * android: assert the page is usable at tablet width (responsive layout).
