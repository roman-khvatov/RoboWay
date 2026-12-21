#include <stdint.h>
#include <py32f0xx_ll_i2c.h>

#include "btn_queue.h"
#include "main_logic.h"

#include "py32f0xx_bsp_printf.h"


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

I2CQueue i2c_read_queue;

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

inline uint8_t I2CReadData()
{
    return LL_I2C_ReceiveData8(I2C1);
}

inline void I2CWriteData(uint8_t data)
{
    //returns write data if I2CWriteReady is true
    LL_I2C_TransmitData8(I2C1, data);
}

inline bool I2CReadReady()
{
    return LL_I2C_IsActiveFlag_RXNE(I2C1); // || LL_I2C_IsActiveFlag_BTF(I2C1);
}

inline bool I2CWriteReady()
{
    return LL_I2C_IsActiveFlag_TXE(I2C1); // || LL_I2C_IsActiveFlag_BTF(I2C1);
}


extern "C" void I2C1_IRQHandler()
{
    static uint16_t tmp;
    static uint8_t counter;

    switch(state)
    {
        case I2CState::Idle:
        {
            if (!LL_I2C_IsActiveFlag_ADDR(I2C1)) break;
            LL_I2C_ClearFlag_ADDR(I2C1);
//            BSP_UART_TxString("Idle ->\n");
            if (LL_I2C_GetTransferDirection(I2C1) == LL_I2C_DIRECTION_READ) 
            {
                LL_I2C_AcknowledgeNextData(I2C1, LL_I2C_ACK); 
                state = I2CState::Read; 
//                BSP_UART_TxString("-> Read\n");
                break;
            }
            BSP_UART_TxString("Write\n");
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
            LL_I2C_AcknowledgeNextData(I2C1, LL_I2C_ACK);
            if (I2CReadReady())
            {
                i2c_read_queue.push(I2CReadData(), I2CT_Overflow);
                BSP_UART_TxString("Read Ready\n");
                // TODO: Make NACK if overflow
                break;
            }
            if (I2CStop())
            {
                BSP_UART_TxString("Stop\n");
                i2c_read_queue.push(I2CT_Stop, I2CT_Overflow);
                state = I2CState::Idle;
                break;
            }
            if (I2CError() || I2CAF())
            {
                BSP_UART_TxString("Error\n");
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
