/* lab8_radar_phase1.cpp  -  Wi-Fi radar, phase 1 (skeleton).
 * -----------------------------------------------------------------------------
 *  Version: v8.8.0   (printed at boot as "FW_VERSION ..."
 *
 * Board A: a rotating reflector on a 28BYJ-48, the router as a fixed source.
 * Measures the router-beacon RSSI per angle -> direction to the router + movement.
 *
 * Flow:  connect Wi-Fi -> home to the magnet index (= 180 deg) -> repeated sweeps.
 * Each angle: coils OFF (gearbox holds, no noise), take the MEDIAN of N RSSI
 * samples (~5 s), log one line. The TMAG index re-references the step count each
 * turn (lost-step check).
 *
 * Hardware (from lab8_motor_and_sensor_test.cpp):
 *   28BYJ-48 + ULN2003 : IN1 GPIO4, IN2 GPIO5, IN3 GPIO6, IN4 GPIO7, +5V, -GND
 *   TMAG5273 (index)   : Wire1, SDA GPIO47, SCL GPIO21, 100 kHz, addr 0x35
 *
 * Serial output (CSV-friendly):
 *   RADAR_HOME ok=<0|1> index_field_mt=<f>
 *   SWEEP turn=<n> angle_deg=<d> rssi_dbm=<r> ch=<c> field_mt=<f> index_err_steps=<e>
 *   SWEEP_DONE turn=<n>
 *
 * TODO (phase-1 full, see lab8_radar_reflector.md 6): self-calibration (measure
 * steps/turn index-to-index over two turns, per-angle background field, index
 * thresholds, repeatability) before trusting the angle scale; a reference sweep
 * WITHOUT the reflector; per-channel baseline + channel-change flagging; Gaussian
 * curve fit P(theta)=A*exp(-(theta-theta0)^2/2sigma^2)+C (fit offline in Python).
 * -----------------------------------------------------------------------------
 */
#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <AccelStepper.h>
#include <LiquidCrystal_PCF8574.h>
#include <math.h>
#include "lab8_credentials.h"   // router SSID/pass come from NVS (not hard-coded)

// ---- Firmware version string (printed at boot, in the periodic POWER and MOVE lines). ----
constexpr char KFwVer[] = "8.8.0";

// ---- LCD on the 5 V I2C bus (Wire): SDA 1, SCL 2, addr 0x27, 16x2 ----
constexpr uint8_t KLcdSda = 1, KLcdScl = 2, KLcdAddr = 0x27;
LiquidCrystal_PCF8574 lcd(KLcdAddr);
static bool g_hasLcd = false;
static int  g_peakRssi = -127;      // best RSSI this turn
static float g_peakAngle = 0;

// ---- Motor: 28BYJ-48 + ULN2003 (IN1..IN4 = GPIO 4,5,6,7). ----
constexpr uint8_t KIn1 = 4, KIn2 = 5, KIn3 = 6, KIn4 = 7;
AccelStepper motor(AccelStepper::HALF4WIRE, KIn1, KIn3, KIn2, KIn4); // order IN1,IN3,IN2,IN4
constexpr long  KHalfStepsPerTurn = 4076;    // ~2 x 2037.9; TODO: self-calibrate index-to-index
constexpr float KMaxSpeed         = 400.0f;  // half steps/s (~5.9 rpm)
constexpr float KAccel            = 200.0f;  // half steps/s^2

// ---- TMAG5273 index sensor on the 3.3 V bus (Wire1). ----
constexpr uint8_t  KSensorSda = 47, KSensorScl = 21;
constexpr uint32_t KSensorHz  = 100000;
constexpr uint8_t  KTmag = 0x35;
constexpr uint8_t  KTmagSensorConfig1 = 0x02;   // channel enable
constexpr uint8_t  KTmagSensorConfig2 = 0x03;   // range
constexpr uint8_t  KTmagDeviceConfig2 = 0x01;   // operating mode
constexpr uint8_t  KTmagXMsb          = 0x12;   // X,Y,Z results (6 bytes)
constexpr float    KTmagRangeMt       = 80.0f;

// ---- Sweep settings. ----
constexpr int      KAngles      = 36;    // measuring angles per turn (every 10 deg)
constexpr int      KRssiSamples = 35;    // beacons averaged per angle (~3.5 s dwell)
constexpr uint32_t KRssiGapMs   = 100;   // ~ one beacon interval
constexpr float    KIndexDeg    = 180.0f;// magnet index position (reflector faces router)

