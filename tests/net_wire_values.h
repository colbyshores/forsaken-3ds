#pragma once

/* net_wire_values.h -- the layout numbers of net_wire_layout.def
 *
 * net_wire_values.cpp fills net_wire_values[] with two numbers per line of
 * the .def (size and alignment of a record, offset and size of a field), in
 * the .def's order, in a section of its own (.netwire) so the array can be
 * pulled out of an object built for another target with objcopy.
 */

#define W_SIZE( T )			+ 2
#define W_FIELD( T, f )		+ 2
constexpr unsigned NET_WIRE_COUNT = 0
#include "net_wire_layout.def"
;
#undef W_SIZE
#undef W_FIELD

extern const unsigned net_wire_values[ NET_WIRE_COUNT ];
