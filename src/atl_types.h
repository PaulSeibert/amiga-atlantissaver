/* atl_types.h - the Amiga types, with host stand-ins so the simulation and renderer compile with
 * a plain gcc for the tests. LONG is always 32 bits (long on the Amiga, int32_t on the host). */
#ifndef ATL_TYPES_H
#define ATL_TYPES_H

#ifdef __m68k__
#include <exec/types.h>
#else
#include <stdint.h>
typedef int32_t LONG;
typedef uint32_t ULONG;
typedef int16_t WORD;
typedef uint16_t UWORD;
typedef int8_t BYTE;
typedef uint8_t UBYTE;
#endif

#endif
