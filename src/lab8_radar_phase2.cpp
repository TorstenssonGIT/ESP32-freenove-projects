/* lab8_radar_phase2.cpp  -  Wi-Fi radar, phase 2: board A on the 3D-printed rig (rev F).
 * -----------------------------------------------------------------------------
 *  Version: v8.10.8   (printed at boot as "FW_VERSION ...", shown on the web page)
 *
 * Board A only, the router as a fixed source. Rev F rig: Ø250 mm parabolic
 * reflector (f = 3λ/4 = 93.75 mm), the motor shaft locked in a fixed spindle so the
 * WHOLE plate turns (ESP32, ULN2003, power bank, reflector, TMAG5273), magnet sunk
 * in a base spoke, TMAG under the plate at radius 50 mm, 6 mm gap. Battery mode:
 * 360 deg, always the same direction. No Serial when on battery -> results on the
 * on-board web page (polar view, θ0, FWHM, front-to-back) and as a log download.
 *
 * Implements FR-RADAR-1/-2/-3/-6 and NFR-RT-4/-9 (lab8_phase2.md 2), following
 * lab8_radar_reflector.md 6 and lab8_wifi_rt_design.md 4:
 *
 *   1. TMAG5273 index: found by I2C scan + manufacturer ID ('TI'), with clear
 *      diagnostics if missing (test S-9 failed in phase 1: "NOT FOUND").
 *   2. Self-calibration: homing + two full turns WITHOUT radio measurements.
 *      Measures half steps per turn index-to-index (two turns, must agree within
 *      +-2 half steps = +-1 full step), the background field per angle, the index
 *      peak and threshold, and the direction of rotation (sign of the tangential
 *      field change). Measurements start only if the calibration passes.
 *   3. Time-triggered angle cycles (NFR-RT-4): every cycle is 6 s and starts when
 *      UTC mod 6 s = 0 (NTP, smooth mode). A sweep is 24 angles (15 deg) = 144 s
 *      and starts when UTC mod 144 s = 0. The angle is computed from the cycle
 *      number, so a late cycle never shifts the angle scale.
 *        0.0-0.8 s  motor steps forward to the angle (coils on)
 *        0.8-1.0 s  settle, coils OFF            (hard deadline: at rest at 1.0 s)
 *        1.0-5.0 s  record router beacons        (promiscuous, filtered on BSSID)
 *        5.0-6.0 s  median/mean/spread, log line, TFT, web, buttons, Serial commands
 *   4. Beacon capture: the promiscuous callback keeps only beacons from the
 *      router's BSSID, with RSSI, channel and time. WiFi.RSSI() is not used.
 *      ~39 beacons per window at 102 ms -> the MEAN gives sub-dB resolution.
 *   5. Lost-step check: every pass of the magnet is located (field-weighted
 *      centroid) and compared with the calibrated index; the error is logged
 *      (index_err_steps, half steps) and the angle scale is re-referenced.
 *   6. Forward-only motion: every angle is approached clockwise (backlash).
 *   7. Channel changes are flagged (ch_flag=1 for the change cycle and the 2 after).
 *   8. On-board Gaussian fit after every sweep, on the latest sweep and on the
 *      average of all sweeps since calibration:
 *        P(θ) = A·exp(-(Δθ)²/(2σ²)) + C,  Δθ = θ - θ0 wrapped to ±180°
 *        FWHM = 2·sqrt(2·ln 2)·σ ≈ 2.355·σ;  front-to-back = max - min of the curve
 *      (grid search over θ0 and σ, A and C by linear least squares).
 *   9. Web page (port 80, local subnet only, no JavaScript; controls by POST only):
 *        /          polar radar view (inline SVG) + θ0, σ, FWHM, peak, floor, F/B, status
 *        /api/radar JSON of the same
 *        /control   pause/resume, recalibrate, reset average, set label, event log
 *        /files     JSON list of the raw CSV files in flash; /files?name=<file> downloads
 *                   one (tools/fetch_raw.py fetches all new ones)
 *        /log.txt   the stored SWEEP lines (ring buffer, 20 h with PSRAM), same format as
 *                   Serial: curl http://lab8-radar.local/log.txt > run.log   (or http://192.168.32.53/)
 *                   python tools/radar_analyze.py run.log
 *      Requests are answered only in the idle window (5.x-6.0 s, NFR-RT-9).
 *
 * Without the TMAG5273 the firmware runs open-loop like phase 1 (angles relative
 * to the start position, nominal 4076 half steps per turn) and says so.
 *
 * Board: Adafruit ESP32-S3 Reverse TFT Feather (5691, PCB antenna), 4 MB flash, 2 MB PSRAM.
 *   28BYJ-48 + ULN2003 : IN1 A1 (GPIO17), IN2 A2 (GPIO16), IN3 A3 (GPIO15), IN4 A4 (GPIO14)
 *                        ULN2003 + from the board's 5 V (USB) pin, shared GND, 470 µF at the driver
 *   STEMMA QT / Qwiic  : Wire, SDA GPIO3, SCL GPIO4, 100 kHz; powered by TFT_I2C_POWER (GPIO7) = HIGH
 *     TMAG5273 A1      : Adafruit 6489, addr 0x35, range ±40 mT (expected ~24 mT at 6 mm)
 *     second sensor    : not used by this firmware; its address is shown by TMAG_SCAN
 *     MAX17048 (0x36)  : on-board fuel gauge; powered from the LiPo, so it does NOT
 *                        answer the scan on USB / power bank (normal)
 *   TFT 240x135 ST7789 : CS 42, DC 40, RST 41, backlight 45 (on-board)
 *   Buttons            : D0 (GPIO0, low = pressed) pause/resume, D1 (GPIO1, high) recalibrate,
 *                        D2 (GPIO2, high) reset the sweep average
 *
 * Angle convention: angle = plate position in the direction the plate turns,
 * counted from the index; the index (TMAG over the magnet) is KIndexDeg = 180 deg.
 * Place the magnet spoke so that the reflector opening faces the router at the
 * index, as in phase 1. Note: with the shaft locked, the plate turns the OPPOSITE
 * way to a free shaft; rot_sig at calibration records which way it actually turns.
 *
 * Serial output (one line per event, key=value, parsed by tools/radar_analyze.py):
 *   FW_VERSION v8.10.8
 *   TMAG_SCAN found=<addr list> tmag=<0x35|none> id_ok=<0|1>
 *   TIME_SYNC ok=<0|1> utc=<epoch> local=<YYYY-MM-DD HH:MM:SS>
 *   ROUTER found=<0|1> ch=<c>            (the BSSID is never printed: no MACs out)
 *   CAL_INDEX n=<k> pos=<half steps> peak_mt=<f> rot_sig=<+X|-Y..>
 *   CAL_BG angle_deg=<d> field_mt=<f>                       (one per angle)
 *   RADAR_CAL ok=<0|1> steps_per_turn=<f> turn1=<n> turn2=<n> bg_mt=<f>
 *             peak_mt=<f> thr_mt=<f> rot=<consistent|MIXED> reason=<text>
 *   RADAR_HOME ok=<0|1> index_field_mt=<f>       (phase-1 compatible summary)
 *   INDEX pos=<half steps> err_steps=<e> field_mt=<f> rot_sig=<..>
 *   SWEEP turn=<t> angle_deg=<d> rssi_dbm=<median> rssi_spread_db=<sd> n=<beacons>
 *         ch=<c> field_mt=<f> index_err_steps=<e> rssi_mean_dbm=<f> ch_flag=<0|1>
 *         cycle=<n> jitter_us=<us> at_rest=<0|1> label=<text>
 *   SWEEP_DONE turn=<t> n_angles=<k> peak_deg=<d> peak_dbm=<f> dip_deg=<d>
 *              dip_dbm=<f> fb_db=<f> theta0_centroid_deg=<f>
 *   FIT which=<last|avg> sweeps=<n> theta0_deg=<f> sigma_deg=<f> fwhm_deg=<f>
 *       peak_db=<f> floor_dbm=<f> rms_db=<f> fb_db=<f> ok=<0|1>
 *       (peak = A, lobe height above the floor; floor = C, leakage + room. Named so
 *        they are not mixed up with boards A and C.)
 *   DEADLINE_MISS what=<motor|window> by_us=<us>
 *
 * Serial commands (read in the 5.0-6.0 s window):
 *   p          pause / resume (coils off while paused)
 *   k          re-run the self-calibration (about 30 s)
 *   l <text>   set the run label (e.g. "l noref", "l parab_f94"), max 15 chars
 *   r          reset the sweep average (also done by every calibration)
 *   s          status line
 *   h          help
 *   'c' within 3 s of boot opens the Wi-Fi setup menu (credentials in NVS).
 *
 * Offline analysis: python tools/radar_analyze.py <log>  (Gaussian fit per sweep set)
 *
 * platformio.ini:  build_src_filter = -<*> +<lab8_radar_phase2.cpp>
 * -----------------------------------------------------------------------------
 */
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Wire.h>
#include <AccelStepper.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <esp_wifi.h>
#include <esp_timer.h>
#include <esp_sntp.h>
#include <sys/time.h>
#include <time.h>
#include <math.h>
#include <algorithm>
#include "lab8_credentials.h"   // router SSID/pass come from NVS (not hard-coded)
#include "lab8_radar_data_logger.h"  // raw CSV files in LittleFS (10-minute files)

constexpr char KFwVer[] = "8.10.8";

// ---------------------------------------------------------------------------
//  Settings
// ---------------------------------------------------------------------------
constexpr const char* KHostName = "lab8-radar";   // DHCP reservation 192.168.32.53 (A = .50, B = .51, C = .52)
constexpr const char* KTimeZone = "CET-1CEST,M3.5.0,M10.5.0/3";
constexpr uint32_t    KWifiTimeoutMs = 20000;
constexpr uint32_t    KTimeTimeoutMs = 15000;

// Buttons on the Reverse TFT Feather
constexpr uint8_t KBtnD0 = 0, KBtnD1 = 1, KBtnD2 = 2;   // D0 active LOW, D1/D2 active HIGH
constexpr uint8_t KFuelGauge = 0x36;                     // MAX17048

// Motor: 28BYJ-48 + ULN2003, pin order IN1, IN3, IN2, IN4 for AccelStepper.
constexpr uint8_t KIn1 = A1, KIn2 = A2, KIn3 = A3, KIn4 = A4;   // GPIO 17, 16, 15, 14
constexpr long    KNominalHalfStepsPerTurn = 4076;  // fallback when no index (HW-7: measured 4076)
// 15 deg = 170 half steps must finish in 0.8 s: triangle profile t = 2*sqrt(d/a)
//   a = 1500 half steps/s^2 -> t = 2*sqrt(170/1500) = 0.67 s; peak speed ~500 (< 15 rpm = 1019).
constexpr float   KMaxSpeed = 500.0f;    // half steps/s (~7.4 rpm)
constexpr float   KAccel    = 1500.0f;   // half steps/s^2
constexpr float   KCalSpeed = 300.0f;    // constant speed for calibration turns

