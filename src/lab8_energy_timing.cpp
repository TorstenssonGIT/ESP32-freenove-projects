/* lab8_energy_timing.cpp  -  how long is a battery node awake?
 * -----------------------------------------------------------------------------
 *  Version: v8.9.1   (printed at power-on as "FW_VERSION ...")
 *    v8.9.1: third mode with a fixed IP address; a lost packet is sent again.
 *    v8.9.0: first version, normal and fast mode. Result: fast saved nothing.
 *
 *  Measures the times for the energy budget in lab8_kk3_energy.md, section 4.1
 *  (course method: measured times x datasheet currents).
 *
 *  The board acts as a battery node that wakes from deep sleep, connects to
 *  Wi-Fi, measures for one second, sends one packet and sleeps again. It runs
 *  30 cycles by itself, which takes about three minutes:
 *    cycles 1-10  mode=normal  the router is searched for on every wake-up
 *    cycles 11-20 mode=fast    channel and access point remembered from last time
 *    cycles 21-30 mode=static  as fast, and the IP address is also remembered, so
 *                              the router is not asked for one (no DHCP)
 *
 *  Hardware: any of the three boards, no extra wiring. Use board C: its INA226
 *  (Wire: SDA 1, SCL 2, 0x44) then also measures the current while awake.
 *  Board B must be running lab8_bandwidth.cpp, so that it can echo the packet.
 *  Use the normal serial port (UART bridge): it stays open during deep sleep.
 *
 *  Serial output (no SSID, password or MAC address is ever printed):
 *    CYCLE n=<1-30> mode=<normal|fast|static> ok=<0|1> boot_ms= connect_ms= sample_ms=
 *          calc_us= send_ms= echo=<0|1> awake_ms= i_ma=
 *    TIMING_SUMMARY mode=<normal|fast|static> n=<good cycles> echo_ok=<n>, then medians
 *    TIMING_DONE
 *
 *    boot_ms    wake-up until setup() starts (from the RTC clock, so approximate)
 *    connect_ms from setup() until the board has an IP address
 *    sample_ms  10 RSSI readings, 100 ms apart
 *    calc_us    median and standard deviation of the 10 readings
 *    send_ms    sending one UDP packet and getting the echo back
 *    awake_ms   the sum: the time to use in the energy budget
 * -----------------------------------------------------------------------------
 */
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <Wire.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sys/time.h>
#include <esp_sleep.h>
#include <esp_timer.h>
#include "lab8_credentials.h"   // router SSID and password come from NVS

constexpr char     KFwVer[]           = "8.9.1";
constexpr int      KCyclesPerMode     = 10;
constexpr int      KModes             = 3;
constexpr int      KCycles            = KModes * KCyclesPerMode;
constexpr const char* KModeNames[KModes] = {"normal", "fast", "static"};
constexpr uint64_t KSleepUs           = 2000000ULL;   // 2 s: short, so the RTC clock error stays small
constexpr uint32_t KConnectTimeoutMs  = 15000;
constexpr int      KRssiSamples       = 10;
constexpr uint32_t KRssiGapMs         = 100;
constexpr uint32_t KEchoTimeoutMs     = 200;          // per attempt
constexpr int      KEchoAttempts      = 3;
constexpr uint16_t KEchoPort          = 5001;
const IPAddress    KEchoIp(192, 168, 32, 51);         // board B (lab8-echo)

constexpr uint8_t  KInaSda = 1, KInaScl = 2, KInaAddress = 0x44;
constexpr float    KInaMaPerBit = 0.025f;             // 2.5 uV per bit / 0.1 ohm

struct Cycle {
    bool  ok;
    bool  echo;
    float bootMs, connectMs, sampleMs, calcUs, sendMs, awakeMs, currentMa;
};

// RTC memory keeps its contents during deep sleep.
RTC_DATA_ATTR int     cycleIndex = 0;
RTC_DATA_ATTR Cycle   cycles[KCycles];
RTC_DATA_ATTR int64_t sleepStartUs = 0;
RTC_DATA_ATTR bool    haveAccessPoint = false;
RTC_DATA_ATTR int32_t savedChannel = 0;
RTC_DATA_ATTR uint8_t savedBssid[6];
RTC_DATA_ATTR uint32_t savedIp = 0, savedGateway = 0, savedSubnet = 0;

