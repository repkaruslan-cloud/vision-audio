# Battery status setup

This project now has an ESP battery monitor with **three** estimates:

1. voltage-based LiPo/Li-ion percentage,
2. rolling **state-based current model** for runtime,
3. separate **voltage-trend** time-to-empty estimate.

The ESP32 still does **not** measure real current unless you add current-sensor
hardware. The state model is a better software estimate because it accounts for
how much time the firmware spent idle, capturing, serving HTTP, and transferring
JPEG data.

## Firmware API

After flashing the firmware, the ESP exposes:

- `http://192.168.4.1/battery`
- `http://192.168.4.1/health` with a nested `battery` object

The JSON includes:

- `configured` / `available`
- `voltage_mv` and `voltage_v`
- `percent`
- `level` (`full`, `ok`, `low`, `critical`, `unknown`)
- `current_estimate_method`
- `discharge_current_ma` — rolling state-model average current
- `activity` — rolling per-state milliseconds and configured current table
- `estimated_minutes_to_empty` / `estimated_time_to_empty`
- `voltage_trend` — separate voltage-slope estimate
- `estimated_minutes_to_empty_combined` / `estimated_time_to_empty_combined`
- `estimated_minutes_to_full` / `estimated_time_to_full` when charging is known

Example fields:

```json
{
  "percent": 52,
  "voltage_mv": 3880,
  "current_estimate_method": "rolling_state_profile",
  "discharge_current_ma": 137,
  "estimated_time_to_empty": "1h 53m",
  "estimated_time_to_empty_combined": "1h 36m",
  "activity": {
    "window_seconds": 600,
    "sample_seconds": 600,
    "average_current_ma": 137,
    "states_ms": {
      "idle_off": 0,
      "idle_moderate": 520000,
      "idle_deep_awake": 0,
      "http": 9000,
      "capture": 21000,
      "wifi_transfer": 50000
    },
    "configured_currents_ma": {
      "idle_off": 170,
      "idle_moderate": 120,
      "idle_deep_awake": 120,
      "http": 170,
      "capture": 260,
      "wifi_transfer": 210
    }
  },
  "voltage_trend": {
    "status": "discharging",
    "drop_mv_per_hour": 360,
    "estimated_time_to_empty": "1h 36m"
  }
}
```

## Required hardware

The ESP32 ADC pin must never see the full LiPo voltage directly. Use a resistor
divider:

```text
LiPo+ / BAT+ -- R1 -- ADC GPIO -- R2 -- GND
LiPo- / BAT- --------------------- GND
```

For a 100k/100k divider:

```text
LiPo+ / BAT+ -- 100k -- ADC GPIO -- 100k -- GND
```

and:

```ini
-DBATTERY_DIVIDER_MULTIPLIER_MILLIS=2000
```

A single 200k resistor is **not** a divider and will not safely reduce the ADC
voltage. A 200k/200k divider is acceptable, preferably with a 100nF capacitor
from ADC to GND for a more stable reading.

## State-based current model

The firmware tracks time spent in these states over a rolling window:

- `idle_off`
- `idle_moderate`
- `idle_deep_awake`
- `http`
- `capture`
- `wifi_transfer`

Runtime is estimated from:

```text
remaining_mAh / rolling_average_current_mA
```

Tune these build flags for your measured board current:

```ini
-DBATTERY_IDLE_CURRENT_MA=170
-DBATTERY_MODERATE_IDLE_CURRENT_MA=120
-DBATTERY_DEEP_IDLE_AWAKE_CURRENT_MA=120
-DBATTERY_HTTP_CURRENT_MA=170
-DBATTERY_CAPTURE_CURRENT_MA=260
-DBATTERY_WIFI_TRANSFER_CURRENT_MA=210
-DBATTERY_ACTIVITY_WINDOW_SECONDS=600
-DBATTERY_ACTIVITY_BUCKET_SECONDS=10
```

The default current values are only starting points. Measure your own board with
a USB power meter, multimeter, INA219/INA226, or bench supply and update the
flags.

## Voltage-trend estimate

The firmware also records battery-voltage samples while not known to be
charging. After enough samples are collected, it estimates the discharge slope:

```text
drop_mV_per_hour = voltage_drop / elapsed_time
time_to_empty = (current_voltage - empty_voltage) / drop_rate
```

Relevant build flags:

```ini
-DBATTERY_VOLTAGE_TREND_SAMPLE_INTERVAL_MS=30000
-DBATTERY_VOLTAGE_TREND_MIN_SPAN_MS=180000
-DBATTERY_VOLTAGE_TREND_MIN_DROP_MV=12
-DBATTERY_VOLTAGE_TREND_EMPTY_MV=3300
```

The voltage trend is useful but still imperfect because LiPo discharge voltage is
not linear and ESP32 camera/Wi-Fi bursts cause voltage sag.

Trend statuses include:

- `insufficient_data`
- `insufficient_span`
- `too_flat`
- `flat_or_charging`
- `charging`
- `discharging`

## XIAO ESP32S3 Sense example

The default trigger uses:

- Button: D1 / GPIO2
- Touch pad: D0 / GPIO1

Use a different free ADC pin for battery measurement, for example D8 / GPIO7:

```ini
-DBATTERY_ADC_PIN=XIAO_D8
-DBATTERY_DIVIDER_MULTIPLIER_MILLIS=2000
-DBATTERY_CAPACITY_MAH=500
-DBATTERY_IDLE_CURRENT_MA=170
-DBATTERY_MODERATE_IDLE_CURRENT_MA=120
-DBATTERY_CAPTURE_CURRENT_MA=260
-DBATTERY_WIFI_TRANSFER_CURRENT_MA=210
```

## ESP32-CAM AI Thinker example

Only use a GPIO that is physically available and not used by your button/touch
wiring. GPIO33 is a possible example on some modules when accessible:

```ini
-DBATTERY_ADC_PIN=33
-DBATTERY_DIVIDER_MULTIPLIER_MILLIS=2000
-DBATTERY_CAPACITY_MAH=1000
-DBATTERY_IDLE_CURRENT_MA=220
-DBATTERY_MODERATE_IDLE_CURRENT_MA=170
-DBATTERY_CAPTURE_CURRENT_MA=300
-DBATTERY_WIFI_TRANSFER_CURRENT_MA=260
```

## Optional charger status

If your LiPo charger exposes a `CHRG`, `STDBY`, or similar status pin, wire it to
a GPIO and configure:

```ini
-DBATTERY_CHARGE_STATUS_PIN=<gpio>
-DBATTERY_CHARGE_STATUS_ACTIVE_LOW=1
```

When the firmware knows the pack is charging, it resets the discharge voltage
trend so an old unplugged slope does not get mixed with a charging curve.

## Android app

The Android app has an **ESP Battery Status** button and also refreshes the
battery summary periodically while the ESP button listener is running.

The app now displays:

- battery percent and voltage,
- state-model time-to-empty,
- rolling average current and activity-window coverage,
- voltage-trend estimate/status.
