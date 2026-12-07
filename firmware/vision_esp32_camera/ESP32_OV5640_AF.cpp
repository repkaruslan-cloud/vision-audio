/*
  ESP32_OV5640_AF.cpp - OV5640 autofocus helper for ESP32 Camera
  Based on ESP32-OV5640-AF by Eric Nam (MIT License).
  Vendored/compat-patched by patch_ov5640_af.py.

  Return codes used by this compatibility version:
    0 = OK
    1 = firmware init timeout
    2 = autofocus command timeout
    3 = not an OV5640 / chip ID did not confirm OV5640
    4 = esp32-camera sensor register API unavailable
    5 = sensor register I/O error
  VISIONCAM_OV5640_AF_COMPAT_VENDOR_V1
*/

#include "ESP32_OV5640_AF.h"

OV5640::OV5640() {
  sensor = nullptr;
  isOV5640 = false;
}

int OV5640::readReg(uint16_t reg, uint8_t mask) {
  if (sensor == nullptr || sensor->get_reg == nullptr) {
    return -1;
  }

  return sensor->get_reg(sensor, reg, mask);
}

int OV5640::writeReg(uint16_t reg, uint8_t mask, uint8_t value) {
  if (sensor == nullptr || sensor->set_reg == nullptr) {
    return -1;
  }

  return sensor->set_reg(sensor, reg, mask, value);
}

uint8_t OV5640::waitForAckClear(uint16_t maxLoops) {
  for (uint16_t retry = 0; retry < maxLoops; retry++) {
    int ack = readReg(OV5640_CMD_ACK, 0xff);

    if (ack < 0) {
      return 5;
    }

    if ((uint8_t)ack == 0x00) {
      return 0;
    }

    delay(5);
  }

  return 2;
}

bool OV5640::start(sensor_t* _sensor) {
  sensor = _sensor;
  isOV5640 = false;

  if (sensor == nullptr || sensor->get_reg == nullptr) {
    return false;
  }

  int vid = readReg(OV5640_CHIPID_HIGH, 0xff);
  int pid = readReg(OV5640_CHIPID_LOW, 0xff);

  if (vid < 0 || pid < 0) {
    return false;
  }

  isOV5640 = (((uint8_t)vid) == 0x56) && (((uint8_t)pid) == 0x40);
  return isOV5640;
}

bool OV5640::detected() const {
  return isOV5640;
}

uint8_t OV5640::focusInit() {
  if (!isOV5640) {
    return 3;
  }

  if (sensor == nullptr || sensor->set_reg == nullptr || sensor->get_reg == nullptr) {
    return 4;
  }

  uint16_t addr = 0x8000;

  if (writeReg(0x3000, 0xff, 0x20) < 0) {  // reset firmware MCU
    return 5;
  }

  for (size_t i = 0; i < sizeof(OV5640_AF_Config); i++) {
    if (writeReg(addr, 0xff, OV5640_AF_Config[i]) < 0) {
      return 5;
    }

    addr++;
  }

  if (writeReg(OV5640_CMD_MAIN,      0xff, 0x00) < 0) return 5;
  if (writeReg(OV5640_CMD_ACK,       0xff, 0x00) < 0) return 5;
  if (writeReg(OV5640_CMD_PARA0,     0xff, 0x00) < 0) return 5;
  if (writeReg(OV5640_CMD_PARA1,     0xff, 0x00) < 0) return 5;
  if (writeReg(OV5640_CMD_PARA2,     0xff, 0x00) < 0) return 5;
  if (writeReg(OV5640_CMD_PARA3,     0xff, 0x00) < 0) return 5;
  if (writeReg(OV5640_CMD_PARA4,     0xff, 0x00) < 0) return 5;
  if (writeReg(OV5640_CMD_FW_STATUS, 0xff, 0x7f) < 0) return 5;
  if (writeReg(0x3000,               0xff, 0x00) < 0) return 5;

  for (uint16_t i = 0; i < 1000; i++) {
    int state = readReg(OV5640_CMD_FW_STATUS, 0xff);

    if (state < 0) {
      return 5;
    }

    if (((uint8_t)state) == FW_STATUS_S_IDLE) {
      return 0;
    }

    delay(5);
  }

  return 1;
}

uint8_t OV5640::autoFocusMode() {
  if (!isOV5640) {
    return 3;
  }

  if (sensor == nullptr || sensor->set_reg == nullptr || sensor->get_reg == nullptr) {
    return 4;
  }

  if (writeReg(OV5640_CMD_MAIN, 0xff, 0x01) < 0) return 5;
  if (writeReg(OV5640_CMD_MAIN, 0xff, 0x08) < 0) return 5;

  uint8_t rc = waitForAckClear(1000);
  if (rc != 0) return rc;

  if (writeReg(OV5640_CMD_ACK,  0xff, 0x01) < 0) return 5;
  if (writeReg(OV5640_CMD_MAIN, 0xff, AF_CONTINUE_AUTO_FOCUS) < 0) return 5;

  return waitForAckClear(1000);
}

uint8_t OV5640::singleFocusMode() {
  if (!isOV5640) {
    return 3;
  }

  if (sensor == nullptr || sensor->set_reg == nullptr || sensor->get_reg == nullptr) {
    return 4;
  }

  if (writeReg(OV5640_CMD_ACK,  0xff, 0x01) < 0) return 5;
  if (writeReg(OV5640_CMD_MAIN, 0xff, AF_TRIG_SINGLE_AUTO_FOCUS) < 0) return 5;

  return waitForAckClear(1000);
}

uint8_t OV5640::getFWStatus() {
  if (!isOV5640) {
    return 0xFF;
  }

  int rc = readReg(OV5640_CMD_FW_STATUS, 0xff);

  if (rc < 0) {
    return 0xFE;
  }

  return (uint8_t)rc;
}
