#include <stdint.h>
#include <py32f0xx_ll_i2c.h>

#include "i2c.h"
#include "queue.h"
#include "btn_queue.h"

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

inline bool I2CStop()
{
    if(!LL_I2C_IsActiveFlag_STOP(I2C1)) return false;
    LL_I2C_ClearFlag_STOP(I2C1);
    return true;    
}

inline bool I2CAF()
{
    if (!LL_I2C_IsActiveFlag_AF(I2C1)) return false;
    LL_I2C_ClearFlag_AF(I2C1);
    return true;    
}


inline bool I2CError()
{
    if(!(LL_I2C_IsActiveFlag_OVR(I2C1) || LL_I2C_IsActiveFlag_BERR(I2C1))) return false;
    LL_I2C_ClearFlag_BERR(I2C1);
    LL_I2C_ClearFlag_OVR(I2C1);
    return true;
}

// Variables from 'main_logic.cpp'
extern uint16_t buttonState;
extern bool requestButtonState;
//////////

extern "C" void I2C1_IRQHandler()
{
    static uint16_t tmp;
    static uint8_t counter;

    switch(state)
    {
        case I2CState::Idle:
        {
            if (!LL_I2C_IsActiveFlag_ADDR(I2C1)) break;
            if (LL_I2C_GetTransferDirection(I2C1) == LL_I2C_DIRECTION_READ) {state = I2CState::Read; break;}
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
        }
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
            if (I2CError() || I2CAF())
            {
                i2c_read_queue.push(I2CT_Error, I2CT_Error);
                state = I2CState::Idle;
                break;
            }
            break;

#define COMMON_WRITE \
            if (I2CStop() || I2CAF())                          \
            {                                                  \
                state = I2CState::Idle;                        \
                break;                                         \
            }                                                  \
            if (I2CError())                                    \
            {                                                  \
                i2c_read_queue.push(I2CT_Error, I2CT_Error);   \
                state = I2CState::Idle;                        \
                break;                                         \
            }                                                  \
            if (!I2CWriteReady()) break

        case I2CState::SendB2:
            COMMON_WRITE;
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
            COMMON_WRITE;
            I2CWriteData( tmp | 0x80);
            state = I2CState::SendBtn1;
            break;           
        case I2CState::SendBtn1:
        {
            COMMON_WRITE;
            I2CWriteData(GetButtonFromQueue());
            uint8_t cnt = GetTotalButtons(64+counter);
            if(cnt > counter && cnt > 1)
            {
                counter = cnt-counter-1;
                state = I2CState::SendCounter;
                break;
            }
            state = I2CState::SendBtns;
            break;
        }
        case I2CState::SendCounter:
            COMMON_WRITE;
            I2CWriteData(counter);
            state = I2CState::SendBtns;
            break;
        case I2CState::SendBtns:
            COMMON_WRITE;
            I2CWriteData(GetButtonFromQueue());
            break;            
    }
}