// TMAG5273 index sensor on STEMMA QT (Wire, GPIO 3/4)
constexpr uint32_t KSensorHz  = 100000;
constexpr uint8_t  KTmagAddrs[] = {0x35, 0x22, 0x78};  // A1 (expected), B1, C1 (D1 = 0x44 left
                                                        // out: that is the SHT31-D's address)
// SHT31-D temperature/humidity (Qwiic), for the steam test (8.6b, HW-8b/9b)
constexpr uint8_t  KShtAddrs[] = {0x45, 0x44};          // ADR high = 0x45 (lab setup), low = 0x44
constexpr uint8_t  KTmagDeviceConfig2 = 0x01;
constexpr uint8_t  KTmagSensorConfig1 = 0x02;
constexpr uint8_t  KTmagSensorConfig2 = 0x03;
constexpr uint8_t  KTmagManufLsb      = 0x0E;   // 0x49 'I'
constexpr uint8_t  KTmagManufMsb      = 0x0F;   // 0x54 'T'
constexpr uint8_t  KTmagXMsb          = 0x12;   // X, Y, Z results (6 bytes)
constexpr float    KTmagRangeMt       = 40.0f;  // A1: ±40 mT (SENSOR_CONFIG_2 range bits = 0)
constexpr uint8_t  KTmagRangeBits     = 0x00;   // 0x03 would select ±80 mT
constexpr uint32_t KTmagIntervalUs    = 3000;   // field sampling while turning
constexpr float    KMinIndexRiseMt    = 2.0f;   // peak must be this far above background

// Calibration acceptance (lab8_radar_reflector.md 6)
constexpr long     KCalTurnTolHalf = 2;         // two turns agree within +-1 full step
constexpr float    KCalNominalTol  = 0.05f;     // within 5 % of the nominal 4076
constexpr long     KMaxReferenceHalf = 40;      // larger index error -> log, do not re-reference

// Measurement plan (lab8_wifi_rt_design.md 4.1-4.2)
constexpr int      KAngles     = 24;            // 15 deg steps
constexpr uint32_t KCycleS     = 6;
constexpr int64_t  KCycleUs    = (int64_t)KCycleS * 1000000;
constexpr int64_t  KMotorEndUs = 800000;        // motor must be done by 0.8 s
constexpr int64_t  KRestUs     = 1000000;       // hard: at rest at 1.0 s
constexpr int64_t  KWinEndUs   = 5000000;       // window 1.0-5.0 s
constexpr float    KIndexDeg   = 180.0f;        // magnet index = reflector faces router
constexpr int      KChFlagCycles = 3;           // change cycle + 2 after

// Beacon buffer
constexpr int      KMaxBeacons = 128;           // ~39 expected per 4 s window

// Web page and log
constexpr uint16_t KWebPort  = 80;
constexpr int      KLogRecsPsram = 12000;       // up to 12000 x 6 s = 20 h (PSRAM permitting)
constexpr int      KLogRecsHeap  = 1440;        // 1440 x 6 s = 2.4 h without PSRAM
constexpr int64_t  KWebStopBeforeCycleUs = 30000;  // stop serving 30 ms before a cycle

// ---------------------------------------------------------------------------
//  State
// ---------------------------------------------------------------------------
Adafruit_ST7789 tft(TFT_CS, TFT_DC, TFT_RST);
AccelStepper motor(AccelStepper::HALF4WIRE, KIn1, KIn3, KIn2, KIn4);

static bool   g_hasFuel = false;
static char   g_status[2][24] = {"", ""};    // two status rows on the TFT
static uint8_t g_tmagAddr = 0;            // 0 = not found
static bool   g_calOk = false;            // true -> angle scale referenced to the index
static float  g_stepsPerTurn = KNominalHalfStepsPerTurn;
// Open-loop half steps per turn (no TMAG). Stored in NVS ("radar"/"spt") and set
// on /control: the night run drifted +3.95 deg/turn with 4076, i.e. the plate
// needs ~4121 half steps per real turn (radar_analyze.py --derotate measures it).
static float  g_openLoopSpt = KNominalHalfStepsPerTurn;
static double g_indexPos = 0;             // half-step position of the index (angle KIndexDeg)
static float  g_bgMt = 0, g_peakMt = 0, g_thrMt = 0;
static char   g_rotSig[4] = "?";          // e.g. "+X": axis and sign of the field change at the index
static float  g_bgPerAngle[KAngles];
static long   g_lastIndexErr = 0;
static bool   g_paused = false;
static bool   g_recalRequested = false;
static char   g_label[16] = "phase2";

static uint8_t g_bssid[6] = {0};
static volatile bool g_capture = false;

struct Beacon { int64_t tUs; int8_t rssi; uint8_t ch; };
static Beacon       g_beacons[KMaxBeacons];
static volatile int g_beaconCount = 0;
static portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;

static int   g_lastCh = -1;
static int   g_chFlagLeft = 0;

// Per-sweep results for the on-board estimate.
static float g_sweepMean[KAngles];
static bool  g_sweepHave[KAngles];
static long  g_sweep0 = -1;               // first sweep number since start (turn 1)
static int64_t g_skipUntil = 0;           // pre-positioned for this cycle; skip earlier ones

// Average of all sweeps since calibration (or 'r').
static double g_avgSum[KAngles];
static int    g_avgCnt[KAngles];
static int    g_sweepsDone = 0;

struct Fit { bool ok; float theta0, sigma, a, c, rms, fb; int n; };
static Fit g_fitLast{false, 0, 0, 0, 0, 0, 0, 0}, g_fitAvg{false, 0, 0, 0, 0, 0, 0, 0};
static float g_centroidLast = NAN;

// Log ring buffer: one record per angle cycle, printed as SWEEP lines on /log.txt.
struct LogRec {
    int64_t cycle; float mean, sd, field, measAngle; int32_t turn;
    int16_t indexErr; int8_t median; uint8_t n, ch, angleIdx, flags;  // flags: 1 ch_flag, 2 at_rest, 4 heater
    int32_t jitterUs;
    float tempC, rh;                     // SHT31-D at the end of the window (NAN if none)
    char label[16];
};
static LogRec* g_log = nullptr;
static int     g_logHead = 0, g_logCount = 0;
static int     g_logCap = KLogRecsHeap;         // set at boot from what could be allocated

static WebServer server(KWebPort);
static RadarDataLogger g_csv;
static bool      g_webOn = false;

// Event log: every Serial line also goes to a ring shown on the web page, because
// on battery there is no Serial monitor. SWEEP lines are left out (see /log.txt).
constexpr int KEvLines = 40, KEvLen = 240;
static char g_ev[KEvLines][KEvLen];
static int  g_evHead = 0, g_evCount = 0;
static void evStore(const char* line) {
    if (strncmp(line, "SWEEP ", 6) == 0) return;               // measurement data: see /log.txt
    char stamp[12] = "";
    time_t now = time(nullptr);
    if (now > 1767225600) { struct tm lt; localtime_r(&now, &lt); strftime(stamp, sizeof stamp, "%H:%M:%S ", &lt); }
    snprintf(g_ev[g_evHead], KEvLen, "%s%s", stamp, line);
    size_t n = strlen(g_ev[g_evHead]);
    while (n && (g_ev[g_evHead][n - 1] == '\n' || g_ev[g_evHead][n - 1] == '\r')) g_ev[g_evHead][--n] = 0;
    g_evHead = (g_evHead + 1) % KEvLines;
    if (g_evCount < KEvLines) g_evCount++;
}
static void ev(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void ev(const char* fmt, ...) {
    char b[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    Serial.print(b);
    evStore(b);
}
static void evln(const char* text) { ev("%s\n", text); }

// ---------------------------------------------------------------------------
//  Time (UTC microseconds) - NTP in smooth mode, never stepped after first sync
// ---------------------------------------------------------------------------
static int64_t utcUs() {
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    return (int64_t)tv.tv_sec * 1000000 + tv.tv_usec;
}
static bool timeValid() { return time(nullptr) > 1767225600; }  // after 2026-01-01

// Sleep until an absolute UTC time: coarse vTaskDelay, then spin the last 2 ms.
// Returns the lateness in µs (>= 0).
static int64_t waitUntilUtc(int64_t targetUs) {
    for (;;) {
        int64_t left = targetUs - utcUs();
        if (left <= 0) return -left;
        if (left > 3000) vTaskDelay(pdMS_TO_TICKS((left - 2000) / 1000));
    }
}

// ---------------------------------------------------------------------------
//  Beacon capture (promiscuous, management frames, filtered on BSSID)
// ---------------------------------------------------------------------------
static void IRAM_ATTR onPromisc(void* buf, wifi_promiscuous_pkt_type_t type) {
    if (!g_capture || type != WIFI_PKT_MGMT) return;
    const wifi_promiscuous_pkt_t* p = (const wifi_promiscuous_pkt_t*)buf;
    if (p->rx_ctrl.sig_len < 24) return;
    const uint8_t* f = p->payload;
    if (f[0] != 0x80) return;                         // beacon (type 0, subtype 8)
    if (memcmp(f + 16, g_bssid, 6) != 0) return;      // addr3 = BSSID
    portENTER_CRITICAL_ISR(&g_mux);
    int i = g_beaconCount;
    if (i < KMaxBeacons) {
        g_beacons[i].tUs  = esp_timer_get_time();
        g_beacons[i].rssi = (int8_t)p->rx_ctrl.rssi;
        g_beacons[i].ch   = (uint8_t)p->rx_ctrl.channel;
        g_beaconCount = i + 1;
    }
    portEXIT_CRITICAL_ISR(&g_mux);
}

static void startCapture() {
    portENTER_CRITICAL(&g_mux);
    g_beaconCount = 0;
    portEXIT_CRITICAL(&g_mux);
    g_capture = true;
}
static int stopCapture(Beacon* out) {
    g_capture = false;
    portENTER_CRITICAL(&g_mux);
    int n = g_beaconCount;
    memcpy(out, g_beacons, sizeof(Beacon) * n);
    portEXIT_CRITICAL(&g_mux);
    return n;
}

// ---------------------------------------------------------------------------
//  TMAG5273 on Wire (STEMMA QT)
// ---------------------------------------------------------------------------
static bool wrReg(uint8_t addr, uint8_t reg, uint8_t val) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
}
static bool rdRegs(uint8_t addr, uint8_t reg, uint8_t* buf, uint8_t n) {
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((int)addr, (int)n) != n) return false;
    for (uint8_t i = 0; i < n; i++) buf[i] = Wire.read();
    return true;
}

