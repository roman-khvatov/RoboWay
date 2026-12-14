#pragma once

#include <stdlib.h>

template<class Item, const size_t Size>
class Queue {
    Item buffer[Size];
    static constexpr size_t Mask = Size-1;
    size_t read_ptr = 0;
    size_t size = 0;
    static_assert(Size && !(Size & (Size-1)), "Size expectedf to be power of 2");
public:
    bool push(Item value)
    {
        if (size < Size)
        {
            buffer[(read_ptr + size) & Mask] = value;
            size++;
            return true;
        }
        return false;
    }

    void patch_last(Item value)
    {
        buffer[(read_ptr + size - 1) & Mask] = value;
    }

    bool push(Item value, Item overflow)
    {
        if (push(value)) return true;
        patch_last(overflow);
        return false;
    }

    size_t get_size() const {return size;}

    Item get()
    {
        if (!size) return {};
        Item result = buffer[read_ptr];
        ++read_ptr &= Mask;
        size--;
        return result;
    }
};