static float g_indexField = 0.0f;        // field magnitude at the index (set at homing)
static long  g_turn       = 0;
static bool  g_hasTmag    = false;       // false -> open-loop (angles relative to start)

// ---- tiny I2C helpers on Wire1 ----
static bool wrReg(uint8_t addr, uint8_t reg, uint8_t val) {
    Wire1.beginTransmission(addr);
    Wire1.write(reg);
    Wire1.write(val);
    return Wire1.endTransmission() == 0;
}
static bool rdRegs(uint8_t addr, uint8_t reg, uint8_t *buf, uint8_t n) {
    Wire1.beginTransmission(addr);
    Wire1.write(reg);
    if (Wire1.endTransmission(false) != 0) return false;
    if (Wire1.requestFrom((int)addr, (int)n) != n) return false;
    for (uint8_t i = 0; i < n; i++) buf[i] = Wire1.read();
    return true;
}
static bool setupTmag() {
    return wrReg(KTmag, KTmagSensorConfig1, 0x70)   // X, Y, Z on
        && wrReg(KTmag, KTmagSensorConfig2, 0x03)   // +-80 mT
        && wrReg(KTmag, KTmagDeviceConfig2, 0x02);  // continuous
}
static float tmagField() {                           // magnitude in mT
    uint8_t d[6];
    if (!rdRegs(KTmag, KTmagXMsb, d, 6)) return NAN;
    const float s = KTmagRangeMt / 32768.0f;
    int16_t x = (int16_t)((d[0] << 8) | d[1]);
    int16_t y = (int16_t)((d[2] << 8) | d[3]);
    int16_t z = (int16_t)((d[4] << 8) | d[5]);
    float fx = x * s, fy = y * s, fz = z * s;
    return sqrtf(fx * fx + fy * fy + fz * fz);
}

// ---- angle <-> steps (always move forward / same direction for backlash) ----
static long stepsForAngle(float deg) {
    return lroundf(deg * (float)KHalfStepsPerTurn / 360.0f);
}

// ---- median + spread of N RSSI samples (coils off during the measurement) ----
// median = robust direction value; stddev = measurement noise AND the movement
// signal (same metric the movement monitor uses).
static void rssiStats(int &median, float &stddev) {
    int8_t s[KRssiSamples];
    int n = 0;
    double sum = 0;
    for (int i = 0; i < KRssiSamples; i++) {
        if (WiFi.status() == WL_CONNECTED) {
            int8_t r = (int8_t)WiFi.RSSI();
            s[n++] = r;
            sum += r;
        }
        delay(KRssiGapMs);
    }
    if (n == 0) { median = 0; stddev = 0.0f; return; }

    double mean = sum / n, var = 0;
    for (int i = 0; i < n; i++) { double d = s[i] - mean; var += d * d; }
    stddev = sqrtf((float)(var / n));

    for (int i = 1; i < n; i++) {            // insertion sort for the median
        int8_t k = s[i]; int j = i - 1;
        while (j >= 0 && s[j] > k) { s[j + 1] = s[j]; j--; }
        s[j + 1] = k;
    }
    median = s[n / 2];
}

// ---- homing: turn ~1.1 turns, find the field peak, make that the index (180 deg) ----
static bool homeToIndex() {
    motor.setMaxSpeed(KMaxSpeed);
    motor.setAcceleration(KAccel);
    motor.enableOutputs();

    long start = motor.currentPosition();
    motor.moveTo(start + KHalfStepsPerTurn + KHalfStepsPerTurn / 10);

    float peak = -1.0f;
    long  peakPos = start;
    uint32_t last = 0;
    while (motor.distanceToGo() != 0) {
        motor.run();
        if (millis() - last >= 10) {
            last = millis();
            float f = tmagField();
            if (!isnan(f) && f > peak) { peak = f; peakPos = motor.currentPosition(); }
        }
    }
    if (peak < 0) return false;                 // sensor never read
    g_indexField = peak;

    // approach the peak from the same direction (one more partial turn forward),
    // then declare it the 180 deg reference.
    motor.moveTo(peakPos + KHalfStepsPerTurn);
    while (motor.distanceToGo() != 0) motor.run();
    motor.setCurrentPosition(stepsForAngle(KIndexDeg));

    motor.disableOutputs();                      // coils off, gearbox holds
    Serial.printf("RADAR_HOME ok=1 index_field_mt=%.1f\n", g_indexField);
    return true;
}

