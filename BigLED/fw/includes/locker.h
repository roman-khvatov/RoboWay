#pragma once
#include <py32f0xx.h>

class Lock {
    uint32_t primask;
public:
    Lock()
    {
        primask = __get_PRIMASK();
        __disable_irq();
    }

    ~Lock()
    {
        __set_PRIMASK(primask);
    }
};
