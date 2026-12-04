/* Aster | A S T E R | 2026-11-17
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "net_internal.h"
AsterStatus aster_http_start(Aster *a,const AsterHttpRequest *q,AsterHttpCompletion f,void *c,uint64_t *id)
{(void)a;(void)q;(void)f;(void)c;if(id)*id=0;return ASTER_UNSUPPORTED;}
AsterStatus aster_http_set_idle_timeout(Aster *a,uint64_t ns){(void)a;(void)ns;return ASTER_UNSUPPORTED;}
bool aster_http_cancel(Aster *a,uint64_t id){(void)a;(void)id;return false;}
void net_http_forget(Aster *a,uint64_t id){(void)a;(void)id;}

AsterStatus net_http_watch_headers(Aster *a,uint64_t id,AsterHttpCompletion f,void *c)
{(void)a;(void)id;(void)f;(void)c;return ASTER_UNSUPPORTED;}
