#include <stdint.h>

#include "i2c.h"
#include "queue.h"

enum class I2CState {
    Idle,
    Read,
    SendB2,
    SendQEnc,
    SendBtn1,
    SendCounter,
    SendBtns
};

static I2CState state = I2CState::Idle;

Queue<int16_t, 64> i2c_read_queue;

enum I2CTags : int16_t {
    I2CT_Stop = -1,
    I2CT_Error = -2,
    I2CT_Overflow = -3
};

void i2c_interrupt()
{
    static uint16_t tmp;
    static uint8_t counter;

    switch(state)
    {
        case I2CState::Idle:
            if (!I2CAcceptedAddress()) break;
            if (isI2CRead()) {state = I2CState::Read; break;}
            counter = 0;
            if (requestButtonState)
            {
                requestButtonState = false;
                tmp = buttonState;
                counter = GetTotalButtons(7);
                tmp |= counter << 12;
                I2CWriteData(tmp>>8);
                state = I2CState::SendB2;
                break;
            }
            uint8_t cnt = GetQuadEncValueAndReset();
            if (cnt)
            {
                I2CWriteData( cnt | 0x80);
                state = I2CState::SendBtn1;
                break;
            }
            I2CWriteData(GetButtonFromQueue());
            cnt = GetTotalButtons(64+counter);
            if(cnt > counter && cnt > 1)
            {
                counter = cnt-counter-1;
                state = I2CState::SendCounter;
                break;
            }
            state = I2CState::SendBtns;
            break;
        case I2CState::Read:
            if (I2CReadReady())
            {
                i2c_read_queue.push(I2CReadData(), I2CT_Overflow);
                // TODO: Make NACK if overflow
                break;
            }
            if (I2CStop())
            {
                i2c_read_queue.push(I2CT_Stop, I2CT_Overflow);
                state = I2CState::Idle;
                break;
            }
            if (I2CError())
            {
                i2c_read_queue.push(I2CT_Error, I2CT_Overflow);
                state = I2CState::Idle;
                break;
            }
            break;
        case I2CState::SendB2:
            if (I2CStop())
            {
                state = I2CState::Idle;
                break;
            }
            if (I2CError())
            {
                i2c_read_queue.push(I2CT_Error, I2CT_Overflow);
                state = I2CState::Idle;
                break;
            }
            if (!I2CWriteReady()) break;
            I2CWriteData(tmp);
            tmp = GetQuadEncValueAndReset();
            if (tmp)
            {
                state = I2CState::SendQEnc;
                break;
            }
            state = I2CState::SendBtn1;
            break;           
        case I2CState::SendQEnc:
            if (I2CStop())
            {
                state = I2CState::Idle;
                break;
            }
            if (I2CError())
            {
                i2c_read_queue.push(I2CT_Error, I2CT_Overflow);
                state = I2CState::Idle;
                break;
            }
            if (!I2CWriteReady()) break;
            I2CWriteData( tmp | 0x80);
            state = I2CState::SendBtn1;
            break;           
        case I2CState::SendBtn1:
            if (I2CStop())
            {
                state = I2CState::Idle;
                break;
            }
            if (I2CError())
            {
                i2c_read_queue.push(I2CT_Error, I2CT_Overflow);
                state = I2CState::Idle;
                break;
            }
            if (!I2CWriteReady()) break;
            I2CWriteData(GetButtonFromQueue());
            cnt = GetTotalButtons(64+counter);
            if(cnt > counter && cnt > 1)
            {
                counter = cnt-counter-1;
                state = I2CState::SendCounter;
                break;
            }
            state = I2CState::SendBtns;
            break;
        case I2CState::SendCounter:
            if (I2CStop())
            {
                state = I2CState::Idle;
                break;
            }
            if (I2CError())
            {
                i2c_read_queue.push(I2CT_Error, I2CT_Overflow);
                state = I2CState::Idle;
                break;
            }
            if (!I2CWriteReady()) break;
            I2CWriteData(counter);
            state = I2CState::SendBtns;
            break;
        case I2CState::SendBtns:
            if (I2CStop())
            {
                state = I2CState::Idle;
                break;
            }
            if (I2CError())
            {
                i2c_read_queue.push(I2CT_Error, I2CT_Overflow);
                state = I2CState::Idle;
                break;
            }
            if (!I2CWriteReady()) break;
            I2CWriteData(GetButtonFromQueue());
            break;            
    }
    // reset INT flag !!!
}
