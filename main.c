#include <stido.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stddef.h>
#include <stdlib.h>

typedef int8_t i8;
typedef int16_t i16;
typedef int32_t i32;
typedef int64_t i64;
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

typedef i8 b8;
typedef i32 b32;

int main (void) {

    return 0;
}

u16 reverse_u16(u16 n) {
    u16 o = n;
    o = ((o & 0xAAAA) >> 1) | ((o & 0x5555) >> 1); // swap adjacent bits
    o = ((o & 0xCCCC) >> 2) | ((o & 0x3333) >> 2); // swap groups of 2
    o = ((o & 0xF0F0) >> 4) | ((o & 0x0F0F) >> 4); // swap groups of 4
    o = ((o & 0xFF00) >> 8) | ((o & 0x00FF) >> 8); // swap groups of 8

    return o;
}