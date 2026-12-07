/*
  ESP32_OV5640_AF.h - OV5640 autofocus helper for ESP32 Camera
  Based on ESP32-OV5640-AF by Eric Nam (MIT License).
  Vendored/compat-patched by patch_ov5640_af.py.
  VISIONCAM_OV5640_AF_COMPAT_VENDOR_V1
*/

#ifndef ESP32_OV5640_AF_h
#define ESP32_OV5640_AF_h

#include <Arduino.h>
#include "ESP32_OV5640_cfg.h"
#include "esp_camera.h"

class OV5640 {
private:
  sensor_t* sensor;
  bool isOV5640;

  int readReg(uint16_t reg, uint8_t mask);
  int writeReg(uint16_t reg, uint8_t mask, uint8_t value);
  uint8_t waitForAckClear(uint16_t maxLoops);

public:
  OV5640();

  bool start(sensor_t* _sensor);
  bool detected() const;

  uint8_t focusInit();
  uint8_t autoFocusMode();
  uint8_t singleFocusMode();
  uint8_t getFWStatus();
};

#endif