WiFiUDP udp;
bool    finished = false;

// Clock that keeps running during deep sleep.
static int64_t rtcNowUs() {
    timeval now;
    gettimeofday(&now, nullptr);
    return static_cast<int64_t>(now.tv_sec) * 1000000LL + now.tv_usec;
}

static float msSince(int64_t startUs) {
    return static_cast<float>(esp_timer_get_time() - startUs) / 1000.0f;
}

static bool inaBegin() {
    Wire.begin(KInaSda, KInaScl);
    Wire.beginTransmission(KInaAddress);
    Wire.write(0x00);                                 // configuration register
    Wire.write(0x45);                                 // 16 averages, continuous
    Wire.write(0x27);
    return Wire.endTransmission() == 0;
}

static float inaCurrentMa() {
    Wire.beginTransmission(KInaAddress);
    Wire.write(0x01);                                 // shunt voltage register
    if (Wire.endTransmission(false) != 0) return NAN;
    if (Wire.requestFrom(static_cast<int>(KInaAddress), 2) != 2) return NAN;
    const int high = Wire.read();
    const int low  = Wire.read();
    return static_cast<int16_t>((high << 8) | low) * KInaMaPerBit;
}

static void startDeepSleep() {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    Serial.flush();
    esp_sleep_enable_timer_wakeup(KSleepUs);
    sleepStartUs = rtcNowUs();
    esp_deep_sleep_start();
}

// Median of one field over the successful cycles of one mode.
static float medianOf(int first, float Cycle::*field) {
    float values[KCyclesPerMode];
    int   count = 0;
    for (int i = first; i < first + KCyclesPerMode; i++) {
        if (cycles[i].ok) values[count++] = cycles[i].*field;
    }
    if (count == 0) return NAN;
    std::sort(values, values + count);
    return count % 2 ? values[count / 2]
                     : 0.5f * (values[count / 2 - 1] + values[count / 2]);
}

static void printSummary(const char* mode, int first) {
    int good = 0, echoes = 0;
    for (int i = first; i < first + KCyclesPerMode; i++) {
        good   += cycles[i].ok ? 1 : 0;
        echoes += cycles[i].echo ? 1 : 0;
    }
    Serial.printf("TIMING_SUMMARY mode=%s n=%d echo_ok=%d boot_ms=%.0f connect_ms=%.0f "
                  "sample_ms=%.0f calc_us=%.0f send_ms=%.1f awake_ms=%.0f i_ma=%.0f\n",
                  mode, good, echoes,
                  medianOf(first, &Cycle::bootMs), medianOf(first, &Cycle::connectMs),
                  medianOf(first, &Cycle::sampleMs), medianOf(first, &Cycle::calcUs),
                  medianOf(first, &Cycle::sendMs), medianOf(first, &Cycle::awakeMs),
                  medianOf(first, &Cycle::currentMa));
}

static bool connectWifi(const lab8::Credentials& creds, int mode) {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);                             // same setting as the main firmware
    if (mode == 2 && haveAccessPoint) {
        WiFi.config(IPAddress(savedIp), IPAddress(savedGateway), IPAddress(savedSubnet));
    }
    if (mode >= 1 && haveAccessPoint) {
        WiFi.begin(creds.routerSsid.c_str(), creds.routerPassword.c_str(), savedChannel, savedBssid);
    } else {
        WiFi.begin(creds.routerSsid.c_str(), creds.routerPassword.c_str());
    }
    const uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - start > KConnectTimeoutMs) return false;
        delay(1);
    }
    return true;
}

// Ten readings, 100 ms apart. Returns the mean current (NAN without an INA226).
static float sampleRssi(int8_t* rssi, bool hasIna) {
    float sum = 0;
    int   count = 0;
    for (int i = 0; i < KRssiSamples; i++) {
        delay(KRssiGapMs);
        rssi[i] = static_cast<int8_t>(WiFi.RSSI());
        const float current = hasIna ? inaCurrentMa() : NAN;
        if (!std::isnan(current)) { sum += current; count++; }
    }
    return count > 0 ? sum / count : NAN;
}

static void computeStats(int8_t* rssi, int& median, float& spread) {
    float sum = 0, squares = 0;
    for (int i = 0; i < KRssiSamples; i++) sum += rssi[i];
    const float mean = sum / KRssiSamples;
    for (int i = 0; i < KRssiSamples; i++) squares += (rssi[i] - mean) * (rssi[i] - mean);
    spread = std::sqrt(squares / KRssiSamples);
    std::sort(rssi, rssi + KRssiSamples);
    median = rssi[KRssiSamples / 2];
}

