#pragma once
#include "queue.h"

using I2CQueue = Queue<int16_t, 64>;
extern I2CQueue i2c_read_queue;

extern uint16_t buttonState;
extern bool requestButtonState;

enum I2CTags : int16_t {
    I2CT_Stop = -1,
    I2CT_Error = -2,
    I2CT_Overflow = -3,
    I2CT_None = -4
};
