#pragma once

#include <stdint.h>

/*
 * VISION_AUDIO_BATTERY_AUTOPROTOTYPE_FIX_V1
 *
 * PlatformIO/Arduino preprocesses .ino files by generating function prototypes
 * near the top of the generated .cpp file. Some of those generated prototypes
 * can reference the battery state-model types before their definitions appear
 * in the .ino file.
 *
 * Forward declarations here make those generated prototypes legal.
 */
enum BatteryPowerState : uint8_t;
struct BatteryActivitySummary;
struct BatteryVoltageTrendEstimate;
struct BatteryStatus;