// Scan the bus, report what answers, and accept a TMAG only if its ID reads "TI".
static uint8_t findTmag() {
    String found;
    for (uint8_t a = 0x08; a < 0x78; a++) {
        Wire.beginTransmission(a);
        if (Wire.endTransmission() == 0) { found += String("0x") + String(a, HEX) + ","; }
    }
    if (found.length()) found.remove(found.length() - 1); else found = "none";

    uint8_t addr = 0;
    bool idOk = false;
    for (uint8_t a : KTmagAddrs) {
        uint8_t id[2];
        if (rdRegs(a, KTmagManufLsb, id, 2) && id[0] == 0x49 && id[1] == 0x54) {
            addr = a; idOk = true; break;
        }
    }
    ev("TMAG_SCAN found=%s tmag=%s id_ok=%d\n", found.c_str(),
                  addr ? String("0x" + String(addr, HEX)).c_str() : "none", idOk ? 1 : 0);
    if (!addr) {
        evln("TMAG5273 NOT FOUND: check the STEMMA QT cable (GPIO 3/4, power from GPIO 7), the "
             "sensor's power LED, and try the TMAG alone on the bus. Running OPEN-LOOP.");
        return 0;
    }
    bool ok = wrReg(addr, KTmagSensorConfig1, 0x70)   // X, Y, Z on
           && wrReg(addr, KTmagSensorConfig2, KTmagRangeBits)   // ±40 mT (A1)
           && wrReg(addr, KTmagDeviceConfig2, 0x02);  // continuous
    if (!ok) { evln("TMAG5273 config write FAILED -> OPEN-LOOP"); return 0; }
    delay(5);
    return addr;
}

// ---------------------------------------------------------------------------
//  SHT31-D (single shot, high repeatability, no clock stretching; CRC-8 0x31)
//    T = -45 + 175 * raw / 65535 °C,  RH = 100 * raw / 65535 %
// ---------------------------------------------------------------------------
static uint8_t g_shtAddr = 0;
static bool    g_heater = false;
static float   g_tempC = NAN, g_rh = NAN;

static uint8_t shtCrc(const uint8_t* d) {
    uint8_t c = 0xFF;
    for (int i = 0; i < 2; i++) {
        c ^= d[i];
        for (int b = 0; b < 8; b++) c = (c & 0x80) ? (uint8_t)((c << 1) ^ 0x31) : (uint8_t)(c << 1);
    }
    return c;
}
static bool shtCmd(uint8_t addr, uint16_t cmd) {
    Wire.beginTransmission(addr);
    Wire.write(cmd >> 8); Wire.write(cmd & 0xFF);
    return Wire.endTransmission() == 0;
}
static uint8_t findSht() {
    for (uint8_t a : KShtAddrs) {
        uint8_t d[3];
        if (!shtCmd(a, 0xF32D)) continue;                    // read status register
        delay(2);
        if (Wire.requestFrom((int)a, 3) != 3) continue;
        for (int i = 0; i < 3; i++) d[i] = Wire.read();
        if (shtCrc(d) == d[2]) return a;                     // valid CRC -> it is an SHT3x
    }
    return 0;
}
static bool readSht(float& t, float& rh) {
    t = rh = NAN;
    if (!g_shtAddr || !shtCmd(g_shtAddr, 0x2400)) return false;   // single shot, high rep.
    delay(16);                                                    // max 15.5 ms
    uint8_t d[6];
    if (Wire.requestFrom((int)g_shtAddr, 6) != 6) return false;
    for (int i = 0; i < 6; i++) d[i] = Wire.read();
    if (shtCrc(d) != d[2] || shtCrc(d + 3) != d[5]) return false;
    t  = -45.0f + 175.0f * ((d[0] << 8) | d[1]) / 65535.0f;
    rh = 100.0f * ((d[3] << 8) | d[4]) / 65535.0f;
    return true;
}
static void setHeater(bool on) {
    if (!g_shtAddr) return;
    if (shtCmd(g_shtAddr, on ? 0x306D : 0x3066)) g_heater = on;
}

struct Field { float x, y, z, mag; };
static bool readField(Field& f) {
    uint8_t d[6];
    if (!g_tmagAddr || !rdRegs(g_tmagAddr, KTmagXMsb, d, 6)) return false;
    const float s = KTmagRangeMt / 32768.0f;
    f.x = (int16_t)((d[0] << 8) | d[1]) * s;
    f.y = (int16_t)((d[2] << 8) | d[3]) * s;
    f.z = (int16_t)((d[4] << 8) | d[5]) * s;
    f.mag = sqrtf(f.x * f.x + f.y * f.y + f.z * f.z);
    return true;
}

// ---------------------------------------------------------------------------
//  Index detector: field above threshold -> collect a field-weighted centroid of
//  the step position; when it falls below again, one index pass is complete.
//  rot_sig = axis (X/Y) with the largest change entry->exit, and its sign:
//  the same sign on every pass means the same direction of rotation.
// ---------------------------------------------------------------------------
struct IndexDetector {
    float thr = 0;
    bool  in = false;
    double sumW = 0, sumWPos = 0;
    float maxMag = 0;
    Field entry{};
    void reset(float threshold) { thr = threshold; in = false; sumW = sumWPos = 0; maxMag = 0; }
    // Returns true when a pass ends; pos/peak/sig are filled in.
    bool feed(const Field& f, long pos, double& outPos, float& outPeak, char* outSig) {
        if (!in) {
            if (f.mag > thr) { in = true; sumW = sumWPos = 0; maxMag = 0; entry = f; }
            else return false;
        }
        if (f.mag > thr) {
            double w = f.mag - thr;
            sumW += w; sumWPos += w * pos;
            if (f.mag > maxMag) maxMag = f.mag;
            return false;
        }
        in = false;                                           // fell below: pass done
        if (sumW <= 0) return false;
        outPos = sumWPos / sumW;
        outPeak = maxMag;
        float dx = f.x - entry.x, dy = f.y - entry.y;
        bool useX = fabsf(dx) >= fabsf(dy);
        float d = useX ? dx : dy;
        snprintf(outSig, 4, "%c%c", d >= 0 ? '+' : '-', useX ? 'X' : 'Y');
        return true;
    }
};
static IndexDetector g_idx;

// ---------------------------------------------------------------------------
//  Angles <-> positions (forward only)
// ---------------------------------------------------------------------------
static float angleOfPos(double pos) {
    double a = KIndexDeg + (pos - g_indexPos) * 360.0 / g_stepsPerTurn;
    a = fmod(a, 360.0);
    if (a < 0) a += 360.0;
    return (float)a;
}
// Smallest position >= current that shows the given angle.
static long forwardTarget(float angleDeg) {
    double rel = (angleDeg - KIndexDeg) * g_stepsPerTurn / 360.0;   // from the index
    double base = g_indexPos + rel;
    double cur = (double)motor.currentPosition();
    double k = ceil((cur - base) / g_stepsPerTurn - 1e-9);
    return lround(base + k * g_stepsPerTurn);
}

// Handle one completed index pass during measuring: log + re-reference.
static void onIndexPass(double pos, float peak, const char* sig) {
    double k = round((pos - g_indexPos) / g_stepsPerTurn);
    double expected = g_indexPos + k * g_stepsPerTurn;
    long err = lround(pos - expected);
    g_lastIndexErr = err;
    bool rotOk = strcmp(sig, g_rotSig) == 0;
    ev("INDEX pos=%.1f err_steps=%ld field_mt=%.1f rot_sig=%s rot_ok=%d\n",
                  pos, err, peak, sig, rotOk ? 1 : 0);
    if (labs(err) <= KMaxReferenceHalf) g_indexPos = expected + err;  // re-reference
    else ev("INDEX_REJECT err_steps=%ld (> %ld, not re-referenced)\n", err, KMaxReferenceHalf);
}

