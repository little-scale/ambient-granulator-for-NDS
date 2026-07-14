#include <assert.h>
#include <stdio.h>

#include "grain_position.h"

int main(void)
{
    for (unsigned int random_value = 0; random_value < 10000; random_value++) {
        int bipolar = grain_range_offset(24, random_value);
        int unipolar = grain_range_offset(-24, random_value);
        assert(bipolar >= -24 && bipolar <= 24);
        assert(unipolar >= 0 && unipolar <= 24);
        assert(grain_range_offset(0, random_value) == 0);
    }

    assert(grain_range_offset(24, 0) == -24);
    assert(grain_range_offset(-24, 0) == 0);
    puts("signed grain range modes passed");
    return 0;
}
