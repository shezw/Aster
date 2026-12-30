/* Aster | A S T E R | Remote Inspector C11 unit test | 2026-12-12
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "inspector_internal.h"
#include "aster/document.h"
#include "aster/script.h"
#include "aster/view.h"
#include "meditation.h"
#include "posix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); abort(); } } while (0)

typedef struct {
    char *last;
    size_t last_len;
    unsigned count;
    unsigned event_count;
} MockSink;

static AsterStatus mock_send(void *ctx, uint32_t client_id, const char *json, size_t len)
{
    (void)client_id;
    MockSink *s = ctx;
    ++s->count;
    if (strstr(json, "\"method\":\"Profiler.frame\"") != NULL) ++s->event_count;
    free(s->last);
    s->last = malloc(len + 1u);
    CHECK(s->last != NULL);
    memcpy(s->last, json, len);
    s->last[len] = '\0';
    s->last_len = len;
    return ASTER_OK;
}

static void send_rpc(AsterInspector *ins, const char *req)
{
    AsterStatus st = aster_inspector_on_message(ins, 1u, req, strlen(req));
    CHECK(st == ASTER_OK);
}

static void test_json_codec(void)
{
    /* Valid nested JSON + escape sequences + surrogate pair */
    const char *good = "{\"id\":42,\"method\":\"Test\",\"params\":{\"s\":\"a\\nb\\u0041\\uD83D\\uDE00\",\"arr\":[1,-2.5,true,false,null]}}";
    InsJsonDoc doc;
    CHECK(ins_jp_parse(good, strlen(good), &doc));
    int64_t id = 0;
    CHECK(ins_jp_i64(ins_jp_get(doc.root, "id"), &id) && id == 42);
    const InsJsonVal *params = ins_jp_get(doc.root, "params");
    const char *sv = NULL; size_t sl = 0;
    CHECK(ins_jp_str(ins_jp_get(params, "s"), &sv, &sl));
    CHECK(sl == 8 && memcmp(sv, "a\nbA\xF0\x9F\x98\x80", 8) == 0);
    ins_jp_free(&doc);

    /* Reject excessive nesting depth (> INS_JSON_MAX_DEPTH) */
    char deep[128];
    memset(deep, '[', 32);
    memset(deep + 32, ']', 32);
    deep[64] = '\0';
    CHECK(!ins_jp_parse(deep, 64, &doc));

    /* Reject trailing garbage and truncated JSON */
    CHECK(!ins_jp_parse("{\"a\":1} trailing", 16, &doc));
    CHECK(!ins_jp_parse("{\"a\":", 5, &doc));
}