// ---- one sweep: 0 -> 345 deg, log RSSI + field per angle ----
static void runSweep() {
    g_turn++;
    const float step = 360.0f / KAngles;
    const long  base = (g_turn - 1) * KHalfStepsPerTurn;   // keep targets monotonic (forward)
    g_peakRssi = -127;                                     // reset per-turn peak

    for (int i = 0; i < KAngles; i++) {
        float angle = i * step;                            // 0,15,...,345

        // move forward to this angle on this turn (coils on while moving)
        motor.enableOutputs();
        motor.moveTo(base + stepsForAngle(angle));
        while (motor.distanceToGo() != 0) motor.run();

        float field = g_hasTmag ? tmagField() : NAN;       // index re-reference clue
        motor.disableOutputs();                            // coils OFF while measuring

        int   rssi;
        float spread;
        rssiStats(rssi, spread);
        int ch = (int)WiFi.channel();

        // crude lost-step/index check (TMAG only; open-loop can't correct drift).
        long err = 0;
        if (g_hasTmag && g_indexField > 0 && fabsf(field - g_indexField) < g_indexField * 0.15f) {
            long expectedIndex = stepsForAngle(KIndexDeg) + base;
            err = motor.currentPosition() - expectedIndex;
        }

        Serial.printf("SWEEP turn=%ld angle_deg=%.0f rssi_dbm=%d rssi_spread_db=%.1f n=%d "
                      "ch=%d field_mt=%.1f index_err_steps=%ld\n",
                      g_turn, angle, rssi, spread, KRssiSamples, ch,
                      isnan(field) ? 0.0f : field, err);

        if (rssi > g_peakRssi) { g_peakRssi = rssi; g_peakAngle = angle; }
        if (g_hasLcd) {
            char l1[17], l2[17];
            snprintf(l1, sizeof l1, "A%-3d %4ddBm", (int)angle, rssi);
            snprintf(l2, sizeof l2, "pk%-3d %4ddBm t%ld", (int)g_peakAngle, g_peakRssi, g_turn);
            lcd.setCursor(0, 0); lcd.print(l1); for (int k=strlen(l1);k<16;k++) lcd.print(' ');
            lcd.setCursor(0, 1); lcd.print(l2); for (int k=strlen(l2);k<16;k++) lcd.print(' ');
        }
    }
    Serial.printf("SWEEP_DONE turn=%ld\n", g_turn);
}

void setup() {
    Serial.begin(115200);
    Serial.printf("FW_VERSION v%s\n", KFwVer);
    delay(300);

    // LCD on Wire (5 V bus), TMAG on Wire1 (3.3 V bus)
    Wire.begin(KLcdSda, KLcdScl);
    Wire.beginTransmission(KLcdAddr);
    g_hasLcd = (Wire.endTransmission() == 0);
    if (g_hasLcd) {
        lcd.begin(16, 2);
        lcd.setBacklight(255);
        lcd.setCursor(0, 0); lcd.print("Lab8 radar");
        lcd.setCursor(0, 1); lcd.print("starting...");
    }

    Wire1.begin(KSensorSda, KSensorScl, KSensorHz);
    g_hasTmag = setupTmag();
    if (!g_hasTmag)
        Serial.println("TMAG5273 NOT FOUND -> OPEN-LOOP: angles are relative to the start "
                       "position, no index / no lost-step correction. Find the router by the "
                       "RSSI peak and measure its true bearing with a protractor.");

    lab8::Credentials creds = lab8::loadCredentials();   // CRED_STATUS printed inside
    if (!creds.hasRouter()) {
        Serial.println("No router credentials in NVS - run the setup menu first "
                       "(flash the main firmware, press 'c' on boot).");
    }

    WiFi.mode(WIFI_STA);
    WiFi.begin(creds.routerSsid.c_str(), creds.routerPassword.c_str());
    Serial.print("WiFi connecting");
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) { delay(250); Serial.print('.'); }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED)
        Serial.printf("WiFi ok ip=%s ch=%d\n", WiFi.localIP().toString().c_str(), (int)WiFi.channel());
    else
        Serial.println("WiFi FAILED (RSSI readings will be 0)");

    if (g_hasTmag) {
        if (!homeToIndex())
            Serial.println("RADAR_HOME ok=0 (no magnet field - check TMAG / magnet)");
    } else {
        // open-loop: no homing. Start angle = 0 at the current position.
        motor.setMaxSpeed(KMaxSpeed);
        motor.setAcceleration(KAccel);
        motor.setCurrentPosition(0);
        motor.disableOutputs();
        Serial.println("RADAR_HOME skipped=1 (open-loop, angle_deg is relative to start)");
    }
}

void loop() {
    runSweep();        // continuous sweeps, always same direction
    // TODO: idle window between sweeps if you want the room to settle; coils stay off.
}
