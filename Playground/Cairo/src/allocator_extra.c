/*
 * Aster | A S T E R
 * Playground/Cairo/src/allocator_extra.c | 2026-11-15
 * @link: https://shezw.com
 * @author: shezw
 * @email: hello@shezw.com
 */
#include "profile.h"
#include <string.h>
/* Library-only redirection also captures Pixman's pre-main constructor.
 * Restore the caller's TLS scope so adapter allocations retain ownership. */
void *ac_malloc(size_t n)
{
    int previous = ap_scope_enabled(); ap_scope(1);
    void *p = ap_malloc(n); ap_scope(previous); return p;
}
void *ac_calloc(size_t n, size_t size)
{
    int previous = ap_scope_enabled(); ap_scope(1);
    void *p = ap_calloc(n, size); ap_scope(previous); return p;
}
void *ac_realloc(void *p, size_t n)
{
    int previous = ap_scope_enabled(); ap_scope(1);
    void *result = ap_realloc(p, n); ap_scope(previous); return result;
}
char *ac_strdup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *p = ac_malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}
char *ac_strndup(const char *s, size_t n)
{
    size_t length = 0;
    while (length < n && s[length]) ++length;
    char *p = ac_malloc(length + 1);
    if (p) { memcpy(p, s, length); p[length] = 0; }
    return p;
}