int main(int argc, char **argv)
{
    CHECK(argc >= 2);
    const char *fixture_app = argv[1];
    test_json_codec();

    AsterConfig cfg;
    aster_config_init(&cfg);
    cfg.platform = aster_posix_platform();
    cfg.memory_limit = ASTER_DEFAULT_MEMORY_LIMIT;
    cfg.policy.local_files = true;
    Aster *a = NULL;
    CHECK(aster_create(&cfg, &a) == ASTER_OK);
    size_t base_bytes = aster_memory_stats(a).live_bytes;
    CHECK(aster_mount(a, fixture_app) == ASTER_OK);

    AsterDocument *doc = NULL;
    CHECK(aster_document_create(a, &doc) == ASTER_OK);
    const char *html =
        "<!doctype html><html><head><title>UnitTest</title>"
        "<link rel='stylesheet' href='theme.css'>"
        "<style>body{margin:0;background:#102030}"
        "#box{width:64px;height:32px;background:#e04020;--aster-layer:force}</style>"
        "</head><body><div id='box' class='hero'>Hi</div></body></html>";
    AsterHTMLParser *parser = NULL;
    CHECK(aster_html_parser_create(doc, NULL, NULL, &parser) == ASTER_OK);
    CHECK(aster_html_parser_feed(parser, html, strlen(html), true) == ASTER_OK);
    CHECK(aster_html_parser_destroy(parser) == ASTER_OK);

    AsterViewConfig vc;
    aster_view_config_init(&vc);
    vc.backend = aster_backend_compiled(ASTER_ROMAN) ? ASTER_ROMAN : (aster_backend_compiled(ASTER_CAIRO) ? ASTER_CAIRO : ASTER_THORVG);
    vc.width = 128;
    vc.height = 96;
    const AsterViewFont fonts[] = {
        { .path = "NotoSans-Regular.ttf", .family = "Test" }
    };
    vc.fonts = fonts;
    vc.font_count = 1;
    AsterView *view = NULL;
    CHECK(aster_view_create(doc, &vc, &view) == ASTER_OK);

    AsterDrawTarget target = {0};
    CHECK(aster_meditation_resize(&target, 128, 96) == ASTER_OK);

    MockSink sink = {0};
    AsterInspectorConfig icfg = {
        .view = view,
        .script = NULL,
        .target = &target,
        .video_driver = "meditation",
        .transport = { .context = &sink, .send_message = mock_send },
        .start_paused = true,
        .max_message_bytes = 65536
    };
    AsterInspector *ins = NULL;
    CHECK(aster_inspector_create(&icfg, &ins) == ASTER_OK);
    aster_inspector_client_connected(ins, 1u);
    CHECK(aster_inspector_paused(ins));

    /* 1. Handshake & Resume */
    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"Inspector.hello\"}");
    CHECK(strstr(sink.last, "\"protocolVersion\":\"1.0\"") != NULL);
    CHECK(strstr(sink.last, "\"videoDriver\":\"meditation\"") != NULL);

    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"Runtime.resume\"}");
    CHECK(!aster_inspector_paused(ins));

    /* 2. Enable Profiler + subscribe to Profiler.frame, then render a frame */
    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"Profiler.enable\"}");
    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"Inspector.subscribe\",\"params\":{\"events\":[\"Profiler.frame\"]}}");

    AsterPixelRect region = {0};
    CHECK(aster_view_render_changes(view, target, true, &region) == ASTER_OK);
    aster_view_presented(view);
    aster_inspector_on_frame(ins);
    CHECK(sink.event_count >= 1u);

    /* 3. Query Profiler frames */
    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"Profiler.getFrames\",\"params\":{\"limit\":8}}");
    CHECK(strstr(sink.last, "\"capturedFrames\":1") != NULL);
    CHECK(strstr(sink.last, "\"stagesMs\"") != NULL);

    /* 4. Query DOM, CSS, and live-edit inline style */
    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"DOM.querySelector\",\"params\":{\"selector\":\"#box\"}}");
    InsJsonDoc qdoc;
    CHECK(ins_jp_parse(sink.last, sink.last_len, &qdoc));
    int64_t box_id = 0;
    CHECK(ins_jp_i64(ins_jp_get(ins_jp_get(qdoc.root, "result"), "nodeId"), &box_id) && box_id > 0);
    ins_jp_free(&qdoc);

    char req[256];
    snprintf(req, sizeof(req),
             "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"CSS.getComputedStyle\",\"params\":{\"nodeId\":%lld,\"properties\":[\"width\",\"background-color\"]}}",
             (long long)box_id);
    send_rpc(ins, req);
    CHECK(strstr(sink.last, "\"width\":\"64px\"") != NULL);
    CHECK(strstr(sink.last, "\"layer\":\"force\"") != NULL);

    snprintf(req, sizeof(req),
             "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"CSS.setInlineStyle\",\"params\":{\"nodeId\":%lld,\"property\":\"width\",\"value\":\"96px\"}}",
             (long long)box_id);
    send_rpc(ins, req);
    CHECK(strstr(sink.last, "\"applied\":true") != NULL);

    /* 5. Layers, Memory, Page.capture, AI snapshot */
    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"Layers.getTree\"}");
    CHECK(strstr(sink.last, "\"telemetry\"") != NULL);

    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"Memory.getBudget\"}");
    CHECK(strstr(sink.last, "\"limitBytes\":8388608") != NULL);
    CHECK(strstr(sink.last, "\"inspectorOverheadBytes\"") != NULL);

    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"Page.capture\"}");
    CHECK(strstr(sink.last, "\"format\":\"png\"") != NULL);
    CHECK(strstr(sink.last, "\"width\":128") != NULL);

    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":12,\"method\":\"Inspector.aiSnapshot\"}");
    CHECK(strstr(sink.last, "\"session\"") != NULL && strstr(sink.last, "\"profiler\"") != NULL);

    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":13,\"method\":\"Application.getOverview\"}");
    CHECK(strstr(sink.last, "\"page\"") != NULL && strstr(sink.last, "\"storage\"") != NULL && strstr(sink.last, "\"background\"") != NULL);

    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":14,\"method\":\"Application.getCookies\"}");
    CHECK(strstr(sink.last, "\"cookies\"") != NULL);

    /* 6. File-level Overlay VFS & HotReload JSON-RPC domain */
    CHECK(strstr(sink.last, "cookies") != NULL);
    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":15,\"method\":\"Inspector.hello\"}");
    CHECK(strstr(sink.last, "\"HotReload\"") != NULL);

    /* Host-heap budget isolation + refcounted open handle safety */
    {
        size_t before_live = aster_memory_stats(a).live_bytes;
        unsigned char big_buf[4096];
        memset(big_buf, 0x5A, sizeof(big_buf));
        CHECK(aster_overlay_put(a, "assets/blob.bin", big_buf, sizeof(big_buf)) == ASTER_OK);
        CHECK(aster_memory_stats(a).live_bytes == before_live);
        CHECK(aster_overlay_put(a, "../escape.txt", "x", 1u) == ASTER_DENIED);
        CHECK(aster_overlay_put(a, "/abs.txt", "x", 1u) == ASTER_INVALID);

        AsterResource *res = NULL;
        CHECK(aster_resource_open(a, "assets/blob.bin", &res) == ASTER_OK);
        CHECK(aster_resource_size(res) == sizeof(big_buf));
        /* Replace & clear while handle is open: refcount keeps buffer valid */
        CHECK(aster_overlay_put(a, "assets/blob.bin", "new", 3u) == ASTER_OK);
        aster_overlay_clear(a);
        CHECK(aster_overlay_count(a) == 0u);
        unsigned char rd[16] = {0};
        size_t got = 0u;
        CHECK(aster_resource_seek(res, 100u) == ASTER_OK);
        CHECK(aster_resource_read(res, rd, sizeof(rd), &got) == ASTER_OK && got == 16u && rd[0] == 0x5A);
        aster_resource_close(res);
    }

    /* Zero-refresh CSS hot-swap + live computed-style update + revert */
    send_rpc(ins,
             "{\"jsonrpc\":\"2.0\",\"id\":16,\"method\":\"HotReload.putFile\","
             "\"params\":{\"path\":\"theme.css\",\"text\":\"#box{width:140px !important}\",\"apply\":\"auto\"}}");
    CHECK(strstr(sink.last, "\"action\":\"css-hot-swap\"") != NULL);
    CHECK(strstr(sink.last, "\"reloaded\":false") != NULL);
    CHECK(strstr(sink.last, "\"matchedSheets\":1") != NULL);

    snprintf(req, sizeof(req),
             "{\"jsonrpc\":\"2.0\",\"id\":17,\"method\":\"CSS.getComputedStyle\",\"params\":{\"nodeId\":%lld,\"properties\":[\"width\"]}}",
             (long long)box_id);
    send_rpc(ins, req);
    CHECK(strstr(sink.last, "\"width\":\"140px\"") != NULL);

    /* Fail-closed SHA-256 verification */
    send_rpc(ins,
             "{\"jsonrpc\":\"2.0\",\"id\":18,\"method\":\"HotReload.putFile\","
             "\"params\":{\"path\":\"bad.txt\",\"text\":\"abc\","
             "\"sha256\":\"0000000000000000000000000000000000000000000000000000000000000000\",\"apply\":\"none\"}}");
    CHECK(strstr(sink.last, "-32005") != NULL);

    /* Chunked binary upload (base64 "Hello " + "Aster!") + valid SHA-256 */
    send_rpc(ins,
             "{\"jsonrpc\":\"2.0\",\"id\":19,\"method\":\"HotReload.beginFile\","
             "\"params\":{\"path\":\"chunks/msg.txt\",\"totalBytes\":12,"
             "\"sha256\":\"44c0655c9af963cc2e5dda36d92fea15ea31d546500b57d340a44a2ee4f28a8d\"}}");
    InsJsonDoc udoc;
    CHECK(ins_jp_parse(sink.last, sink.last_len, &udoc));
    int64_t upload_id = 0;
    CHECK(ins_jp_i64(ins_jp_get(ins_jp_get(udoc.root, "result"), "uploadId"), &upload_id) && upload_id > 0);
    ins_jp_free(&udoc);

    snprintf(req, sizeof(req),
             "{\"jsonrpc\":\"2.0\",\"id\":20,\"method\":\"HotReload.writeChunk\",\"params\":{\"uploadId\":%lld,\"dataBase64\":\"SGVsbG8g\"}}",
             (long long)upload_id);
    send_rpc(ins, req);
    CHECK(strstr(sink.last, "\"receivedBytes\":6") != NULL);

    snprintf(req, sizeof(req),
             "{\"jsonrpc\":\"2.0\",\"id\":21,\"method\":\"HotReload.writeChunk\",\"params\":{\"uploadId\":%lld,\"text\":\"Aster!\"}}",
             (long long)upload_id);
    send_rpc(ins, req);
    CHECK(strstr(sink.last, "\"receivedBytes\":12") != NULL);

    snprintf(req, sizeof(req),
             "{\"jsonrpc\":\"2.0\",\"id\":22,\"method\":\"HotReload.commitFile\",\"params\":{\"uploadId\":%lld,\"apply\":\"none\"}}",
             (long long)upload_id);
    send_rpc(ins, req);
    CHECK(strstr(sink.last, "\"size\":12") != NULL);

    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":23,\"method\":\"Resources.readFile\",\"params\":{\"path\":\"chunks/msg.txt\"}}");
    CHECK(strstr(sink.last, "\"text\":\"Hello Aster!\"") != NULL);

    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":24,\"method\":\"Resources.listFiles\"}");
    CHECK(strstr(sink.last, "\"path\":\"chunks/msg.txt\"") != NULL);
    CHECK(strstr(sink.last, "\"overlaid\":true") != NULL);

    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":25,\"method\":\"HotReload.list\"}");
    CHECK(strstr(sink.last, "\"count\":2") != NULL);

    /* Revert CSS live without reload */
    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":26,\"method\":\"HotReload.deleteFile\",\"params\":{\"path\":\"theme.css\",\"apply\":\"auto\"}}");
    CHECK(strstr(sink.last, "\"action\":\"css-reverted\"") != NULL);
    snprintf(req, sizeof(req),
             "{\"jsonrpc\":\"2.0\",\"id\":27,\"method\":\"CSS.getComputedStyle\",\"params\":{\"nodeId\":%lld,\"properties\":[\"width\"]}}",
             (long long)box_id);
    send_rpc(ins, req);
    CHECK(strstr(sink.last, "\"width\":\"96px\"") != NULL);

    /* Tombstone hides underlying file */
    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":28,\"method\":\"HotReload.deleteFile\",\"params\":{\"path\":\"index.html\",\"tombstone\":true,\"apply\":\"none\"}}");
    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":29,\"method\":\"Resources.readFile\",\"params\":{\"path\":\"index.html\"}}");
    CHECK(strstr(sink.last, "-32004") != NULL);

    /* Clear restores everything */
    send_rpc(ins, "{\"jsonrpc\":\"2.0\",\"id\":30,\"method\":\"HotReload.clear\",\"params\":{\"apply\":\"none\"}}");
    CHECK(aster_overlay_count(a) == 0u);

    /* 7. Malformed JSON & oversized message safety */
    send_rpc(ins, "{not valid json");
    CHECK(strstr(sink.last, "-32700") != NULL);

    /* Verify clean shutdown leaves zero instance leaks */
    aster_inspector_destroy(ins);
    free(sink.last);
    aster_view_destroy(view);
    aster_document_destroy(doc);
    aster_close(a);
    AsterMemoryStats closed = aster_memory_stats(a);
    CHECK(closed.live_bytes == base_bytes && closed.live_blocks == 1u);
    aster_destroy(a);
    aster_meditation_close(&target);
    puts("PASS: aster_inspector_unit_test");
    return 0;
}
