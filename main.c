#include <stdio.h>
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

typedef struct {
    u8* str;
    u64 size;
} string8;

string8 read_file(const char* path);

int main (void) {
    string8 test0_gz = read_file("test0.gz");
    string8 test1_gz = read_file("test1.gz");

    printf("%ld, %ld\n", test0_gz.size, test1_gz.size);

    return 0;
}

string8 read_file(const char* path) {
    string8 out = { 0 };
    FILE* f = fopen(path, "rb"); // binary read

    if (f == NULL) {
        perror("Could not open file");
        exit(-1);
    }

    fseek(f, 0, SEEK_END); // go to end
    u64 size = ftell(f); // get current position of the file pointer
    fseek(f, 0, SEEK_SET); // go back to beginning

    out.size = size;
    out.str = malloc(size);

    fread(out.str, 1, out.size, f);

    fclose(f);

    return out;
}

u16 reverse_u16(u16 n) {
    u16 o = n;
    o = ((o & 0xAAAA) >> 1) | ((o & 0x5555) >> 1); // swap adjacent bits
    o = ((o & 0xCCCC) >> 2) | ((o & 0x3333) >> 2); // swap groups of 2
    o = ((o & 0xF0F0) >> 4) | ((o & 0x0F0F) >> 4); // swap groups of 4
    o = ((o & 0xFF00) >> 8) | ((o & 0x00FF) >> 8); // swap groups of 8

    return o;
}

#define reverse_bits(n, bits) (reverse_u16(n) >> (16 - bits));