// Move forward to target; sample the field and feed the index detector.
// Stops at the target or at deadlineUtcUs (returns false if the deadline hit first).
static bool moveTo(long target, int64_t deadlineUtcUs) {
    motor.enableOutputs();
    motor.moveTo(target);
    int64_t lastSample = 0;
    while (motor.distanceToGo() != 0) {
        motor.run();
        if (deadlineUtcUs && utcUs() > deadlineUtcUs) return false;
        if (g_calOk) {
            int64_t now = esp_timer_get_time();
            if (now - lastSample >= KTmagIntervalUs) {
                lastSample = now;
                Field f;
                double p; float pk; char sig[4];
                if (readField(f) && g_idx.feed(f, motor.currentPosition(), p, pk, sig))
                    onIndexPass(p, pk, sig);
            }
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
//  Self-calibration (homing + 2 turns, no radio measurement)
// ---------------------------------------------------------------------------
static void resetAverage();
static void lcdLine(uint8_t row, const char* text);
static bool runCalibration() {
    g_calOk = false;
    resetAverage();
    g_capture = false;
    if (!g_tmagAddr) {
        evln("RADAR_CAL ok=0 reason=no_tmag (open-loop, angle 0 = start position)");
        evln("RADAR_HOME skipped=1 (open-loop, angle_deg is relative to start)");
        g_stepsPerTurn = g_openLoopSpt;
        g_indexPos = motor.currentPosition() + KIndexDeg / 360.0 * g_stepsPerTurn;  // start = 0 deg
        return false;
    }
    lcdLine(0, "Calibrating...");
    lcdLine(1, "2 turns, ~45 s");

    // Pass 1: ~1.1 turns at constant speed: background (median) and peak.
    const long turnN = KNominalHalfStepsPerTurn;
    const int  kMaxS = 2400;
    static float mags[kMaxS];
    int ns = 0;
    float peak = 0;
    motor.enableOutputs();
    motor.setMaxSpeed(KCalSpeed);
    motor.setSpeed(KCalSpeed);
    long start = motor.currentPosition();
    int64_t last = 0;
    while (motor.currentPosition() < start + turnN + turnN / 10) {
        motor.runSpeed();
        int64_t now = esp_timer_get_time();
        if (now - last >= KTmagIntervalUs) {
            last = now;
            Field f;
            if (readField(f)) {
                if (ns < kMaxS) mags[ns++] = f.mag;
                if (f.mag > peak) peak = f.mag;
            }
        }
    }
    if (ns < 50) {
        evln("RADAR_CAL ok=0 reason=tmag_read_failed");
        return false;
    }
    std::sort(mags, mags + ns);
    float bg = mags[ns / 2];
    if (peak - bg < KMinIndexRiseMt) {
        ev("RADAR_CAL ok=0 reason=no_magnet bg_mt=%.2f peak_mt=%.2f "
                      "(magnet 6-8 mm from the chip, at its height?)\n", bg, peak);
        evln("RADAR_HOME ok=0 (no magnet field - check TMAG / magnet)");
        return false;
    }
    float thr = bg + 0.5f * (peak - bg);

    // Pass 2: three index passes (home + 2 full turns), background per angle.
    IndexDetector det;
    det.reset(thr);
    double pos[3];
    char sig[3][4];
    float pk[3];
    int nIdx = 0;
    double bgSum[KAngles] = {0};
    int bgCnt[KAngles] = {0};
    long limit = motor.currentPosition() + 3 * turnN + turnN / 2;
    bool armed = false;                                     // never start inside a peak
    last = 0;
    while (nIdx < 3 && motor.currentPosition() < limit) {
        motor.runSpeed();
        int64_t now = esp_timer_get_time();
        if (now - last < KTmagIntervalUs) continue;
        last = now;
        Field f;
        if (!readField(f)) continue;
        if (!armed) { armed = f.mag < thr; continue; }
        long p = motor.currentPosition();
        if (nIdx >= 1) {                                    // background per angle, after homing
            double rel = (p - pos[0]) * 360.0 / turnN + KIndexDeg;
            int bin = ((int)lround(rel / (360.0 / KAngles))) % KAngles;
            if (bin < 0) bin += KAngles;
            bgSum[bin] += f.mag; bgCnt[bin]++;
        }
        double cp; float cpk; char cs[4];
        if (det.feed(f, p, cp, cpk, cs)) {
            pos[nIdx] = cp; pk[nIdx] = cpk; strcpy(sig[nIdx], cs);
            ev("CAL_INDEX n=%d pos=%.1f peak_mt=%.1f rot_sig=%s\n", nIdx, cp, cpk, cs);
            nIdx++;
        }
    }
    motor.disableOutputs();
    motor.setCurrentPosition(motor.currentPosition());     // reset speed state after runSpeed()
    motor.setMaxSpeed(KMaxSpeed);
    motor.setAcceleration(KAccel);
    if (nIdx < 3) {
        ev("RADAR_CAL ok=0 reason=index_passes_%d_of_3\n", nIdx);
        return false;
    }
    long t1 = lround(pos[1] - pos[0]);
    long t2 = lround(pos[2] - pos[1]);
    float spt = (float)((pos[2] - pos[0]) / 2.0);
    bool rotSame = strcmp(sig[0], sig[1]) == 0 && strcmp(sig[1], sig[2]) == 0;
    const char* reason = "none";
    bool ok = true;
    if (labs(t1 - t2) > KCalTurnTolHalf) { ok = false; reason = "turns_differ"; }
    else if (fabsf(spt - KNominalHalfStepsPerTurn) > KCalNominalTol * KNominalHalfStepsPerTurn) {
        ok = false; reason = "steps_per_turn_off_nominal";
    } else if (!rotSame) { ok = false; reason = "rotation_sign_mixed"; }

    for (int i = 0; i < KAngles; i++) {
        g_bgPerAngle[i] = bgCnt[i] ? (float)(bgSum[i] / bgCnt[i]) : NAN;
        ev("CAL_BG angle_deg=%d field_mt=%.2f\n", i * 360 / KAngles, g_bgPerAngle[i]);
    }
    float peakAvg = (pk[0] + pk[1] + pk[2]) / 3.0f;
    ev("RADAR_CAL ok=%d steps_per_turn=%.1f turn1=%ld turn2=%ld bg_mt=%.2f "
                  "peak_mt=%.1f thr_mt=%.1f rot=%s rot_sig=%s reason=%s\n",
                  ok ? 1 : 0, spt, t1, t2, bg, peakAvg, thr, rotSame ? "consistent" : "MIXED",
                  sig[2], reason);
    ev("RADAR_HOME ok=%d index_field_mt=%.1f\n", ok ? 1 : 0, peakAvg);
    if (!ok) return false;

    g_stepsPerTurn = spt;
    g_indexPos = pos[2];
    g_bgMt = bg; g_peakMt = peakAvg; g_thrMt = thr;
    strcpy(g_rotSig, sig[2]);
    g_idx.reset(thr);
    g_calOk = true;
    return true;
}

// ---------------------------------------------------------------------------
//  Statistics and output
// ---------------------------------------------------------------------------
struct WindowStats { int n; int median; float mean; float sd; int ch; bool chMixed; };

static WindowStats stats(const Beacon* b, int n) {
    WindowStats s{n, 0, NAN, 0, -1, false};
    if (n == 0) return s;
    int8_t v[KMaxBeacons];
    double sum = 0;
    for (int i = 0; i < n; i++) {
        v[i] = b[i].rssi; sum += v[i];
        if (s.ch < 0) s.ch = b[i].ch; else if (b[i].ch != s.ch) s.chMixed = true;
    }
    s.mean = (float)(sum / n);
    double var = 0;
    for (int i = 0; i < n; i++) { double d = v[i] - s.mean; var += d * d; }
    s.sd = sqrtf((float)(var / n));
    std::sort(v, v + n);
    s.median = v[n / 2];
    return s;
}

// Status rows on the TFT (kept short: 16 characters at size 1 fit the right panel).
static void drawTft();
static void lcdLine(uint8_t row, const char* text) {
    if (row > 1 || strcmp(g_status[row], text) == 0) return;   // unchanged: no redraw
    strlcpy(g_status[row], text, sizeof g_status[row]);
    drawTft();
}

// ---------------------------------------------------------------------------
//  Gaussian fit with floor on a circular angle axis
//    P(θ) = A·exp(-Δθ²/(2σ²)) + C,  Δθ = θ - θ0 wrapped to ±180°
//  For fixed θ0 and σ, A and C follow from linear least squares:
//    [Σg² Σg][A]   [Σg·y]
//    [Σg  n ][C] = [Σy  ]
//  θ0 and σ by grid search (2° steps), then a 0.25° refinement around the best.
// ---------------------------------------------------------------------------
static float wrap180(float d) {
    d = fmodf(d + 540.0f, 360.0f);
    if (d < 0) d += 360.0f;
    return d - 180.0f;
}

// Least squares for A and C with the Gaussian values g[] given (all float: the
// ESP32-S3 has a single-precision FPU; double is software-emulated and made the
// first version take ~15 s per sweep, which skipped the next angle cycles).
static bool lsqAC(const float* g, const float* y, int n, float& a, float& c, float& sse) {
    float sgg = 0, sg1 = 0, sgy = 0, sy = 0;
    for (int i = 0; i < n; i++) { sgg += g[i] * g[i]; sg1 += g[i]; sgy += g[i] * y[i]; sy += y[i]; }
    float det = sgg * n - sg1 * sg1;
    if (fabsf(det) < 1e-6f) return false;
    a = (sgy * n - sg1 * sy) / det;
    c = (sgg * sy - sg1 * sgy) / det;
    float e = 0;
    for (int i = 0; i < n; i++) { float r = y[i] - (a * g[i] + c); e += r * r; }
    sse = e;
    return a > 0;
}

static Fit fitGauss(const float* yIn, const bool* have) {
    Fit f{false, 0, 0, 0, 0, 0, 0, 0};
    int thDeg[KAngles];
    float y[KAngles];
    int n = 0;
    float mx = -200, mn = 200, ym = 0;
    for (int i = 0; i < KAngles; i++) {
        if (!have[i]) continue;
        thDeg[n] = i * 360 / KAngles; y[n] = yIn[i];
        mx = fmaxf(mx, y[n]); mn = fminf(mn, y[n]); ym += y[n];
        n++;
    }
    f.n = n;
    if (n < 6) return f;
    f.fb = mx - mn;
    ym /= n;
    for (int i = 0; i < n; i++) y[i] -= ym;          // centre: better float precision

    float best = INFINITY, bt = 0, bs = 0, ba = 0, bc = 0;
    float g[KAngles];
    // Coarse grid: θ0 in 2° steps, σ in 2° steps. All Δθ are whole degrees, so
    // one exp table per σ (181 values) replaces 24 exp() calls per grid point.
    static float tab[181];
    for (int sg = 8; sg <= 120; sg += 2) {
        const float k = -1.0f / (2.0f * sg * sg);
        for (int d = 0; d <= 180; d++) tab[d] = expf(k * d * d);
        for (int t0 = 0; t0 < 360; t0 += 2) {
            for (int i = 0; i < n; i++) {
                int d = abs(thDeg[i] - t0) % 360;
                if (d > 180) d = 360 - d;
                g[i] = tab[d];
            }
            float a, c, e;
            if (lsqAC(g, y, n, a, c, e) && e < best) { best = e; bt = t0; bs = sg; ba = a; bc = c; }
        }
    }
    if (!isfinite(best)) return f;
    // Fine: 0.25° around the best (17 x 17 points, direct exp).
    const float t1 = bt, s1 = bs;
    for (float dt = -2; dt <= 2; dt += 0.25f) for (float ds = -2; ds <= 2; ds += 0.25f) {
        const float sg = s1 + ds, t0 = t1 + dt;
        if (sg < 4) continue;
        const float k = -1.0f / (2.0f * sg * sg);
        for (int i = 0; i < n; i++) { float d = wrap180(thDeg[i] - t0); g[i] = expf(k * d * d); }
        float a, c, e;
        if (lsqAC(g, y, n, a, c, e) && e < best) { best = e; bt = t0; bs = sg; ba = a; bc = c; }
    }
    f.ok = true;
    f.theta0 = fmodf(bt + 360.0f, 360.0f);
    f.sigma = bs; f.a = ba; f.c = bc + ym;
    f.rms = sqrtf(best / n);
    return f;
}

static void printFit(const char* which, const Fit& f, int sweeps) {
    ev("FIT which=%s sweeps=%d theta0_deg=%.1f sigma_deg=%.1f fwhm_deg=%.0f peak_db=%.2f "
                  "floor_dbm=%.2f rms_db=%.2f fb_db=%.1f ok=%d\n", which, sweeps, f.theta0, f.sigma,
                  2.355f * f.sigma, f.a, f.c, f.rms, f.fb, f.ok ? 1 : 0);
}

static void resetAverage() {
    for (int i = 0; i < KAngles; i++) { g_avgSum[i] = 0; g_avgCnt[i] = 0; }
    g_sweepsDone = 0;
    g_fitLast.ok = g_fitAvg.ok = false;
    g_centroidLast = NAN;
}

static void logAdd(const LogRec& r) {
    if (!g_log) return;
    g_log[g_logHead] = r;
    g_logHead = (g_logHead + 1) % g_logCap;
    if (g_logCount < g_logCap) g_logCount++;
}

// ---------------------------------------------------------------------------
//  Web page (read-only, local subnet only, no JavaScript; NFR-RT-9: idle window)
// ---------------------------------------------------------------------------
static bool isLocalClient() {
    uint32_t mask = (uint32_t)WiFi.subnetMask();
    return ((uint32_t)server.client().remoteIP() & mask) == ((uint32_t)WiFi.localIP() & mask);
}
static bool guard() {
    if (isLocalClient()) return true;
    server.send(403, "text/plain", "local subnet only\n");
    return false;
}
static void secHeaders() {
    server.sendHeader("Content-Security-Policy", "default-src 'none'; style-src 'unsafe-inline'");
    server.sendHeader("X-Content-Type-Options", "nosniff");
    server.sendHeader("Cache-Control", "no-store");
}

// Polar plot: 0° at the top, angles clockwise; radius = level between min and max.
static void polyline(String& out, const float* v, const bool* have, float lo, float hi,
                     const char* color, float width) {
    const float cx = 200, cy = 200, r0 = 30, r1 = 170;
    String pts;
    String first;
    for (int i = 0; i < KAngles; i++) {
        if (!have[i]) continue;
        float r = r0 + (r1 - r0) * (v[i] - lo) / (hi - lo);
        r = fminf(fmaxf(r, r0), r1);
        float a = i * 2.0f * (float)M_PI / KAngles;
        char p[24];
        snprintf(p, sizeof p, "%.1f,%.1f ", cx + r * sinf(a), cy - r * cosf(a));
        if (first.isEmpty()) first = p;
        pts += p;
    }
    if (pts.isEmpty()) return;
    out += "<polyline fill='none' stroke='"; out += color; out += "' stroke-width='";
    out += String(width, 1); out += "' points='"; out += pts; out += first; out += "'/>";
}

static void avgCurve(float* v, bool* have) {
    for (int i = 0; i < KAngles; i++) {
        have[i] = g_avgCnt[i] > 0;
        v[i] = have[i] ? (float)(g_avgSum[i] / g_avgCnt[i]) : 0;
    }
}

static void fitRow(String& h, const char* name, const Fit& f) {
    char b[220];
    if (!f.ok) { snprintf(b, sizeof b, "<tr><td>%s</td><td colspan=6>no fit yet</td></tr>", name); h += b; return; }
    snprintf(b, sizeof b, "<tr><td>%s</td><td>%.1f&deg;</td><td>%.1f&deg;</td><td>%.0f&deg;</td>"
             "<td>%.2f dB</td><td>%.1f dBm</td><td>%.1f dB</td></tr>",
             name, f.theta0, f.sigma, 2.355f * f.sigma, f.a, f.c, f.fb);
    h += b;
}

static void handleRoot() {
    if (!guard()) return;
    float avg[KAngles]; bool haveAvg[KAngles];
    avgCurve(avg, haveAvg);
    float lo = 0, hi = 0; bool any = false;
    for (int i = 0; i < KAngles; i++) {
        if (haveAvg[i]) { lo = any ? fminf(lo, avg[i]) : avg[i]; hi = any ? fmaxf(hi, avg[i]) : avg[i]; any = true; }
        if (g_sweepHave[i]) { lo = any ? fminf(lo, g_sweepMean[i]) : g_sweepMean[i];
                              hi = any ? fmaxf(hi, g_sweepMean[i]) : g_sweepMean[i]; any = true; }
    }
    lo = floorf(lo - 1); hi = ceilf(hi + 1);

    String h;
    h.reserve(9000);
    h += "<!DOCTYPE html><html><head><meta charset='utf-8'><meta http-equiv='refresh' content='15'>"
         "<title>Lab 8 radar phase 2 v"; h += KFwVer;
    h += "</title><style>body{font-family:sans-serif;margin:1em}table{border-collapse:collapse}"
         "td,th{border:1px solid #ccc;padding:2px 8px;text-align:right}</style></head><body>";
    h += "<h2>Wi-Fi radar, phase 2 (board A, v"; h += KFwVer; h += ")</h2>";
    h += "<svg width='400' height='400' viewBox='0 0 400 400'>";
    for (int k = 1; k <= 4; k++) {                                   // rings
        h += "<circle cx='200' cy='200' r='"; h += String(30 + 35 * k);
        h += "' fill='none' stroke='#ddd'/>";
    }
    for (int d = 0; d < 360; d += 30) {                              // spokes + labels
        float a = d * (float)M_PI / 180.0f;
        char b[200];
        snprintf(b, sizeof b, "<line x1='200' y1='200' x2='%.1f' y2='%.1f' stroke='#eee'/>"
                 "<text x='%.1f' y='%.1f' font-size='11' text-anchor='middle'>%d</text>",
                 200 + 170 * sinf(a), 200 - 170 * cosf(a), 200 + 186 * sinf(a), 204 - 186 * cosf(a), d);
        h += b;
    }
    if (any) {
        polyline(h, avg, haveAvg, lo, hi, "#1f77b4", 2.5f);
        polyline(h, g_sweepMean, g_sweepHave, lo, hi, "#ff7f0e", 1.2f);
        if (g_fitAvg.ok) {
            float a = g_fitAvg.theta0 * (float)M_PI / 180.0f;
            char b[120];
            snprintf(b, sizeof b, "<line x1='200' y1='200' x2='%.1f' y2='%.1f' stroke='#d62728' stroke-width='2'/>",
                     200 + 175 * sinf(a), 200 - 175 * cosf(a));
            h += b;
        }
    }
    h += "</svg>";
    char b[400];
    snprintf(b, sizeof b, "<p>Radius: %.0f dBm (inner) to %.0f dBm (outer). Blue = average of %d sweeps, "
             "orange = current sweep, red = &theta;0 of the average.</p>", lo, hi, g_sweepsDone);
    h += b;
    h += "<table><tr><th></th><th>&theta;0</th><th>&sigma;</th><th>FWHM</th><th>peak</th><th>floor</th>"
         "<th>front-to-back</th></tr>";
    fitRow(h, "average", g_fitAvg);
    fitRow(h, "last sweep", g_fitLast);
    h += "</table>";
    snprintf(b, sizeof b, "<p>Calibration: %s, %.1f half steps/turn, last index error %ld half steps, "
             "rotation %s. Wi-Fi %d dBm, channel %d. SHT31: %.1f &deg;C, %.1f %%RH%s. "
             "Uptime %lu s. Label %s. %s</p>",
             g_calOk ? "OK" : (g_tmagAddr ? "FAILED" : "open-loop (no TMAG)"), g_stepsPerTurn,
             g_lastIndexErr, g_rotSig, (int)WiFi.RSSI(), (int)WiFi.channel(), g_tempC, g_rh,
             g_heater ? " (heater ON)" : "", (unsigned long)(millis() / 1000), g_label,
             g_paused ? "PAUSED." : "");
    h += b;
    h += "<p><b><a href='/control'>Controls &amp; events</a></b> &middot; "
         "<a href='/log.txt'>log.txt</a> (SWEEP lines for tools/radar_analyze.py) &middot; "
         "<a href='/api/radar'>/api/radar</a></p></body></html>";
    secHeaders();
    server.send(200, "text/html", h);
}

static void fitJson(String& j, const char* name, const Fit& f) {
    char b[220];
    snprintf(b, sizeof b, "\"%s\":{\"ok\":%s,\"theta0_deg\":%.1f,\"sigma_deg\":%.1f,\"fwhm_deg\":%.1f,"
             "\"peak_db\":%.2f,\"floor_dbm\":%.2f,\"rms_db\":%.2f,\"fb_db\":%.2f}",
             name, f.ok ? "true" : "false", f.theta0, f.sigma, 2.355f * f.sigma, f.a, f.c, f.rms, f.fb);
    j += b;
}

static void handleApi() {
    if (!guard()) return;
    float avg[KAngles]; bool haveAvg[KAngles];
    avgCurve(avg, haveAvg);
    String j;
    j.reserve(2500);
    char b[360];
    snprintf(b, sizeof b, "{\"fw\":\"%s\",\"cal_ok\":%s,\"steps_per_turn\":%.1f,\"index_err_steps\":%ld,"
             "\"sweeps\":%d,\"label\":\"%s\",\"temp_c\":%s,\"rh\":%s,\"heater\":%s,", KFwVer,
             g_calOk ? "true" : "false", g_stepsPerTurn, g_lastIndexErr, g_sweepsDone, g_label,
             isnan(g_tempC) ? "null" : String(g_tempC, 2).c_str(),
             isnan(g_rh) ? "null" : String(g_rh, 2).c_str(), g_heater ? "true" : "false");
    j += b;
    fitJson(j, "fit_avg", g_fitAvg); j += ",";
    fitJson(j, "fit_last", g_fitLast); j += ",\"angles\":[";
    for (int i = 0; i < KAngles; i++) {
        snprintf(b, sizeof b, "%s{\"deg\":%d,\"avg_dbm\":%s,\"last_dbm\":%s}", i ? "," : "",
                 i * 360 / KAngles, haveAvg[i] ? String(avg[i], 2).c_str() : "null",
                 g_sweepHave[i] ? String(g_sweepMean[i], 2).c_str() : "null");
        j += b;
    }
    j += "]}";
    secHeaders();
    server.send(200, "application/json", j);
}

// One SWEEP line from a stored record (Serial, /log.txt and /raw.txt use the same text).
static int formatSweep(char* b, size_t n, const LogRec& r) {
    return snprintf(b, n, "SWEEP turn=%ld angle_deg=%d rssi_dbm=%d rssi_spread_db=%.2f n=%u ch=%u "
                    "field_mt=%.1f index_err_steps=%d rssi_mean_dbm=%.2f ch_flag=%d cycle=%lld jitter_us=%ld "
                    "at_rest=%d angle_meas_deg=%.1f temp_c=%.2f rh=%.2f heater=%d label=%s",
                    (long)r.turn, r.angleIdx * 360 / KAngles, r.median, r.sd, r.n, r.ch, r.field,
                    r.indexErr, r.mean, (r.flags & 1) ? 1 : 0, (long long)r.cycle, (long)r.jitterUs,
                    (r.flags & 2) ? 1 : 0, r.measAngle, r.tempC, r.rh, (r.flags & 4) ? 1 : 0, r.label);
}

static void handleLog() {
    if (!guard()) return;
    secHeaders();
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server.send(200, "text/plain", "");
    const int64_t since = server.hasArg("since") ? atoll(server.arg("since").c_str()) : -1;
    int start = (g_logHead - g_logCount + g_logCap) % g_logCap;
    String chunk;
    chunk.reserve(4200);
    char b[400];
    for (int k = 0; k < g_logCount; k++) {
        const LogRec& r = g_log[(start + k) % g_logCap];
        if (r.cycle <= since) continue;
        formatSweep(b, sizeof b - 1, r);
        strcat(b, "\n");
        chunk += b;
        if (chunk.length() > 4000) { server.sendContent(chunk); chunk = ""; }
    }
    if (chunk.length()) server.sendContent(chunk);
    server.sendContent("");
}

static void htmlEscape(String& out, const char* t) {
    for (; *t; t++) {
        switch (*t) {
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '&': out += "&amp;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&#39;"; break;
            default: out += *t;
        }
    }
}

// Control page: no auto-refresh (so typing a label is not interrupted).
// Changes state, so POST only, local subnet only, inputs validated. No secrets
// are shown or accepted. (Deviation from the read-only page in SEC-8/I-2:
// accepted for the radar because the actions only affect the measurement.)
static void handleControl() {
    if (!guard()) return;
    String h;
    h.reserve(9000);
    h += "<!DOCTYPE html><html><head><meta charset='utf-8'><title>Radar controls</title>"
         "<style>body{font-family:sans-serif;margin:1em}button{font-size:1.1em;margin:4px;padding:6px 12px}"
         "pre{background:#f4f4f4;padding:8px;font-size:12px;white-space:pre-wrap}</style></head><body>";
    h += "<h2>Radar controls (v"; h += KFwVer; h += ")</h2><p><a href='/'>&larr; polar view</a></p>";
    char b[300];
    snprintf(b, sizeof b, "<p>State: <b>%s</b>, calibration %s, %d sweeps averaged, label <b>",
             g_paused ? "PAUSED" : "measuring", g_calOk ? "OK" : (g_tmagAddr ? "FAILED" : "open-loop (no TMAG)"),
             g_sweepsDone);
    h += b; htmlEscape(h, g_label); h += "</b>.</p>";
    h += "<form method='post' action='/cmd'>"
         "<button name='a' value='pause'>"; h += g_paused ? "Resume" : "Pause";
    h += "</button><button name='a' value='recal'>Recalibrate (2 turns)</button>"
         "<button name='a' value='reset'>Reset average</button>"
         "<button name='a' value='heater'>SHT31 heater on/off</button></form>";
    h += "<form method='post' action='/cmd'><input name='label' maxlength='15' size='16' "
         "pattern='[A-Za-z0-9_.\\-]{1,15}' placeholder='e.g. parab_pos1'>"
         "<button name='a' value='label'>Set label</button></form>";
    snprintf(b, sizeof b, "<form method='post' action='/cmd'>Open-loop half steps per turn (no TMAG): "
             "<input name='spt' type='number' min='3500' max='4700' step='0.1' value='%.1f'>"
             "<button name='a' value='spt'>Set and restart sweep</button></form>", g_openLoopSpt);
    h += b;
    h += "<p>Commands are carried out at the end of the current 6 s cycle; the page may take up to 5 s "
         "to answer while the board is measuring.</p>";
    snprintf(b, sizeof b, "<p>Log: %d of %d cycles stored (%.1f h). <a href='/log.txt'>log.txt</a> "
             "(all) or /log.txt?since=&lt;cycle&gt; (only newer). Raw CSV files in flash: "
         "<a href='/files'>/files</a> (use tools/fetch_raw.py; flash holds ~20 min).</p>",
             g_logCount, g_logCap, g_logCap * (float)KCycleS / 3600.0f);
    h += b;
    h += "<h3>Events (newest last)</h3><pre>";
    int start = (g_evHead - g_evCount + KEvLines) % KEvLines;
    for (int k = 0; k < g_evCount; k++) { htmlEscape(h, g_ev[(start + k) % KEvLines]); h += "\n"; }
    h += "</pre></body></html>";
    secHeaders();
    server.send(200, "text/html", h);
}

static bool validLabel(const String& t) {
    if (t.length() < 1 || t.length() > 15) return false;
    for (char c : t) if (!(isalnum((unsigned char)c) || c == '_' || c == '-' || c == '.')) return false;
    return true;
}

static void handleCmd() {
    if (!guard()) return;
    if (server.method() != HTTP_POST) { server.send(405, "text/plain", "POST only\n"); return; }
    String a = server.arg("a");
    if (a == "pause") {
        g_paused = !g_paused;
        motor.disableOutputs();
        ev("PAUSED %d (web)\n", g_paused ? 1 : 0);
        lcdLine(1, g_paused ? "PAUSED (web)" : "resuming");
    } else if (a == "recal") {
        g_recalRequested = true;
        evln("CAL requested (web)");
        lcdLine(1, "recal next cycle");
    } else if (a == "reset") {
        resetAverage();
        evln("AVERAGE reset (web)");
        lcdLine(1, "average reset");
    } else if (a == "heater") {
        if (!g_shtAddr) { server.send(400, "text/plain", "no SHT31\n"); return; }
        setHeater(!g_heater);
        ev("SHT31 heater=%d (web)\n", g_heater ? 1 : 0);
    } else if (a == "spt") {
        float v = server.arg("spt").toFloat();
        if (v < 3500 || v > 4700) { server.send(400, "text/plain", "spt: 3500-4700\n"); return; }
        g_openLoopSpt = v;
        Preferences pr; pr.begin("radar", false); pr.putFloat("spt", v); pr.end();
        ev("OPEN_LOOP_SPT %.1f (web, saved)\n", v);
        g_recalRequested = true;                 // re-references and resets the average
    } else if (a == "label") {
        String t = server.arg("label");
        t.trim();
        if (!validLabel(t)) { server.send(400, "text/plain", "label: 1-15 of A-Z a-z 0-9 _ - .\n"); return; }
        strlcpy(g_label, t.c_str(), sizeof g_label);
        ev("LABEL %s (web)\n", g_label);
    } else {
        server.send(400, "text/plain", "unknown command\n");
        return;
    }
    server.sendHeader("Location", "/control");
    server.send(303, "text/plain", "");
}

// /files            JSON list of the raw CSV files (name, size), oldest first
// /files?name=<f>    download one file (streamed; ~0.5-2 s for a full 10-min file)
static void handleFiles() {
    if (!guard()) return;
    secHeaders();
    if (server.hasArg("name")) {
        String n = server.arg("name");
        bool valid = n.startsWith("wifi_radar_") && n.endsWith(".csv") && n.length() < 40 &&
                     n.indexOf('/') < 0 && n.indexOf("..") < 0;
        if (!valid || !g_csv.ok() || !LittleFS.exists("/" + n)) { server.send(404, "text/plain", "no such file\n"); return; }
        File f = LittleFS.open("/" + n, FILE_READ);
        server.streamFile(f, "text/csv");
        f.close();
        return;
    }
    String j = "{\"ok\":";
    j += g_csv.ok() ? "true" : "false";
    j += ",\"total_bytes\":" + String((unsigned long)g_csv.totalBytes());
    j += ",\"used_bytes\":" + String((unsigned long)g_csv.usedBytes());
    j += ",\"files\":[";
    bool first = true;
    for (auto& f : g_csv.listFiles()) {
        if (!first) j += ",";
        first = false;
        j += "{\"name\":\"" + f.first + "\",\"size\":" + String((unsigned long)f.second) + "}";
    }
    j += "]}";
    server.send(200, "application/json", j);
}

static void startWeb() {
    if (g_webOn || WiFi.status() != WL_CONNECTED) return;
    if (MDNS.begin(KHostName)) MDNS.addService("http", "tcp", KWebPort);
    server.on("/", handleRoot);
    server.on("/api/radar", handleApi);
    server.on("/log.txt", handleLog);
    server.on("/files", handleFiles);
    server.on("/control", handleControl);
    server.on("/cmd", handleCmd);
    server.onNotFound([] { server.send(404, "text/plain", "not found\n"); });
    server.begin();
    g_webOn = true;
    ev("WEB_READY url=http://%s.local/ ip=%s\n", KHostName, WiFi.localIP().toString().c_str());
}

// ---------------------------------------------------------------------------
//  TFT (240 x 135, landscape): polar plot on the left, numbers on the right.
//  Drawn only in the idle window (SPI; no radio activity), about 15 ms.
// ---------------------------------------------------------------------------
static float g_curAngle = NAN;              // angle of the latest cycle (marker)

static float fuelPercent(float& volts) {
    volts = NAN;
    if (!g_hasFuel) return NAN;
    uint8_t d[2];
    if (!rdRegs(KFuelGauge, 0x02, d, 2)) return NAN;          // VCELL, 78.125 µV/LSB
    volts = ((d[0] << 8) | d[1]) * 78.125e-6f;
    if (volts < 2.5f) return NAN;                             // no LiPo (USB / power bank)
    if (!rdRegs(KFuelGauge, 0x04, d, 2)) return NAN;          // SOC, 1/256 %
    return d[0] + d[1] / 256.0f;
}

static void drawTft() {
    const int cx = 67, cy = 67, r0 = 8, r1 = 62;
    tft.fillScreen(ST77XX_BLACK);
    for (int k = 1; k <= 3; k++) tft.drawCircle(cx, cy, r0 + (r1 - r0) * k / 3, 0x2104);
    for (int d = 0; d < 360; d += 90) {
        float a = d * (float)M_PI / 180.0f;
        tft.drawLine(cx, cy, cx + r1 * sinf(a), cy - r1 * cosf(a), 0x2104);
    }
    float avg[KAngles]; bool haveAvg[KAngles];
    avgCurve(avg, haveAvg);
    float lo = 0, hi = 0; bool any = false;
    for (int i = 0; i < KAngles; i++) {
        if (haveAvg[i]) { lo = any ? fminf(lo, avg[i]) : avg[i]; hi = any ? fmaxf(hi, avg[i]) : avg[i]; any = true; }
        if (g_sweepHave[i]) { lo = any ? fminf(lo, g_sweepMean[i]) : g_sweepMean[i];
                              hi = any ? fmaxf(hi, g_sweepMean[i]) : g_sweepMean[i]; any = true; }
    }
    lo = floorf(lo - 1); hi = ceilf(hi + 1);
    auto plot = [&](const float* v, const bool* have, uint16_t color) {
        int px = -1, py = -1, fx = -1, fy = -1;
        for (int i = 0; i < KAngles; i++) {
            if (!have[i]) { px = -1; continue; }
            float r = r0 + (r1 - r0) * (v[i] - lo) / (hi - lo);
            float a = i * 2.0f * (float)M_PI / KAngles;
            int x = cx + (int)lroundf(r * sinf(a)), y = cy - (int)lroundf(r * cosf(a));
            if (px >= 0) tft.drawLine(px, py, x, y, color);
            if (fx < 0 && i == 0) { fx = x; fy = y; }
            px = x; py = y;
        }
        if (px >= 0 && fx >= 0 && have[KAngles - 1]) tft.drawLine(px, py, fx, fy, color);
    };
    if (any) {
        plot(g_sweepMean, g_sweepHave, ST77XX_ORANGE);
        plot(avg, haveAvg, ST77XX_CYAN);
    }
    if (g_fitAvg.ok) {
        float a = g_fitAvg.theta0 * (float)M_PI / 180.0f;
        tft.drawLine(cx, cy, cx + r1 * sinf(a), cy - r1 * cosf(a), ST77XX_RED);
    }
    if (!isnan(g_curAngle)) {                                 // where the plate is now
        float a = g_curAngle * (float)M_PI / 180.0f;
        tft.fillCircle(cx + (r1 + 3) * sinf(a), cy - (r1 + 3) * cosf(a), 2, ST77XX_WHITE);
    }

    const Fit& f = g_fitAvg.ok ? g_fitAvg : g_fitLast;
    tft.setTextWrap(false);
    tft.setTextColor(ST77XX_WHITE);
    tft.setTextSize(1);
    tft.setCursor(138, 2);  tft.print(g_status[0]);
    tft.setCursor(138, 12); tft.print(g_status[1]);
    tft.setTextSize(2);
    tft.setTextColor(ST77XX_RED);
    tft.setCursor(138, 26);
    if (f.ok) tft.printf("%3.0f deg", f.theta0); else tft.print("--- deg");
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_WHITE);
    tft.setCursor(138, 46);
    if (f.ok) tft.printf("FWHM %3.0f F/B %.1f", 2.355f * f.sigma, f.fb); else tft.print("FWHM -- F/B --");
    tft.setCursor(138, 58);  tft.printf("sweeps %d %s", g_sweepsDone, g_fitAvg.ok ? "avg" : "last");
    tft.setCursor(138, 70);  tft.printf("cal %s err %ld", g_calOk ? "OK" : (g_tmagAddr ? "FAIL" : "open"), g_lastIndexErr);
    tft.setCursor(138, 82);
    if (!isnan(g_rh)) tft.printf("%.1fC %.0f%%RH%s", g_tempC, g_rh, g_heater ? " H" : "");
    else tft.printf("WiFi %d ch %d", (int)WiFi.RSSI(), (int)WiFi.channel());
    tft.setCursor(138, 94);
    if (WiFi.status() == WL_CONNECTED) tft.print(WiFi.localIP()); else tft.print("no Wi-Fi");
    float v;
    float pct = fuelPercent(v);
    tft.setCursor(138, 106);
    if (!isnan(pct)) tft.printf("bat %.0f%% %.2fV", pct, v); else tft.print("USB power");
    tft.setCursor(138, 118);
    tft.print(g_paused ? "PAUSED (D0)" : g_label);
}

// Buttons: D0 pause/resume, D1 recalibrate, D2 reset average.
// Presses are latched by interrupts (the main loop is busy measuring for 5 s of
// every 6 s cycle, so polling would miss short presses) and acted on in the idle
// window. 300 ms debounce per button.
static volatile bool     g_btnHit[3] = {false, false, false};
static volatile uint32_t g_btnMs[3]  = {0, 0, 0};
static void IRAM_ATTR btnIsr(int i) {
    uint32_t now = millis();
    if (now - g_btnMs[i] > 300) { g_btnMs[i] = now; g_btnHit[i] = true; }
}
static void IRAM_ATTR isrD0() { btnIsr(0); }
static void IRAM_ATTR isrD1() { btnIsr(1); }
static void IRAM_ATTR isrD2() { btnIsr(2); }

static void setupButtons() {
    pinMode(KBtnD0, INPUT_PULLUP);                           // D0 = BOOT, LOW when pressed
    pinMode(KBtnD1, INPUT_PULLDOWN);                         // D1/D2 HIGH when pressed
    pinMode(KBtnD2, INPUT_PULLDOWN);
    attachInterrupt(digitalPinToInterrupt(KBtnD0), isrD0, FALLING);
    attachInterrupt(digitalPinToInterrupt(KBtnD1), isrD1, RISING);
    attachInterrupt(digitalPinToInterrupt(KBtnD2), isrD2, RISING);
}

static void handleButtons() {
    for (int i = 0; i < 3; i++) {
        if (!g_btnHit[i]) continue;
        g_btnHit[i] = false;
        if (i == 0) {
            g_paused = !g_paused;
            motor.disableOutputs();
            ev("PAUSED %d (button D0)\n", g_paused ? 1 : 0);
            lcdLine(1, g_paused ? "PAUSED" : "resuming");
        } else if (i == 1) {
            g_recalRequested = true;
            evln("CAL requested (button D1)");
            lcdLine(1, "recal next cycle");
        } else {
            resetAverage();
            evln("AVERAGE reset (button D2)");
            lcdLine(1, "average reset");
        }
    }
}

static void sweepDone(long turn) {
    int n = 0, ipk = -1, idp = -1;
    for (int i = 0; i < KAngles; i++) {
        if (!g_sweepHave[i]) continue;
        n++;
        if (ipk < 0 || g_sweepMean[i] > g_sweepMean[ipk]) ipk = i;
        if (idp < 0 || g_sweepMean[i] < g_sweepMean[idp]) idp = i;
    }
    if (n < KAngles / 2) return;
    // Circular centroid of the linear power above the weakest angle.
    double minLin = pow(10.0, g_sweepMean[idp] / 10.0), sx = 0, sy = 0;
    for (int i = 0; i < KAngles; i++) {
        if (!g_sweepHave[i]) continue;
        double w = pow(10.0, g_sweepMean[i] / 10.0) - minLin;
        double a = i * 2.0 * M_PI / KAngles;
        sx += w * cos(a); sy += w * sin(a);
    }
    double th = atan2(sy, sx) * 180.0 / M_PI;
    if (th < 0) th += 360.0;
    g_centroidLast = (float)th;
    const float step = 360.0f / KAngles;
    ev("SWEEP_DONE turn=%ld n_angles=%d peak_deg=%.0f peak_dbm=%.1f dip_deg=%.0f "
                  "dip_dbm=%.1f fb_db=%.1f theta0_centroid_deg=%.0f label=%s\n",
                  turn, n, ipk * step, g_sweepMean[ipk], idp * step, g_sweepMean[idp],
                  g_sweepMean[ipk] - g_sweepMean[idp], th, g_label);

    // Average only complete sweeps (every angle present), so the curve is not biased.
    if (n == KAngles) {
        for (int i = 0; i < KAngles; i++) { g_avgSum[i] += g_sweepMean[i]; g_avgCnt[i]++; }
        g_sweepsDone++;
    }
    const int64_t tFit = esp_timer_get_time();
    g_fitLast = fitGauss(g_sweepMean, g_sweepHave);
    printFit("last", g_fitLast, 1);
    if (g_sweepsDone > 0) {
        float avg[KAngles]; bool have[KAngles];
        avgCurve(avg, have);
        g_fitAvg = fitGauss(avg, have);
        printFit("avg", g_fitAvg, g_sweepsDone);
    }
    ev("FIT_TIME ms=%lld\n", (long long)((esp_timer_get_time() - tFit) / 1000));
    char l2[24];
    const Fit& f = g_fitAvg.ok ? g_fitAvg : g_fitLast;
    snprintf(l2, sizeof l2, "t%ld th%d fw%d", turn % 1000, (int)lround(f.theta0),
             (int)lround(2.355f * f.sigma));
    lcdLine(1, l2);
}

// ---------------------------------------------------------------------------
//  Serial commands (only in the idle window)
// ---------------------------------------------------------------------------
static void printStatus() {
    ev("STATUS fw=%s cal=%d tmag=0x%02x steps_per_turn=%.1f index_pos=%.1f "
                  "last_index_err=%ld paused=%d label=%s wifi=%d ch=%d\n",
                  KFwVer, g_calOk ? 1 : 0, g_tmagAddr, g_stepsPerTurn, g_indexPos,
                  g_lastIndexErr, g_paused ? 1 : 0, g_label,
                  WiFi.status() == WL_CONNECTED ? 1 : 0, (int)WiFi.channel());
}

static void handleSerial() {
    static String line;
    while (Serial.available()) {
        char c = (char)Serial.read();
        if (c != '\n' && c != '\r') { if (line.length() < 40) line += c; continue; }
        line.trim();
        if (line.isEmpty()) continue;
        char cmd = line[0];
        if (cmd == 'p') {
            g_paused = !g_paused;
            motor.disableOutputs();
            ev("PAUSED %d\n", g_paused ? 1 : 0);
            lcdLine(0, g_paused ? "PAUSED (p)" : "resuming...");
        } else if (cmd == 'k') {
            g_recalRequested = true;
            evln("CAL requested (next cycle)");
        } else if (cmd == 'l') {
            String t = line.substring(1); t.trim();
            t.replace(" ", "_");
            strlcpy(g_label, t.length() ? t.c_str() : "none", sizeof g_label);
            ev("LABEL %s\n", g_label);
        } else if (cmd == 'r') {
            resetAverage();
            evln("AVERAGE reset");
        } else if (cmd == 's') {
            printStatus();
        } else {
            evln("Commands: p pause/resume, k recalibrate, l <label>, r reset average, "
                           "s status, h help");
        }
        line = "";
    }
}

// ---------------------------------------------------------------------------
//  One angle cycle (6 s, starts at UTC mod 6 s = 0)
// ---------------------------------------------------------------------------
static void runCycle(int64_t cycleNo) {
    const int64_t t0 = cycleNo * KCycleUs;
    const int64_t jitter = waitUntilUtc(t0);

    const int    angleIdx = (int)(cycleNo % KAngles);
    const long   sweepNo  = (long)(cycleNo / KAngles);
    const float  angle    = angleIdx * 360.0f / KAngles;
    if (g_sweep0 < 0) g_sweep0 = sweepNo;
    const long   turn     = sweepNo - g_sweep0 + 1;
    // New sweep -> forget the previous sweep's values. Keyed on the sweep number,
    // not on angle 0: if the 0 deg cycle is skipped, old values must not survive
    // (v8.10.0 kept the first sweep's 0-45 deg values all night and averaged them in).
    static long s_curSweep = -1;
    if (sweepNo != s_curSweep) {
        s_curSweep = sweepNo;
        for (int i = 0; i < KAngles; i++) g_sweepHave[i] = false;
    }

    // 0.0-0.8 s: step forward to the angle.
    bool moved = moveTo(forwardTarget(angle), t0 + KRestUs - 50000);
    int64_t late = utcUs() - (t0 + KMotorEndUs);
    if (!moved || late > 0) {
        while (motor.distanceToGo() != 0) motor.run();       // finish, never stop mid-step
        int64_t over = utcUs() - (t0 + KMotorEndUs);
        ev("DEADLINE_MISS what=motor by_us=%lld\n", (long long)over);
    }
    Field f{0, 0, 0, NAN};
    readField(f);                                            // field at rest (index check)
    motor.disableOutputs();                                  // coils OFF: no current, no noise

    // Hard deadline: at rest at 1.0 s.
    bool atRest = utcUs() <= t0 + KRestUs;
    waitUntilUtc(t0 + KRestUs);

    // 1.0-5.0 s: record router beacons.
    startCapture();
    waitUntilUtc(t0 + KWinEndUs);
    static Beacon b[KMaxBeacons];
    int n = stopCapture(b);
    WindowStats s = stats(b, n);
    readSht(g_tempC, g_rh);                                  // ~16 ms, after the window

    // Channel change flag (no locked channel; baseline per channel is done offline).
    if (s.ch >= 0 && g_lastCh >= 0 && (s.ch != g_lastCh || s.chMixed)) g_chFlagLeft = KChFlagCycles;
    if (s.ch >= 0) g_lastCh = s.ch;
    int chFlag = g_chFlagLeft > 0 ? 1 : 0;
    if (g_chFlagLeft > 0) g_chFlagLeft--;

    float measAngle = g_calOk ? angleOfPos(motor.currentPosition()) : angle;
    if (n > 0 && !chFlag) { g_sweepMean[angleIdx] = s.mean; g_sweepHave[angleIdx] = true; }

    static LogRec rec;
    rec.cycle = cycleNo; rec.mean = isnan(s.mean) ? 0.0f : s.mean; rec.sd = s.sd;
    rec.field = isnan(f.mag) ? 0.0f : f.mag; rec.measAngle = measAngle; rec.turn = (int32_t)turn;
    rec.indexErr = (int16_t)constrain(g_lastIndexErr, -32000L, 32000L); rec.median = (int8_t)s.median;
    rec.n = (uint8_t)min(n, 255); rec.ch = (uint8_t)(s.ch < 0 ? 0 : s.ch); rec.angleIdx = (uint8_t)angleIdx;
    rec.flags = (uint8_t)((chFlag ? 1 : 0) | (atRest ? 2 : 0) | (g_heater ? 4 : 0));
    rec.jitterUs = (int32_t)jitter;
    rec.tempC = g_tempC; rec.rh = g_rh;
    strlcpy(rec.label, g_label, sizeof rec.label);
    logAdd(rec);
    {
        char line[400];
        formatSweep(line, sizeof line, rec);
        Serial.println(line);
    }

    // Raw CSV in LittleFS (data_logger spec): every beacon + one angle summary, flushed per angle.
    const int64_t toUtc = utcUs() - esp_timer_get_time();
    if (g_csv.ok()) {
        for (int i = 0; i < n; i++) {
            RadarRawRecord r{};
            r.utc_ms = (uint64_t)((b[i].tUs + toUtc) / 1000);
            r.turn = (uint32_t)turn; r.angle_deg = measAngle; r.rssi_dbm = b[i].rssi; r.channel = b[i].ch;
            r.field_mt = rec.field; r.temp_c = g_tempC; r.rh_pct = g_rh; r.heater = g_heater ? 1 : 0;
            g_csv.pushSample(r);
        }
        char sweep[400];
        formatSweep(sweep, sizeof sweep, rec);
        RadarRawRecord sum{};
        sum.utc_ms = (uint64_t)((t0 + KWinEndUs) / 1000);
        sum.turn = (uint32_t)turn; sum.angle_deg = measAngle; sum.rssi_dbm = (int8_t)s.median;
        sum.channel = (uint8_t)(s.ch < 0 ? 0 : s.ch); sum.field_mt = rec.field; sum.temp_c = g_tempC;
        sum.rh_pct = g_rh; sum.heater = g_heater ? 1 : 0;
        g_csv.pushSummary(sum, sweep);
        if (!g_csv.commitBatchToFlash(g_label)) ev("CSV write failed\n");
    }

    char l1[24];
    g_curAngle = angle;
    if (n > 0) snprintf(l1, sizeof l1, "A%03d %5.1fdB n%d", (int)angle, s.mean, n);
    else       snprintf(l1, sizeof l1, "A%03d no beacons", (int)angle);
    lcdLine(0, l1);

    if (angleIdx == KAngles - 1) sweepDone(turn);
}

// ---------------------------------------------------------------------------
//  Setup / loop
// ---------------------------------------------------------------------------
static void connectWifi() {
    lab8::Credentials creds = lab8::loadCredentials();
    if (!creds.hasRouter() || lab8::setupRequested()) {
        lab8::runSetupMenu();
        creds = lab8::loadCredentials();
    }
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(KHostName);
    WiFi.setSleep(false);                                    // NFR-RT: no power save
    WiFi.setAutoReconnect(true);
    WiFi.begin(creds.routerSsid.c_str(), creds.routerPassword.c_str());
    Serial.print("WiFi connecting");
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < KWifiTimeoutMs) { delay(250); Serial.print('.'); }
    Serial.println();
    if (WiFi.status() != WL_CONNECTED) { evln("WIFI_STATUS connected=0"); return; }
    memcpy(g_bssid, WiFi.BSSID(), 6);
    ev("WIFI_STATUS connected=1 hostname=%s ip=%s rssi=%d channel=%d\n", KHostName,
                  WiFi.localIP().toString().c_str(), (int)WiFi.RSSI(), (int)WiFi.channel());
    ev("ROUTER found=1 ch=%d\n", (int)WiFi.channel());   // BSSID kept private
}

static void syncTime() {
    sntp_set_sync_mode(SNTP_SYNC_MODE_SMOOTH);              // slew, never step (after first set)
    configTzTime(KTimeZone, "se.pool.ntp.org", "pool.ntp.org");
    uint32_t t0 = millis();
    while (!timeValid() && millis() - t0 < KTimeTimeoutMs) delay(100);
    time_t now = time(nullptr);
    struct tm lt;
    localtime_r(&now, &lt);
    char buf[24];
    strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &lt);
    ev("TIME_SYNC ok=%d utc=%ld local=%s\n", timeValid() ? 1 : 0, (long)now, buf);
}

