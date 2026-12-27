// This file must NOT compile: capacity 0 is rejected by static_assert.
#include "RAMstream.h"

static ramstream::RingBuffer<0> buffer;
