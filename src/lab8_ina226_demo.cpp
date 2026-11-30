// lab8_ina226_demo.cpp  —  minimal INA226 power demo (Serial only)
// -----------------------------------------------------------------------------
// Reads the board's own 5 V supply (ESP32 + the rest: one DHT11, I2C sensors)
// via an INA226 on the shared I2C bus and prints bus voltage / current / power
// to the Serial monitor once a second. As simple as possible — no LCD, no web.
// Standalone demo for Board C (Serial only); works on any board on GPIO 1/2.
//
// WIRING (high-side, in the 5 V feed to the board):
//   5V_supply ──[ INA226 VIN+ ]──(shunt)──[ VIN- ]── board 5V
//   INA226 VBUS -> VIN-     VCC -> 3V3     GND -> GND
//   INA226 SDA/SCL -> the board's I2C bus (SDA_PIN / SCL_PIN)
//   INA226 A0/A1 -> GND  => address 0x40
//
// CONFIRM FOR YOUR BOARD: R_SHUNT (ohms) — most breakouts are 0.1 ohm.
// -----------------------------------------------------------------------------
#include <Arduino.h>
#include <Wire.h>

uint8_t            inaAddr     = 0;      // auto-detected in the 0x40-0x4F range (A0/A1 set it)
constexpr float    R_SHUNT     = 0.1f;   // ohms (CONFIRM on your board)
constexpr int      SDA_PIN     = 1;      // Freenove ESP32-S3 kit: INA226 on GPIO 1/2
constexpr int      SCL_PIN     = 2;      // (same bus the main firmware uses)
constexpr uint32_t SAMPLE_MS   = 1000;

constexpr uint8_t REG_CONFIG = 0x00;
constexpr uint8_t REG_SHUNT  = 0x01;     // 2.5 uV/LSB (signed)
constexpr uint8_t REG_BUS    = 0x02;     // 1.25 mV/LSB

static bool wrReg(uint8_t reg, uint16_t val) {
  Wire.beginTransmission(inaAddr);
  Wire.write(reg); Wire.write(val >> 8); Wire.write(val & 0xFF);
  return Wire.endTransmission() == 0;
}
static bool rdReg(uint8_t reg, uint16_t &out) {
  Wire.beginTransmission(inaAddr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)inaAddr, 2) != 2) return false;
  out = (Wire.read() << 8) | Wire.read();
  return true;
}
// scan 0x40-0x4F for the INA226 (A0/A1 pins pick the address, e.g. 0x44)
static bool findIna() {
  for (uint8_t a = 0x40; a <= 0x4F; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) { inaAddr = a; return true; }
  }
  inaAddr = 0;
  return false;
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(400000);

  // find the INA226, then: avg x16, 1.1 ms conv, shunt+bus continuous
  if (!findIna() || !wrReg(REG_CONFIG, 0x4527)) {
    Serial.println("INA226 NOT FOUND (check wiring / pull-ups; scanned 0x40-0x4F)");
  } else {
    Serial.printf("INA226 ready addr=0x%02X\n", inaAddr);
  }
  Serial.println("ms,bus_V,current_mA,power_mW");
}

void loop() {
  static uint32_t last = 0;
  if (millis() - last < SAMPLE_MS) return;
  last = millis();

  uint16_t sraw, braw;
  if (!rdReg(REG_SHUNT, sraw) || !rdReg(REG_BUS, braw)) {
    Serial.println("read error");
    return;
  }
  float current = ((int16_t)sraw * 2.5e-6f) / R_SHUNT;  // A
  float busV    = braw * 1.25e-3f;                       // V
  float power   = busV * current;                        // W

  Serial.printf("%lu,%.3f,%.1f,%.1f\n",
                (unsigned long)millis(), busV, current * 1000.0f, power * 1000.0f);
}
