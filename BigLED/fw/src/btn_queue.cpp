#include <stdint.h>
#include <algorithm>

#include "btn_queue.h"
#include "hardware.h"
#include "queue.h"
#include "threads.h"
#include "locker.h"


int8_t current_quadenc_value;

// +/- 1 to QEncoder value. Avoid overflow (+/- 64 is maximum QEncoder value)
void SendQuadEncoderValue(int delta)
{
    bool signal;
    {
        Lock lock;
        current_quadenc_value += delta;
        if(current_quadenc_value > 64)
        {
            current_quadenc_value = 64;
        }
        else if(current_quadenc_value < -64)
        {
            current_quadenc_value = -64;
        }
        signal = current_quadenc_value != 0;
    }
    if (signal) SignalInterrupt(true);    

}

#if 0
// Return current QEncode value
int8_t GetQuadEncValue()
{
    return current_quadenc_value;    
}

// Clear current QEncode value
void ClearQuadEncValue()
{
    current_quadenc_value = 0;        
    if (!GetTotalButtons(1)) SignalInterrupt(false);    
}
#endif

int8_t GetQuadEncValueAndReset()
{
    bool signal;
    int8_t result;
    {
        Lock lock;
        result = current_quadenc_value;
        current_quadenc_value = 0;        
        signal = !GetTotalButtons(1); 
    }
    if (signal) SignalInterrupt(false);
    return result;
}

/////////////////////////////////////////////////////////////////////////////
uint8_t ButtonsSetup[13]; // Setup of events of interest (bitset of ButtonState for each button)

Queue<uint8_t, 64> ButtonsBuffer;

// Put Button event in queue (if we interested in this event for this Button)
// On queue overflow patch last Button event to 'Overflow'
void SendButton(int buttonIndex, ButtonState state)
{
    if((ButtonsSetup[buttonIndex] >> state) &1)
    {
        ButtonsBuffer.push(state + ((buttonIndex +1) << 2), 1);
        SignalInterrupt(true);    
    }    
}

// Get total buttons in queue. Limit returned value by 'max_value'
uint8_t GetTotalButtons(uint8_t max_value)
{
    return std::min<uint8_t>(max_value, ButtonsBuffer.get_size());
}

// Fetch Button from queue. Returns 0 if no button in queue
uint8_t GetButtonFromQueue()
{
    uint8_t result = ButtonsBuffer.get();
    if (ButtonsBuffer.get_size() == 0 && current_quadenc_value == 0) SignalInterrupt(false);    
    return result;
}

