/* Aster | A S T E R | 2026-11-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "resource_internal.h"
#include "prof_internal.h"
#include "miniz.h"
#include <stdlib.h>

struct AsterApp {
    Aster *owner;
    char *root;
    void *file;
    uint64_t file_size;
    mz_zip_archive zip;
    bool archive;
    AsterStatus io_error;
};
struct AsterResource {
    AsterResource *next;
    Aster *owner;
    void *file;
    uint64_t size, offset, data_offset;
    mz_zip_reader_extract_iter_state *iterator;
    bool stored;
    AsterStatus error;
};

const char *aster_mounted_path(Aster *a) { return a->app ? a->app->root : NULL; }

bool resource_mounted_archive(const Aster *a) { return a->app && a->app->archive; }

#if ASTER_INSPECTOR_ENABLE
AsterStatus resource_list_archive(const Aster *a, AsterArchiveEntryVisitor visitor, void *ctx)
{
    if (!a || !a->app || !a->app->archive || !visitor) return ASTER_INVALID;
    mz_zip_archive *zip = &a->app->zip;
    mz_uint count = mz_zip_reader_get_num_files(zip);
    if (count > 1024u) count = 1024u;
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(zip, i, &st)) continue;
        bool is_dir = mz_zip_reader_is_file_a_directory(zip, i) != 0;
        visitor(ctx, st.m_filename, (uint64_t)st.m_uncomp_size, is_dir);
    }
    return ASTER_OK;
}
#endif

static AsterStatus read_exact(Aster *a, void *file, uint64_t offset,
                              void *buffer, size_t count)
{
    unsigned char *p = buffer;
    while (count) {
        size_t got = 0;
        AsterStatus s = a->config.platform.file_read_at(a->config.platform.context,
                                                       file, offset, p, count, &got);
        if (got > count || (s != ASTER_OK && s != ASTER_EOF)) return ASTER_IO;
        if (!got) return ASTER_IO;
        p += got;
        count -= got;
        if (offset > UINT64_MAX - got) return ASTER_LIMIT;
        offset += got;
    }
    return ASTER_OK;
}
static void *zip_alloc(void *context, size_t count, size_t size)
{
    if (size && count > SIZE_MAX / size) return NULL;
    return aster_allocate(context, count * size);
}
static void *zip_realloc(void *context, void *memory, size_t count, size_t size)
{
    if (size && count > SIZE_MAX / size) return NULL;
    return aster_reallocate(context, memory, count * size);
}
static void zip_free(void *context, void *memory) { aster_free(context, memory); }
static size_t zip_read(void *context, mz_uint64 offset, void *buffer, size_t size)
{
    AsterApp *app = context;
    if (offset > app->file_size || size > app->file_size - offset) return 0;
    app->io_error = read_exact(app->owner, app->file, offset, buffer, size);
    return app->io_error == ASTER_OK ? size : 0;
}
static AsterStatus zip_error(AsterApp *app)
{
    if (app->io_error != ASTER_OK) return app->io_error;
    return mz_zip_get_last_error(&app->zip) == MZ_ZIP_ALLOC_FAILED ? ASTER_NOMEM : ASTER_CORRUPT;
}
static bool is_archive(const char *path)
{
    size_t n = strlen(path);
    return (n >= 5 && strcmp(path + n - 5, ".astp") == 0) ||
           (n >= 4 && strcmp(path + n - 4, ".zip") == 0);
}
/* Resource names are relative to the mounted application. The device/file API
 * will separately apply host policy for access outside the application root. */
static AsterStatus normalize(Aster *a, const char *path, char **out)
{
    *out = NULL;
    if (!path || !*path || path[0] == '/' || strchr(path, '\\')) return ASTER_INVALID;
    if (strstr(path, "://")) return ASTER_UNSUPPORTED;
    size_t length = strlen(path), used = 0;
    char *s = aster_allocate(a, length + 1);
    if (!s) return ASTER_NOMEM;
    for (size_t i = 0; i < length;) {
        while (i < length && path[i] == '/') i++;
        size_t first = i;
        while (i < length && path[i] != '/') i++;
        size_t n = i - first;
        if (!n || (n == 1 && path[first] == '.')) continue;
        if (n == 2 && path[first] == '.' && path[first + 1] == '.') {
            if (!used) { aster_free(a, s); return ASTER_DENIED; }
            while (used && s[used - 1] != '/') used--;
            if (used) used--;
            continue;
        }
        if (used) s[used++] = '/';
        memcpy(s + used, path + first, n);
        used += n;
    }
    s[used] = 0;
    if (!used) { aster_free(a, s); return ASTER_INVALID; }
    *out = s;
    return ASTER_OK;
}