// The echo proves that the packet was delivered before the board sleeps.
static bool sendAndWaitForEcho(int median, float spread) {
    char message[48];
    const int length = snprintf(message, sizeof message, "ETIME rssi=%d sd=%.2f", median, spread);
    udp.begin(KEchoPort);
    for (int attempt = 0; attempt < KEchoAttempts; attempt++) {
        udp.beginPacket(KEchoIp, KEchoPort);
        udp.write(reinterpret_cast<const uint8_t*>(message), length);
        udp.endPacket();
        const uint32_t start = millis();
        while (millis() - start < KEchoTimeoutMs) {
            if (udp.parsePacket() > 0) return true;
            delay(1);
        }
    }
    return false;
}

void setup() {
    const int64_t setupStart = esp_timer_get_time();
    const int64_t rtcStart   = rtcNowUs();
    const bool    woke       = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER;

    Serial.begin(115200);

    if (!woke) {                                      // power-on or reset: start from the beginning
        delay(300);
        Serial.printf("FW_VERSION v%s\n", KFwVer);
        cycleIndex      = 0;
        haveAccessPoint = false;
        if (!lab8::loadCredentials().hasRouter()) {
            Serial.println("No router credentials in NVS - run the setup menu in the main firmware first.");
            finished = true;
            return;
        }
        Serial.printf("INA226 ok=%d\n", inaBegin() ? 1 : 0);
        Serial.printf("TIMING_START cycles=%d\n", KCycles);
        startDeepSleep();
    }

    const int mode = cycleIndex / KCyclesPerMode;     // 0 normal, 1 fast, 2 static
    Cycle& c = cycles[cycleIndex];
    c = Cycle();
    c.bootMs = static_cast<float>(rtcStart - sleepStartUs - static_cast<int64_t>(KSleepUs)) / 1000.0f;

    const lab8::Credentials creds = lab8::loadCredentials();
    c.ok        = connectWifi(creds, mode);
    c.connectMs = msSince(setupStart);

    if (c.ok) {
        savedChannel = WiFi.channel();
        memcpy(savedBssid, WiFi.BSSID(), sizeof savedBssid);
        savedIp      = static_cast<uint32_t>(WiFi.localIP());
        savedGateway = static_cast<uint32_t>(WiFi.gatewayIP());
        savedSubnet  = static_cast<uint32_t>(WiFi.subnetMask());
        haveAccessPoint = true;

        const bool hasIna = inaBegin();               // a fraction of a millisecond
        int8_t  rssi[KRssiSamples];
        int     median = 0;
        float   spread = 0;

        int64_t start = esp_timer_get_time();
        c.currentMa = sampleRssi(rssi, hasIna);
        c.sampleMs  = msSince(start);

        start = esp_timer_get_time();
        computeStats(rssi, median, spread);
        c.calcUs = static_cast<float>(esp_timer_get_time() - start);

        start = esp_timer_get_time();
        c.echo   = sendAndWaitForEcho(median, spread);
        c.sendMs = msSince(start);

        c.awakeMs = c.bootMs + msSince(setupStart);
    } else {
        haveAccessPoint = false;                      // search again next time
    }

    // Printed after the measurement, so it is not part of awake_ms.
    Serial.printf("\nCYCLE n=%d mode=%s ok=%d boot_ms=%.0f connect_ms=%.0f sample_ms=%.0f calc_us=%.0f "
                  "send_ms=%.1f echo=%d awake_ms=%.0f i_ma=%.0f\n",
                  cycleIndex + 1, KModeNames[mode], c.ok ? 1 : 0, c.bootMs, c.connectMs,
                  c.sampleMs, c.calcUs, c.sendMs, c.echo ? 1 : 0, c.awakeMs, c.currentMa);

    cycleIndex++;
    if (cycleIndex < KCycles) startDeepSleep();

    for (int m = 0; m < KModes; m++) printSummary(KModeNames[m], m * KCyclesPerMode);
    Serial.println("TIMING_DONE (press reset to run again)");
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    finished = true;
}

void loop() {
    if (finished) delay(1000);
}
