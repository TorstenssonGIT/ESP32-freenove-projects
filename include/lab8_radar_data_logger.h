/*
 * lab8_radar_data_logger.h  -  raw radar data to 10-minute CSV files in LittleFS
 * -----------------------------------------------------------------------------
 * Based on Johan's data_logger.h / counters.md / data_integritet.md, with these
 * changes (see the PR description):
 *   - `seq` column added (running number for gap detection, as counters.md
 *     requires). It continues across reboots: begin() reads the last seq in the
 *     newest file.
 *   - A summary row per angle: data_family = lab8_radar_angle_measurement, with
 *     the firmware's SWEEP line (all cycle fields) in the last column `sweep`.
 *     radar_analyze.py reads these rows directly.
 *   - The label is passed per commit (it can change on /control during a run).
 *   - No PSRAM ring here: the web page uses the firmware's per-cycle ring.
 *     (65536 x 40 B = 2.6 MB would not fit the 2 MB PSRAM of the Feather.)
 *   - Partition: the Feather's 960 KB "ffat" data partition (tinyuf2 layout),
 *     mounted as LittleFS. At ~6.5 beacons/s x ~110 B the raw rate is
 *     ~2.5 MB/h, so flash holds ~20 min: the oldest files are deleted when
 *     space runs low, and tools/fetch_raw.py must fetch every 10 min.
 *
 * File: /wifi_radar_YYYY-MM-DD_HHMM.csv (UTC, rounded down to 10 min, max 6/h).
 * Columns:
 *   timestamp_utc,seq,data_family,data_carrier,turn,angle_deg,rssi_dbm,channel,
 *   field_mt,temp_c,rh_pct,heater,label,sweep
 * -----------------------------------------------------------------------------
 */
#pragma once
#include <Arduino.h>
#include <LittleFS.h>
#include <time.h>
#include <vector>
#include <algorithm>

struct RadarRawRecord {
    uint64_t utc_ms;
    uint32_t turn;
    float    angle_deg;
    int8_t   rssi_dbm;
    uint8_t  channel;
    float    field_mt;
    float    temp_c;
    float    rh_pct;
    uint8_t  heater;
};

class RadarDataLogger {
public:
    static constexpr const char* kPartition = "ffat";
    static constexpr size_t      kMinFreeBytes = 96 * 1024;   // > one 10-min file's worth of margin

    bool begin(const char* family, const char* carrier) {
        strlcpy(_family, family, sizeof(_family));
        strlcpy(_carrier, carrier, sizeof(_carrier));
        _ok = LittleFS.begin(true, "/littlefs", 5, kPartition);   // formats on first use
        if (_ok) _seq = lastSeqOnFlash() + 1;
        return _ok;
    }
    bool ok() const { return _ok; }
    uint64_t nextSeq() const { return _seq; }
    size_t totalBytes() const { return _ok ? LittleFS.totalBytes() : 0; }
    size_t usedBytes() const { return _ok ? LittleFS.usedBytes() : 0; }

    void pushSample(const RadarRawRecord& rec) {
        if (_batchCount < kMaxBatch) { _batch[_batchCount] = rec; _isSummary[_batchCount] = false; _batchCount++; }
    }
    // Summary of one angle cycle; `sweep` is the firmware's SWEEP line (no commas).
    void pushSummary(const RadarRawRecord& rec, const char* sweep) {
        if (_batchCount < kMaxBatch) {
            _batch[_batchCount] = rec; _isSummary[_batchCount] = true;
            strlcpy(_sweep, sweep, sizeof(_sweep));
            _batchCount++;
        }
    }