AsterStatus aster_mount(Aster *a, const char *path)
{
    if (!a || !path || !*path) return ASTER_INVALID;
    if (a->closed) return ASTER_CLOSED;
    if (a->app) return ASTER_BUSY;
    if (!a->config.policy.local_files) return ASTER_DENIED;
    if (strstr(path, "://")) return ASTER_UNSUPPORTED;
    AsterApp *app = aster_allocate(a, sizeof(*app));
    if (!app) return ASTER_NOMEM;
    memset(app, 0, sizeof(*app));
    app->owner = a;
    app->root = aster_allocate(a, strlen(path) + 1);
    if (!app->root) { aster_free(a, app); return ASTER_NOMEM; }
    strcpy(app->root, path);
    app->archive = is_archive(path);
    a->app = app;
    AsterStatus s = ASTER_OK;
    if (app->archive) {
        s = a->config.platform.file_open(a->config.platform.context, path,
                                         &app->file, &app->file_size);
        if (s == ASTER_OK) {
            app->zip.m_pAlloc = zip_alloc;
            app->zip.m_pRealloc = zip_realloc;
            app->zip.m_pFree = zip_free;
            app->zip.m_pAlloc_opaque = a;
            app->zip.m_pRead = zip_read;
            app->zip.m_pIO_opaque = app;
            if (!mz_zip_reader_init(&app->zip, app->file_size, 0)) s = zip_error(app);
        }
    }
    if (s == ASTER_OK) {
        AsterResource *entry = NULL;
        s = aster_resource_open(a, "index.html", &entry);
        aster_resource_close(entry);
    }
    if (s != ASTER_OK) aster_app_shutdown(a);
    return s;
}

static unsigned le16(const unsigned char *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }
static AsterStatus open_stored(AsterResource *r, const mz_zip_archive_file_stat *stat)
{
    AsterApp *app = r->owner->app;
    unsigned char header[30];
    if (stat->m_comp_size != stat->m_uncomp_size ||
        stat->m_local_header_ofs > app->file_size ||
        sizeof(header) > app->file_size - stat->m_local_header_ofs) return ASTER_CORRUPT;
    AsterStatus s = read_exact(r->owner, app->file, stat->m_local_header_ofs, header, sizeof(header));
    if (s != ASTER_OK) return s;
    if (memcmp(header, "PK\003\004", 4) != 0) return ASTER_CORRUPT;
    uint64_t extra = 30u + le16(header + 26) + le16(header + 28);
    if (extra > app->file_size - stat->m_local_header_ofs) return ASTER_CORRUPT;
    r->data_offset = stat->m_local_header_ofs + extra;
    if (r->size > app->file_size - r->data_offset) return ASTER_CORRUPT;
    /* Verify once without materializing the resource. Subsequent font reads
     * can seek directly into STORE entries without repeated decompression. */
    unsigned char buffer[4096];
    mz_ulong crc = MZ_CRC32_INIT;
    for (uint64_t offset = 0; offset < r->size;) {
        size_t n = r->size - offset < sizeof(buffer) ? (size_t)(r->size - offset) : sizeof(buffer);
        s = read_exact(r->owner, app->file, r->data_offset + offset, buffer, n);
        if (s != ASTER_OK) return s;
        crc = mz_crc32(crc, buffer, n);
        offset += n;
    }
    if (crc != stat->m_crc32) return ASTER_CORRUPT;
    r->stored = true;
    return ASTER_OK;
}

