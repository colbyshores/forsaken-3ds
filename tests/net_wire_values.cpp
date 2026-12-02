/* net_wire_values.cpp -- layout numbers of every wire record, as a constant
 * array in section .netwire (see net_wire_values.h). Compiled for the host
 * into net_wire_manifest and, with the 3DS compiler and flags, into an object
 * whose .netwire section net_wire_manifest --values decodes.
 */

#include <stddef.h>
#include "net/networking.h"
#include "net/p2p_wire.h"
#include "net_wire_values.h"

/* A field's size goes through a null object (unevaluated) so that member
 * paths such as address.host work as well as plain names. */
#define W_SIZE( T )			(unsigned) sizeof( T ), (unsigned) alignof( T ),
#define W_FIELD( T, f )		(unsigned) offsetof( T, f ), (unsigned) sizeof( ((T *) nullptr)->f ),

__attribute__(( used, section( ".netwire" ) ))
extern const unsigned net_wire_values[ NET_WIRE_COUNT ] = {
#include "net_wire_layout.def"
};
#undef W_SIZE
#undef W_FIELD
