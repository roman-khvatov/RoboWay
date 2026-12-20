/*I2C from PY32F002A*/

#include <stdint.h>
#include <stddef.h>

#include "threads.h"
#include "bit_utils.h"
#include "btn_queue.h"
#include "main_logic.h"
#include "hardware.h"

#include "py32f0xx_bsp_printf.h"

/*max timeout delay = 300ms*/

void QuadEncoderTask()
{
    /*code*/
    THREAD_WITH_DELAY();
    for(;;)
    {
        DELAY_WITH_RESTART(500_mks, QuadEncoderButtons() != 0);

        static uint8_t buttonState;
        
        WAIT((buttonState = QuadEncoderButtons()) != 0);
        
        if(buttonState == 3) continue;
        
        SendQuadEncoderValue(buttonState == 1 ? 1 : -1);
        
        DELAY(1_ms);            
    }
}

uint16_t buttonState;

void ButtonsTask()
{
    THREAD_WITH_DELAY();
    for(;;)
    {
        uint16_t newButtonState = WAIT_STABLE(2_ms, ReadButtons());
        for(auto index: BitsScan(newButtonState &~ buttonState))
        {
            SendButton(index, ButtonPressed);
        }
        for(auto index: BitsScan(~newButtonState & buttonState))
        {
            SendButton(index, ButtonRelease);
        }
        buttonState = newButtonState;    
    }    
}

int checkOneButton()
{
    if(total1(buttonState) != 1) return -1;
    return first1(buttonState);
}

#define WAIT_AUTOREPEAT(count) for(waitCounter = 0; waitCounter < count; ++waitCounter) if(WAIT_WITH_TIMEOUT(100_ms, currentButton != checkOneButton())) RESTART()

uint8_t AutoRepeatOne = 10;
uint8_t AutoRepeatTwo = 5;

void AutoRepeatTask()
{
    static int waitCounter;
    THREAD_WITH_DELAY();
    for(;;)
    {
        static int currentButton;
        currentButton = checkOneButton();
        if(currentButton == -1) RESTART();
        WAIT_AUTOREPEAT(AutoRepeatOne+1);
        SendButton(currentButton, ButtonAutoRepeatOne);
        for(;;)
        {
            WAIT_AUTOREPEAT(AutoRepeatTwo+1);
            SendButton(currentButton, ButtonAutoRepeatTwo);
        }        
    }
}

#if 0
enum I2CTaskSchedule
{
    Idle,
    Read,
    Write,
} currentSchedule;

void I2CSelectTask()
{
    THREAD();
    for(;;)
    {
        WAIT(I2CAcceptedAddress());
        currentSchedule = isI2CRead() ? Read : Write;
//        {BSP_UART_TxHex8(currentSchedule); BSP_UART_TxString(" I2C Select\n");}
        YIELD();
    }
}

#define I2CREAD()       ( {WAIT(I2CReadReady());  if(I2CAborted()) {currentSchedule = Idle; RESTART();}; I2CReadData();} )
#define I2CWRITE(data) do {WAIT(I2CWriteReady()); if(I2CAborted()) {currentSchedule = Idle; RESTART();}; I2CWriteData(data);} while (0)
#endif

#define I2CREAD() \
({                                                       \
    int16_t cmd = i2c_read_queue.get(I2CT_None);         \
    if (cmd < 0)                                         \
    {                                                    \
        if (cmd == I2CT_Error) I2CInit();                \
        RESTART();                                       \
    }                                                    \
    cmd;                                                 \
})

bool requestButtonState;

void I2CReadTask()
{
    THREAD();

    uint8_t cmd = I2CREAD();
    {BSP_UART_TxHex8(cmd); BSP_UART_TxString(" I2C Read\n");}

    switch(cmd)
    {
        case 0: EnableInterrupt(); break;
        case 1: TurnOLEDOn(); break;
        case 2: TurnOLEDOff(); break;
        case 3: {
            AutoRepeatOne = I2CREAD();
            AutoRepeatTwo = AutoRepeatOne / 2;
            AutoRepeatTwo = I2CREAD();
        } break;
        case 4: requestButtonState = true; break;
        default: {
            uint8_t ButtonIndex = (cmd >> 4) & 15;
            uint8_t ButtonSetup = cmd & 15;
            if(ButtonIndex == 0 || ButtonIndex == 14) break;
            if(ButtonIndex != 15)
            {
                ButtonsSetup[ButtonIndex-1] = ButtonSetup;
            }
            else
            {
                for(int i = 0; i < 13; i++)
                {
                    ButtonsSetup[i] = ButtonSetup;                                                
                }
            }    
        } break;
    }
    RESTART();
}

#if 0
void I2CWriteTask()
{
    THREAD();
    for(;;)
    {
        static uint16_t tmp;
        static uint8_t counter;
        counter = 0;
        if(requestButtonState)
        {
            requestButtonState = false;
            tmp = buttonState;
            counter = GetTotalButtons(7);
            tmp |= counter << 12;
            I2CWRITE(tmp);
            I2CWRITE(tmp >> 8);
        }
        tmp = GetQuadEncValue();
        if(tmp != 0)
        {
            ClearQuadEncValue();
            I2CWRITE( tmp | 0x80);
        }
        I2CWRITE(GetButtonFromQueue());
        tmp = GetTotalButtons(64+counter);
        if(tmp > counter && tmp > 1)
        {
            I2CWRITE(tmp-counter-1);
        }
        for(;;) I2CWRITE(GetButtonFromQueue()); 
    }
}
#endif

int main()
{
    /*initialisations*/
    hardware_init();
    BSP_USART_Config(9600);
    
    /*run tasks*/
    for(;;)
    {
        QuadEncoderTask();
        ButtonsTask();
        AutoRepeatTask();
//        if(currentSchedule == Idle) I2CSelectTask();
//        switch(currentSchedule)
//        {
//            case Read: I2CReadTask(); break;
//            case Write: I2CWriteTask(); break;
//            default: ;
//        }            
        I2CReadTask();
        //BSP_UART_TxChar(0Xff);
        //BSP_UART_TxString("Hello!\r\n");
    }
}

// Empty stubs to silence linker (functions will be discarded in any case)
extern "C" {
 __attribute__((naked)) void _close() {}
 __attribute__((naked)) void _lseek() {}
 __attribute__((naked)) void _read() {}
 __attribute__((naked)) void _write() {}

}