AsterStatus aster_resource_open(Aster *a, const char *path, AsterResource **out)
{
    if (!out) return ASTER_INVALID;
    *out = NULL;
    if (!a) return ASTER_INVALID;
    if (a->closed) return ASTER_CLOSED;
    if (!a->app) return ASTER_INVALID;
    if (!a->config.policy.local_files) return ASTER_DENIED;
    char *name = NULL;
    AsterStatus s = normalize(a, path, &name);
    if (s != ASTER_OK) return s;
    AsterResource *r = aster_allocate(a, sizeof(*r));
    if (!r) { aster_free(a, name); return ASTER_NOMEM; }
    memset(r, 0, sizeof(*r));
    r->owner = a;
    AsterApp *app = a->app;
    if (app->archive) {
        mz_uint index;
        app->io_error = ASTER_OK;
        if (!mz_zip_reader_locate_file_v2(&app->zip, name, NULL, MZ_ZIP_FLAG_CASE_SENSITIVE, &index)) {
            s = ASTER_NOT_FOUND;
        } else {
            mz_zip_archive_file_stat stat;
            if (!mz_zip_reader_file_stat(&app->zip, index, &stat)) s = zip_error(app);
            else if (stat.m_is_directory || stat.m_is_encrypted ||
                     (stat.m_method != 0 && stat.m_method != 8)) s = ASTER_UNSUPPORTED;
            else {
                r->size = stat.m_uncomp_size;
                if (stat.m_method == 0) s = open_stored(r, &stat);
                else {
                    r->iterator = mz_zip_reader_extract_iter_new(&app->zip, index, 0);
                    if (!r->iterator) s = zip_error(app);
                }
            }
        }
    } else {
        size_t base = strlen(app->root), tail = strlen(name);
        char *full = aster_allocate(a, base + tail + 2);
        if (!full) s = ASTER_NOMEM;
        else {
            memcpy(full, app->root, base);
            full[base] = '/';
            memcpy(full + base + 1, name, tail + 1);
            s = a->config.platform.file_open(a->config.platform.context, full, &r->file, &r->size);
            aster_free(a, full);
        }
    }
    aster_free(a, name);
    if (s != ASTER_OK) { aster_free(a, r); return s; }
    r->next = a->resources;
    a->resources = r;
    *out = r;
    return ASTER_OK;
}

