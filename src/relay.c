/*
 * relay.c
 *
 * Created: Nov 2021
 * Author: Arjan te Marvelde
 *
 * Two PCF8574 expanders are on the I2C bus, one on the RX and one on the BPF
 * board.
 * The RX (0x42) bit assignments:
 *  0x03: Enable -20dB and -10dB attenuators    REL_ATT_30
 *  0x01: Enable -20dB attenuator               REL_ATT_20
 *  0x02: Enable -10dB attenuator               REL_ATT_10
 *  0x04: Enable +10dB pre-amplifier            REL_PRE_10
 *  0x00: No attenuator or pre-amp              REL_ATT_00
 *
 * The BPF (0x40) bit assignments:
 *  0x01: Enable LPF  2.5 MHz                   REL_LPF2
 *  0x02: Enable BPF  2.0 - 6.0 MHz             REL_BPF6
 *  0x04: Enable BPF  5.0 -12.0 MHz             REL_BPF12
 *  0x08: Enable BPF 10.0 -24.0 MHz             REL_BPF24
 *  0x10: Enable BPF 20.0 -40.0 MHz             REL_BPF40
 *
 */
#include "relay.h"

#include <stdio.h>
#include <string.h>

#include "hardware/i2c.h"
#include "pico/stdlib.h"

#include "usdr.h"

void RelaySetBand(int val) {
  uint8_t data[2];

  data[0] = ((uint8_t)val) & 0xff;
  if (I2cPutData(i2c0, I2C_BPF, data, 1, false) < 0) {
    I2cPutData(i2c0, I2C_BPF, data, 1, false);
  }
  sleep_ms(1);
}

int RelayGetBand(void) {
  uint8_t data[2];
  int ret;

  data[0] = 0;
  ret = I2cGetData(i2c0, I2C_BPF, data, 1, false);
  if (ret < 0) {
    ret = I2cGetData(i2c0, I2C_BPF, data, 1, false);
  }
  if (ret >= 0) {
    ret = data[0];
  }
  return ret;
}

void RelaySetAttn(int val) {
  uint8_t data[2];

  data[0] = ((uint8_t)val) & 0x07;
  if (I2cPutData(i2c0, I2C_RX, data, 1, false) < 0) {
    I2cPutData(i2c0, I2C_RX, data, 1, false);
  }
  sleep_ms(1);
}

int RelayGetAttn(void) {
  uint8_t data[2];
  int ret;

  data[0] = 0;
  ret = I2cGetData(i2c0, I2C_RX, data, 1, false);
  if (ret < 0) {
    ret = I2cGetData(i2c0, I2C_RX, data, 1, false);
  }
  if (ret >= 0) {
    ret = data[0];
  }
  return ret;
}

void RelayInit(void) {
  RelaySetAttn(REL_ATT_00);
  sleep_ms(1);
  RelaySetBand(REL_BPF12);
}
