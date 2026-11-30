/*
 * Host-side stand-in for board.h: only the accelerometer I2C helpers
 * that source/dsp.c uses. fake_board.c simulates an MMA8652FC.
 */
#ifndef FAKE_BOARD_H
#define FAKE_BOARD_H

#include <stdint.h>

typedef int32_t status_t;
#define kStatus_Success 0
#define kStatus_Fail    1

void BOARD_Accel_I2C_Init(void);
status_t BOARD_Accel_I2C_Send(uint8_t deviceAddress, uint32_t subAddress, uint8_t subaddressSize, uint32_t txBuff);
status_t BOARD_Accel_I2C_Receive(
    uint8_t deviceAddress, uint32_t subAddress, uint8_t subaddressSize, uint8_t *rxBuff, uint8_t rxBuffSize);

/* test controls: raw 12-bit samples returned for X, Y, Z */
extern int16_t fake_accel_raw[3];
extern uint8_t fake_accel_ctrl1;

#endif