uint64_t aster_resource_size(const AsterResource *r) { return r ? r->size : 0; }
const void *aster_resource_map(const AsterResource *r)
{
    if (!r || !r->file || !r->owner || !r->owner->config.platform.file_map) return NULL;
    return r->owner->config.platform.file_map(r->owner->config.platform.context, r->file);
}
AsterStatus aster_resource_read(AsterResource *r, void *buffer, size_t capacity, size_t *read)
{
    if (!read) return ASTER_INVALID;
    *read = 0;
    if (!r || (!buffer && capacity)) return ASTER_INVALID;
    if (r->error != ASTER_OK) return r->error;
    if (!capacity) return ASTER_OK;
    size_t count = r->size - r->offset < capacity ? (size_t)(r->size - r->offset) : capacity;
    if (r->iterator) {
        *read = mz_zip_reader_extract_iter_read(r->iterator, buffer, count);
        r->offset += *read;
        if (*read != count) r->error = zip_error(r->owner->app);
        if (r->offset == r->size || r->error != ASTER_OK) {
            if (!mz_zip_reader_extract_iter_free(r->iterator) && r->error == ASTER_OK)
                r->error = zip_error(r->owner->app);
            r->iterator = NULL;
        }
    } else if (count) {
        void *file = r->file ? r->file : r->owner->app->file;
        r->error = read_exact(r->owner, file, r->data_offset + r->offset, buffer, count);
        if (r->error == ASTER_OK) { *read = count; r->offset += count; }
    }
    if (r->error != ASTER_OK) return r->error;
    return *read ? ASTER_OK : ASTER_EOF;
}
AsterStatus aster_resource_seek(AsterResource *r, uint64_t offset)
{
    if (!r || offset > r->size) return ASTER_INVALID;
    if (!r->file && !r->stored) return ASTER_UNSUPPORTED;
    /* Native/STORE reads have no decompressor state to reconstruct. An
     * explicit seek can retry transient I/O; integrity errors stay terminal. */
    if (r->error != ASTER_OK && r->error != ASTER_IO) return r->error;
    r->error = ASTER_OK;
    r->offset = offset;
    return ASTER_OK;
}
void aster_resource_close(AsterResource *r)
{
    if (!r) return;
    Aster *a = r->owner;
    AsterResource **p = &a->resources;
    while (*p && *p != r) p = &(*p)->next;
    if (*p) *p = r->next;
    if (r->iterator) mz_zip_reader_extract_iter_free(r->iterator);
    if (r->file) a->config.platform.file_close(a->config.platform.context, r->file);
    aster_free(a, r);
}
AsterStatus aster_resource_read_all(Aster *a, const char *path, size_t limit,
                                    unsigned char **data, size_t *size)
{
    if (!data || !size) return ASTER_INVALID;
    *data = NULL;
    *size = 0;
#if ASTER_INSPECTOR_ENABLE
    uint64_t prof_t0 = (a && ASTER_PROF_REC(a) && !ASTER_PROF_REC(a)->suppress_net) ? aster_now_ns(a) : 0u;
#endif
    AsterResource *r = NULL;
    AsterStatus s = aster_resource_open(a, path, &r);
    if (s != ASTER_OK) {
#if ASTER_INSPECTOR_ENABLE
        if (prof_t0 && path && ASTER_PROF_REC(a) && !ASTER_PROF_REC(a)->suppress_net) {
            size_t plen = strlen(path);
            bool cache_probe = (s == ASTER_NOT_FOUND) &&
                ((plen >= 4 && (memcmp(path + plen - 4, ".jsb", 4) == 0 || memcmp(path + plen - 4, ".pbt", 4) == 0)) ||
                 (plen >= 5 && (memcmp(path + plen - 5, ".cssb", 5) == 0 || memcmp(path + plen - 5, ".astc", 5) == 0)));
            if (!cache_probe) {
                AsterNetRecord nrec = {0};
                nrec.start_ns = prof_t0;
                nrec.end_ns = aster_now_ns(a);
                nrec.http_status = (s == ASTER_NOT_FOUND) ? 404u : 0u;
                nrec.status = s;
                nrec.remote = false;
                aster_prof_copy_str(nrec.method, sizeof(nrec.method), "GET");
                aster_prof_copy_str(nrec.kind, sizeof(nrec.kind), aster_prof_infer_kind(path, NULL));
                aster_prof_copy_str(nrec.url, sizeof(nrec.url), path);
                aster_prof_record_net_rec(ASTER_PROF_REC(a), &nrec);
            }
        }
#endif
        return s;
    }
    if (r->size > limit || r->size >= SIZE_MAX) s = ASTER_LIMIT;
    unsigned char *p = s == ASTER_OK ? aster_allocate(a, (size_t)r->size + 1) : NULL;
    if (s == ASTER_OK && !p) s = ASTER_NOMEM;
    if (s == ASTER_OK) {
        size_t got = 0;
        s = aster_resource_read(r, p, (size_t)r->size + 1, &got);
        if (s == ASTER_EOF && r->size == 0) s = ASTER_OK;
        if (s == ASTER_OK && got != r->size) s = ASTER_IO;
        if (s == ASTER_OK) { p[got] = 0; *data = p; *size = got; }
    }
    if (s != ASTER_OK) aster_free(a, p);
    aster_resource_close(r);
#if ASTER_INSPECTOR_ENABLE
    if (prof_t0 && path && ASTER_PROF_REC(a) && !ASTER_PROF_REC(a)->suppress_net) {
        AsterNetRecord nrec = {0};
        nrec.start_ns = prof_t0;
        nrec.end_ns = aster_now_ns(a);
        nrec.bytes = s == ASTER_OK ? *size : 0u;
        nrec.encoded_bytes = nrec.bytes;
        nrec.http_status = s == ASTER_OK ? 200u : 0u;
        nrec.status = s;
        nrec.remote = false;
        aster_prof_copy_str(nrec.method, sizeof(nrec.method), "GET");
        aster_prof_copy_str(nrec.kind, sizeof(nrec.kind), aster_prof_infer_kind(path, NULL));
        aster_prof_copy_str(nrec.url, sizeof(nrec.url), path);
        aster_prof_record_net_rec(ASTER_PROF_REC(a), &nrec);
    }
#endif
    return s;
}
void aster_resources_shutdown(Aster *a)
{
    while (a->resources) aster_resource_close(a->resources);
}
void aster_app_shutdown(Aster *a)
{
    AsterApp *app = a->app;
    if (!app) return;
    if (app->zip.m_pState) mz_zip_reader_end(&app->zip);
    if (app->file) a->config.platform.file_close(a->config.platform.context, app->file);
    aster_free(a, app->root);
    aster_free(a, app);
    a->app = NULL;
}