void setup() {
    Serial.begin(115200);
    delay(300);
    ev("FW_VERSION v%s\n", KFwVer);

    pinMode(TFT_I2C_POWER, OUTPUT);                          // powers the TFT and STEMMA QT
    digitalWrite(TFT_I2C_POWER, HIGH);
    pinMode(TFT_BACKLITE, OUTPUT);
    digitalWrite(TFT_BACKLITE, HIGH);
    delay(10);
    tft.init(135, 240);
    tft.setRotation(3);
    setupButtons();
    lcdLine(0, "Radar ph2 v8.10.8");
    lcdLine(1, "starting...");

    motor.setMaxSpeed(KMaxSpeed);
    motor.setAcceleration(KAccel);
    motor.setCurrentPosition(0);
    motor.disableOutputs();

    Wire.begin(SDA, SCL, KSensorHz);                         // STEMMA QT: GPIO 3/4
    Wire.beginTransmission(KFuelGauge);
    g_hasFuel = (Wire.endTransmission() == 0);
    g_tmagAddr = findTmag();
    g_shtAddr = findSht();
    setHeater(false);
    ev("SHT31 found=%d addr=0x%02x\n", g_shtAddr ? 1 : 0, g_shtAddr);

    connectWifi();
    syncTime();
    if (g_csv.begin("radar_steam", "esp32s3_board_a"))
        ev("CSV ok=1 partition=%s total_kb=%u used_kb=%u next_seq=%llu\n", RadarDataLogger::kPartition,
           (unsigned)(g_csv.totalBytes() / 1024), (unsigned)(g_csv.usedBytes() / 1024),
           (unsigned long long)g_csv.nextSeq());
    else
        evln("CSV ok=0 (LittleFS mount failed: raw CSV files are not written)");

    esp_wifi_set_promiscuous_rx_cb(&onPromisc);
    wifi_promiscuous_filter_t filt = {.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT};
    esp_wifi_set_promiscuous_filter(&filt);
    esp_wifi_set_promiscuous(true);

    if (psramFound()) {
        long fit = ((long)ESP.getFreePsram() - 256L * 1024) / (long)sizeof(LogRec);  // keep 256 KB free
        int cap = (int)constrain(fit, 0L, (long)KLogRecsPsram);
        if (cap > KLogRecsHeap) g_log = (LogRec*)ps_malloc(sizeof(LogRec) * cap);
        if (g_log) g_logCap = cap;
    }
    if (!g_log) { g_logCap = KLogRecsHeap; g_log = (LogRec*)malloc(sizeof(LogRec) * g_logCap); }
    ev("LOG capacity=%d cycles (%.1f h)\n", g_logCap, g_logCap * (float)KCycleS / 3600.0f);
    if (!g_log) evln("LOG alloc failed: /log.txt will be empty");

    { Preferences pr; pr.begin("radar", true); g_openLoopSpt = pr.getFloat("spt", KNominalHalfStepsPerTurn); pr.end(); }
    ev("OPEN_LOOP_SPT %.1f\n", g_openLoopSpt);
    runCalibration();                                        // ~30 s, no radio measurement
    startWeb();
    lcdLine(1, g_calOk ? "cal OK" : (g_tmagAddr ? "cal FAIL" : "open-loop"));
    evln("Commands: p pause/resume, k recalibrate, l <label>, r reset average, "
                   "s status, h help");
}