    // Write the angle's rows and flush (once per angle). Returns false on error.
    bool commitBatchToFlash(const char* label) {
        if (!_ok || _batchCount == 0) { _batchCount = 0; return _ok; }
        if (_batch[0].utc_ms < 1700000000000ULL) { _batchCount = 0; return false; }  // no NTP: never 1970 files

        char path[48];
        build10MinFilename(_batch[0].utc_ms, path, sizeof(path));
        ensureSpace(path);

        const bool isNewFile = !LittleFS.exists(path);
        File f = LittleFS.open(path, FILE_APPEND);
        if (!f) { _batchCount = 0; return false; }
        if (isNewFile)
            f.println("timestamp_utc,seq,data_family,data_carrier,turn,angle_deg,rssi_dbm,channel,"
                      "field_mt,temp_c,rh_pct,heater,label,sweep");
        char ts[32];
        for (size_t i = 0; i < _batchCount; i++) {
            const RadarRawRecord& r = _batch[i];
            formatIsoUtcMs(r.utc_ms, ts, sizeof(ts));
            f.printf("%s,%llu,%s,%s,%lu,%.4f,%d,%u,%.6f,%.4f,%.4f,%u,%s,%s\n",
                     ts, (unsigned long long)_seq++,
                     _isSummary[i] ? "lab8_radar_angle_measurement" : _family, _carrier,
                     (unsigned long)r.turn, r.angle_deg, r.rssi_dbm, r.channel,
                     r.field_mt, r.temp_c, r.rh_pct, r.heater, label,
                     _isSummary[i] ? _sweep : "");
        }
        f.flush();
        f.close();
        _batchCount = 0;
        return true;
    }

    // Files on flash, oldest first (names sort by time).
    std::vector<std::pair<String, size_t>> listFiles() const {
        std::vector<std::pair<String, size_t>> out;
        if (!_ok) return out;
        File dir = LittleFS.open("/");
        for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
            String n = f.name();
            if (n.startsWith("/")) n.remove(0, 1);
            if (n.startsWith("wifi_radar_") && n.endsWith(".csv")) out.push_back({n, f.size()});
        }
        std::sort(out.begin(), out.end());
        return out;
    }

private:
    static constexpr size_t kMaxBatch = 128;
    RadarRawRecord _batch[kMaxBatch];
    bool           _isSummary[kMaxBatch];
    size_t         _batchCount = 0;
    char           _sweep[400] = "";
    bool           _ok = false;
    uint64_t       _seq = 0;
    char _family[32]  = "radar_steam";
    char _carrier[24] = "esp32s3_board_a";

    // Delete the oldest files (never the one being written) until there is room.
    void ensureSpace(const char* current) {
        auto files = listFiles();
        String cur = String(current + 1);
        for (auto& f : files) {
            if (LittleFS.totalBytes() - LittleFS.usedBytes() >= kMinFreeBytes) break;
            if (f.first == cur) continue;
            LittleFS.remove("/" + f.first);
            Serial.printf("CSV_DELETE file=%s size=%u (flash full; fetch more often)\n",
                          f.first.c_str(), (unsigned)f.second);
        }
    }

    // seq of the last row in the newest file, or -1 (so the next seq is 0).
    int64_t lastSeqOnFlash() const {
        auto files = listFiles();
        if (files.empty()) return -1;
        File f = LittleFS.open("/" + files.back().first, FILE_READ);
        if (!f) return -1;
        size_t sz = f.size();
        size_t from = sz > 600 ? sz - 600 : 0;
        f.seek(from);
        String tail = f.readString();
        f.close();
        int end = tail.lastIndexOf('\n', tail.length() - 2);
        String last = tail.substring(end + 1);
        int c1 = last.indexOf(','), c2 = last.indexOf(',', c1 + 1);
        if (c1 < 0 || c2 < 0) return -1;
        return atoll(last.substring(c1 + 1, c2).c_str());
    }

    static void build10MinFilename(uint64_t utcMs, char* out, size_t outLen) {
        time_t sec = (time_t)(utcMs / 1000ULL);
        struct tm tmUtc;
        gmtime_r(&sec, &tmUtc);
        int min10 = (tmUtc.tm_min / 10) * 10;
        snprintf(out, outLen, "/wifi_radar_%04d-%02d-%02d_%02d%02d.csv",
                 tmUtc.tm_year + 1900, tmUtc.tm_mon + 1, tmUtc.tm_mday, tmUtc.tm_hour, min10);
    }

    static void formatIsoUtcMs(uint64_t utcMs, char* out, size_t outLen) {
        time_t sec = (time_t)(utcMs / 1000ULL);
        uint32_t ms = (uint32_t)(utcMs % 1000ULL);
        struct tm tmUtc;
        gmtime_r(&sec, &tmUtc);
        snprintf(out, outLen, "%04d-%02d-%02dT%02d:%02d:%02d.%03luZ",
                 tmUtc.tm_year + 1900, tmUtc.tm_mon + 1, tmUtc.tm_mday,
                 tmUtc.tm_hour, tmUtc.tm_min, tmUtc.tm_sec, (unsigned long)ms);
    }
};
