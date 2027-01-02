#ifndef DUMP_BUFFER_H
#define DUMP_BUFFER_H

#include <stdint.h>

#define DOLOS_BLOCK_WORDS 256U
#define DOLOS_BLOCK_BYTES (DOLOS_BLOCK_WORDS * 4U)
#define DOLOS_DUMP_BANKS 2U

extern uint32_t dolos_dump_buf[DOLOS_DUMP_BANKS][DOLOS_BLOCK_WORDS];

#endif