/* Aster | Access to the owning native transport | 2026-11-25
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_NET_TRANSPORT_CONTEXT_H
#define ASTER_NET_TRANSPORT_CONTEXT_H
#include "aster/net.h"
/* Returns the context only to its own transport implementation. */
void *net_transport_context(const Aster *,void (*destroy)(void *));
#endif