void aster_pbt_unmap(Aster *a, PbtMappedFile *f)
{
    if (!f) return;
    if (f->is_mmap) {
        if (a && a->config.platform.file_munmap)
            a->config.platform.file_munmap(a->config.platform.context,
                                           f->handle, f->base, f->size, f->fd);
    } else if (f->base && a) {
        aster_free(a, (void *)f->base);
    }
    *f = (PbtMappedFile){ .fd = -1, .base = NULL, .size = 0, .handle = NULL, .is_mmap = false };
}

static void aster_pbt_store_close(Aster *a)
{
    if (!a || !a->pbt_store) return;
    PbtMappedFile *mf = (PbtMappedFile *)a->pbt_store;
    aster_pbt_unmap(a, mf);
    aster_free(a, mf);
    a->pbt_store = NULL;
    a->pbt_close = NULL;
}

bool aster_pbt_map_local(Aster *a, const char *rel_path, PbtMappedFile *out)
{
    if (!out) return false;
    *out = (PbtMappedFile){ .fd = -1, .base = NULL, .size = 0, .handle = NULL, .is_mmap = false };
    if (!a || !a->app || a->app->archive || !a->app->root || !rel_path || !*rel_path)
        return false;
    if (!a->config.platform.file_mmap_ro) return false;
    while (*rel_path == '/') ++rel_path;
    if (!*rel_path || strstr(rel_path, "..")) return false;
    size_t rlen = strlen(a->app->root), plen = strlen(rel_path);
    char stack_buf[512];
    char *full = (rlen + plen + 2 <= sizeof(stack_buf))
        ? stack_buf
        : (char *)aster_allocate(a, rlen + plen + 2);
    if (!full) return false;
    memcpy(full, a->app->root, rlen);
    full[rlen] = '/';
    memcpy(full + rlen + 1, rel_path, plen + 1);
    const void *base = NULL;
    size_t size = 0;
    int fd = -1;
    void *handle = NULL;
    bool ok = a->config.platform.file_mmap_ro(a->config.platform.context,
                                              full, &base, &size, &fd, &handle);
    if (full != stack_buf) aster_free(a, full);
    if (!ok || !base || !size) return false;
    out->fd = fd;
    out->base = (const uint8_t *)base;
    out->size = size;
    out->handle = handle;
    out->is_mmap = true;
    return true;
}

const PbtMappedFile *aster_pbt_bundle(Aster *a)
{
    if (!a) return NULL;
    if (a->pbt_probed) return (const PbtMappedFile *)a->pbt_store;
    a->pbt_probed = true;
    if (!a->app) return NULL;

    PbtMappedFile mf = { .fd = -1, .base = NULL, .size = 0, .handle = NULL, .is_mmap = false };
    if (!a->app->archive && a->app->root) {
        if (aster_pbt_map_local(a, "app.pbt", &mf)) {
            if (!pbt_validate_bundle(mf.base, mf.size))
                aster_pbt_unmap(a, &mf);
        }
    } else if (a->app->archive) {
        AsterResource *r = NULL;
        if (aster_resource_open(a, "app.pbt", &r) == ASTER_OK) {
            if (r->size > 0 && r->size <= (uint64_t)(16u * 1024u * 1024u)) {
                uint8_t *buf = (uint8_t *)aster_allocate(a, (size_t)r->size);
                if (buf) {
                    size_t got = 0;
                    if (aster_resource_read(r, buf, (size_t)r->size, &got) == ASTER_OK &&
                        got == (size_t)r->size && pbt_validate_bundle(buf, got)) {
                        mf.base = buf;
                        mf.size = got;
                    } else {
                        aster_free(a, buf);
                    }
                }
            }
            aster_resource_close(r);
        }
    }
    if (!mf.base) return NULL;

    PbtMappedFile *slot = (PbtMappedFile *)aster_allocate(a, sizeof(*slot));
    if (!slot) {
        aster_pbt_unmap(a, &mf);
        return NULL;
    }
    *slot = mf;
    a->pbt_store = slot;
    a->pbt_close = aster_pbt_store_close;
    return slot;
}