void loop() {
    if (!timeValid()) {                                      // no valid time -> no cycles
        lcdLine(0, "waiting for NTP");
        handleSerial();
        handleButtons();
        if (g_webOn) server.handleClient();
        delay(100);
        return;
    }
    if (WiFi.status() == WL_CONNECTED && g_bssid[0] == 0 && g_bssid[1] == 0)
        memcpy(g_bssid, WiFi.BSSID(), 6);                    // late connect

    if (g_recalRequested) {
        g_recalRequested = false;
        runCalibration();
        g_sweep0 = -1;
    }

    // Next cycle that still leaves time to finish the 0.8 s move (start >= 50 ms ahead).
    int64_t now = utcUs();
    int64_t next = now / KCycleUs + 1;
    if (next * KCycleUs - now < 50000) next++;

    // Idle until the cycle starts: Serial commands only here (5.0-6.0 s window).
    while (utcUs() < next * KCycleUs - KWebStopBeforeCycleUs) {
        handleSerial();
        handleButtons();
        if (g_webOn) server.handleClient();
        else startWeb();
        if (g_recalRequested) return;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    if (next < g_skipUntil) next = g_skipUntil;
    if (g_paused) { waitUntilUtc(next * KCycleUs); return; }

    // Far from the angle of this cycle (after start, calibration or pause)? Then
    // pre-position in the idle time to the angle of a cycle 2 ahead (a full turn
    // takes ~8.5 s < 12 s) and skip the cycles before it, so the 0.8 s motor
    // deadline holds and the angle scale stays tied to the cycle number.
    const long oneStep = lround(g_stepsPerTurn / KAngles);
    const float nextAngle = (float)(next % KAngles) * 360.0f / KAngles;
    if (forwardTarget(nextAngle) - motor.currentPosition() > oneStep + oneStep / 2) {
        int64_t target = utcUs() / KCycleUs + 3;
        float a = (float)(target % KAngles) * 360.0f / KAngles;
        ev("PREPOSITION to_angle_deg=%.0f cycle=%lld\n", a, (long long)target);
        moveTo(forwardTarget(a), 0);
        motor.disableOutputs();
        g_skipUntil = target;
        return;
    }
    runCycle(next);
}
