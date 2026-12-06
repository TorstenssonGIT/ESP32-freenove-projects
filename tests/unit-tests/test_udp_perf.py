"""Unit tests for the pure logic in tools/udp_perf.py - no hardware, no network.
Runs in cloud CI (the merge gate)."""
import os
import sys
import math
import pytest

# make tools/udp_perf.py importable
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "tools"))
import udp_perf as up


# --- s32: low 32 bits interpreted as signed (used by the jitter transit calc) ---

def test_s32_small_positive():
    assert up.s32(0) == 0
    assert up.s32(1) == 1
    assert up.s32(0x7FFFFFFF) == 2147483647          # max positive

def test_s32_negative_wraparound():
    assert up.s32(0x80000000) == -2147483648          # max negative
    assert up.s32(0xFFFFFFFF) == -1                    # all ones -> -1

def test_s32_masks_high_bits():
    # only the low 32 bits matter (timestamps are masked to 32 bits)
    assert up.s32(0x1_0000_0000) == 0
    assert up.s32(0x1_FFFF_FFFF) == -1


# --- mbps: bytes*8/us = Mbit/s, with divide-by-zero guard ---

def test_mbps_basic():
    # 1_000_000 bytes in 1_000_000 us (1 s) = 8 Mbit/s
    assert up.mbps(1_000_000, 1_000_000) == pytest.approx(8.0)

def test_mbps_zero_duration_is_safe():
    assert up.mbps(1234, 0) == 0.0


# --- loss_stats: (expected, lost, loss_pct) from maxseq + rx_pkts ---

def test_loss_none():
    # seq 0..9 all arrived -> maxseq 9, 10 pkts, 0 lost
    assert up.loss_stats(9, 10) == (10, 0, 0.0)

def test_loss_some():
    # expected 10, got 8 -> 2 lost = 20%
    expected, lost, pct = up.loss_stats(9, 8)
    assert (expected, lost) == (10, 2)
    assert pct == pytest.approx(20.0)

def test_loss_no_packets_is_safe():
    # nothing arrived -> no division by zero
    assert up.loss_stats(0, 0) == (0, 0, 0.0)

def test_loss_never_negative():
    # more received than expected (shouldn't happen) -> clamped to 0
    _, lost, pct = up.loss_stats(4, 10)
    assert lost == 0 and pct == 0.0


# --- parse_wreport: the serial report line -> typed dict ---

def test_parse_wreport_ok():
    line = ("WREPORT rx_pkts=9980 rx_bytes=14570800 dur_us=2510000 "
            "maxseq=9999 jitter_us=37.5 ooo=3")
    r = up.parse_wreport(line)
    assert r == {
        "rx_pkts": 9980, "rx_bytes": 14570800, "dur_us": 2510000,
        "maxseq": 9999, "jitter_us": 37.5, "ooo": 3,
    }

def test_parse_wreport_roundtrip_with_loss():
    r = up.parse_wreport("WREPORT rx_pkts=8 rx_bytes=1168 dur_us=1000 "
                         "maxseq=9 jitter_us=0.0 ooo=0")
    expected, lost, pct = up.loss_stats(r["maxseq"], r["rx_pkts"])
    assert (expected, lost) == (10, 2)
    assert pct == pytest.approx(20.0)

def test_parse_wreport_rejects_other_lines():
    with pytest.raises(ValueError):
        up.parse_wreport("POWER v=5.21 i_ma=124 p_mw=648")
    with pytest.raises(ValueError):
        up.parse_wreport("")
