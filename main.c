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
string8 gunzip(string8 input);
void inflate(string8 input, string8 out);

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

#define FTEXT       0b00001 // file contains text data
#define FHCRC       0b00010 // header crc16 is present
#define FEXTRA      0b00100 // extra field is present
#define FNAME       0b01000 // original filename is present
#define FCOMMENT    0b10000 // file comment is present

// fixed GZIP header = 10 bytes
string8 gunzip(string8 input) {
    u8 flags = input.str[3];

    u32 block_offset = 10; // skip fixed header

    // flags provide an additional variable length to the fixed header
    if (flags & FEXTRA) {
        u16 xlen = *(u16*)(input.str + 10);
        block_offset += 2 + xlen;
    }

    if (flags & FNAME) { while (input.str[block_offset++]); } // continue until you face null terminator
    
    if (flags & FCOMMENT) { while (input.str[block_offset++]); }// continue until you face null terminator
    
    if (flags & FHCRC) { block_offset += 2; }

    // 4 byte (32 bits) that stores the size of original uncompressed data module 2^32
    u32 isize = *(u32*)(input.str + input.size - 4); 

    string8 out = {
        .size = isize,
        .str = malloc(isize)
    }; // allocate memory where the decompressed data will be written

    string8 deflate_block = {
        .size = input.size - block_offset - 8, // 8 bytes = 4 bytes Checksum + 4 bytes isize
        .str = input.str + block_offset // the pointer to the first byte of the compressed data
    };

    inflate(deflate_block, out);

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

typedef struct {
    string8 backing;
    u64 bit_pos;
    u64 bit_size;
} bitstream;

bitstream bs_init(string8 backing) {
    return (bitstream) {
        .backing = backing,             // underlying compressed data
        .bit_pos = 0,                   // the current position in bits
        .bit_size = backing.size * 8    // total number of bits available
    };
}

u32 bit_masks[] = {
    0b000000000000000,
    0b000000000000001,
    0b000000000000011,
    0b000000000000111,
    0b000000000001111,
    0b000000000011111,
    0b000000000111111,
    0b000000001111111,
    0b000000011111111,
    0b000000111111111,
    0b000001111111111,
    0b000011111111111,
    0b000111111111111,
    0b001111111111111,
    0b011111111111111,
    0b111111111111111
};

// reads the next nbits without advancing
u32 bs_peek(bitstream* bs, u8 nbits) {
    if (nbits >= 16) {
        perror("Mask is 16 bits long");
        exit(-1);
    }
    u64 byte_pos = bs->bit_pos >> 3; // divide by 8 
    u32 bits = *(u32*)(bs->backing.str + byte_pos); // get the next for 4 byte including the byte we are in
    
    bits >>= bs->bit_pos % 8; // we get rid of the bits that are before our current bit but in the same byte

    return bits & bit_masks[nbits]; // mask the parts that we do not want to see
}

// samea as peek but we actually move the bit pos as well
u32 bs_take(bitstream* bs, u8 nbits) {
    if (nbits >= 16) {
        perror("Mask is 16 bits long");
        exit(-1);
    }
    u64 byte_pos = bs->bit_pos >> 3; // divide by 8
    u32 bits = *(u32*)(bs->backing.str + byte_pos);
    
    bits >>= bs->bit_pos % 8;
    bs->bit_pos += nbits;

    return bits & bit_masks[nbits];
}

typedef struct {
    u16 len;
    u16 code;
} generic_huff_node;

#define MAX_BITS 15

void build_huff_tree(generic_huff_node* nodes, u32 node_count) {
    u32 bl_count[MAX_BITS + 1] = { 0 };

    for (u32 i=0; i < node_count; i++) {
        bl_count[nodes[i].len]++;
    } // count code lengths
    
    u32 next_code[MAX_BITS + 1] = { 0 };
    
    u32 code = 0;

    // calculate the code for each len count
    bl_count[0] = 0;
    for (u32 bits = 1; bits <= MAX_BITS; bits++) {
        code = (code + bl_count[bits-1] << 1);
        next_code[bits] = code;
    }

    // assing huffman codes to the nodes
    for (u32 n=0; n<node_count; n++) {
        if (nodes[n].len != 0) {
            nodes[n].code = next_code[nodes[n].len]++;
        }
    }
}

typedef struct {
    u16 code;
    u8 bits_used;
    u8 extra_bits;
    u16 length_base;
} ll_lut_node;

typedef struct {
    u8 bits_used;
    u8 extra_bits;
    u16 dist_base;
} dist_lut_node;

u8 ll_extras[] = {
    0, 0, 0, 0, 0, 0, 0, 0, // 257-264
    1, 1, 1, 1,             // 265-268
    2, 2, 2, 2,             // 269-272
    3, 3, 3, 3,             // 273-276
    4, 4, 4, 4,             // 277-280
    5, 5, 5, 5,             // 281-284
    0                       // 285
};

u16 ll_bases[] = {
    3,   4,   5,   6,   7,   8,   9,  10, // 257-264
    11,  13,  15,  17,                     // 265-268
    19,  23,  27,  31,                     // 269-272
    35,  43,  51,  59,                     // 273-276
    67,  83,  99, 115,                     // 277-280
    131, 163, 195, 227,                     // 281-284
    258                                     // 285
};

u8 dist_extras[] = {
    0, 0, 0, 0, // 0-3
    1, 1,       // 4-5
    2, 2,       // 6-7
    3, 3,       // 8-9
    4, 4,       // 10-11
    5, 5,       // 12-13
    6, 6,       // 14-15
    7, 7,       // 16-17
    8, 8,       // 18-19
    9, 9,       // 20-21
    10, 10,     // 22-23
    11, 11,     // 24-25
    12, 12,     // 26-27
    13, 13      // 28-29
};

u16 dist_bases[] = {
    1,     2,     3,     4, // 0-3
    5,     7,               // 4-5
    9,     13,              // 6-7
    17,    25,              // 8-9
    33,    49,              // 10-11
    65,    97,              // 12-13
    129,   193,             // 14-15
    257,   385,             // 16-17
    513,   769,             // 18-19
    1025,  1537,            // 20-21
    2049,  3073,            // 22-23
    4097,  6145,            // 24-25
    8193,  12289,           // 26-27
    16385, 24577            // 28-29
};

u64 _huff_impl(
    bitstream* bs,
    u8* out,
    u64 pos,
    generic_huff_node* ll_nodes,
    generic_huff_node* dist_nodes
) {
    u32 max_ll_bits = 0;
    u32 max_dist_bits = 0;

    for (u32 i=0; i<286; i++) {
        if (ll_nodes[i].len > max_ll_bits) {
            max_ll_bits = ll_nodes[i].len;
        }
    }

    for (u32 i=0; i<30; i++) {
        if (dist_nodes[i].len > max_dist_bits) {
            max_dist_bits = dist_nodes[i].len;
        }
    }

    u32 ll_lut_size = sizeof(ll_lut_node) * (1 << max_ll_bits);
    u32 dist_lut_size = sizeof(dist_lut_node) * (1 << max_dist_bits);

    ll_lut_node* ll_lut = malloc(ll_lut_size);
    dist_lut_node* dist_lut = malloc(dist_lut_size);

    memset(ll_lut, 0, ll_lut_size);
    memset(dist_lut, 0, dist_lut_size);

    for (u32 i=0; i < 286; i++) {
        u32 len = ll_nodes[i].len;
        u32 code = ll_nodes[i].code;

        if (len == 0) {continue; }

        ll_lut_node lut_node = {
            .code = i,
            .bits_used = len,
            .extra_bits = i <= 257 ? 0 : ll_extras[i - 287],
            .length_base = i <= 257 ? 0 : ll_bases[i - 287]
        };

        u32 leftover_bits = max_ll_bits - len;
        u32 leftover_max = (1 << leftover_bits) - 1;

        for (u32 leftover = 0; leftover <= leftover_max; leftover++) {
            u32 index = reverse_bits(
                (code << leftover_bits) | leftover,
                max_ll_bits
            );

            ll_lut[index] = lut_node;
        }
    }

    for (u32 i=0; i < 286; i++) {
        u32 len = dist_nodes[i].len;
        u32 code = dist_nodes[i].code;

        if (len == 0) {continue; }

        ll_lut_node lut_node = {
            .bits_used = len,
            .extra_bits = dist_extras[i - 287],
            .dist_base = dist_bases[i - 287]
        };

        u32 leftover_bits = max_dist_bits - len;
        u32 leftover_max = (1 << leftover_bits) - 1;

        for (u32 leftover = 0; leftover <= leftover_max; leftover++) {
            u32 index = reverse_bits(
                (code << leftover_bits) | leftover,
                max_dist_bits
            );

            dist_lut[index] = lut_node;
        }
    }

    while (bs->bit_pos < bs->bit_size) {
        u32 ll_peek_bits = bs_peek(bs, max_ll_bits);
        ll_lut_node ll_node = ll_lut[ll_peek_bits];
        bs->bit_pos += ll_node.bits_used;

        u32 code = ll_node.code;

        if (code < 256) {
            out[pos++] = code;
        } else if (code == 256) {
            break;
        } else {
            u32 length = ll_node.length_base + bs_take(bs, ll_node.extra_bits);

            u32 dist_peek_bits = bs_peek(bs, max_dist_bits);
            dist_lut_node dist_node = dist_lut[dist_peek_bits];
            bs->bit_pos += dist_node.bits_used;

            u32 dist = dist_node.dist_base + bs_take(bs, dist_node.extra_bits);

            while (length--) {
                out[pos] = out[pos - dist];
                pos++;
            }
        }
    }

    return pos;
}

u64 _dynamic_block(bitstream* bs, u8* out, u64 pos) {
    return pos;
}

u64 _fixed_block(bitstream* bs, u8* out, u64 pos) {
    generic_huff_node ll_nodes[288] = { 0 };
    generic_huff_node dist_nodes[32] = { 0 };

    for (u32 i=0; i<=143; i++) {ll_nodes[i].len = 8; }
    for (u32 i=144; i<=255; i++) {ll_nodes[i].len = 9; }
    for (u32 i=256; i<=279; i++) {ll_nodes[i].len = 7; }
    for (u32 i=280; i<=287; i++) {ll_nodes[i].len = 8; }

    for (u32 i=0; i<32; i++) {dist_nodes[i].len = 5; }

    build_huff_tree(ll_nodes, 288);
    build_huff_tree(dist_nodes, 32);
    
    return _huff_impl(bs, out, pos, ll_nodes, dist_nodes);
}


void inflate(string8 input, string8 out) {
    bitstream bs = bs_init(input);

    u64 pos = 0;

    b32 last_block = false;

    while (!last_block) {
        last_block = bs_take(&bs, 1); // 1 if last block
        u32 block_type = bs_take(&bs, 2); // how is this data compressed

        printf("Block type: %u\n", block_type);
        
        switch (block_type) {
            case 0b00: break; // no compression
            case 0b01: { // fixed huffman codes
                pos = _fixed_block(&bs, out.str, pos);
                break;
            };
            case 0b10: { // dynamic huffman codes
                pos = _dynamic_block(&bs, out.str, pos);
            };
            case 0b11: break; // reserved
        }

        exit(1);
    }
}