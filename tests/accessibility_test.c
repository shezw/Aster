/* Aster | A S T E R | Accessibility semantic tree automated tests | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "aster/accessibility.h"
#include "aster/script.h"
#include "document_style.h"
#include "dom_internal.h"
#include "test_memory.h"

#ifndef ASTER_TEST_STACK_LIMIT
#define ASTER_TEST_STACK_LIMIT (1024u * 1024u)
#endif

static void js_log(void *ctx, bool error, const char *msg, size_t len)
{
    if (error) {
        ++*(size_t *)ctx;
        fprintf(stderr, "JS error: %.*s\n", (int)len, msg);
    }
}

static void parse_html(AsterDocument *doc, const char *html)
{
    AsterHTMLParser *parser = NULL;
    OK(aster_html_parser_create(doc, NULL, NULL, &parser));
    OK(aster_html_parser_feed(parser, html, strlen(html), true));
    OK(aster_html_parser_destroy(parser));
}

static void eval_js(AsterScript *script, const char *code)
{
    OK(aster_script_evaluate(script, code, strlen(code), "a11y-test.js", false));
}

static bool sv_eq(AsterStringView v, const char *lit)
{
    size_t len = strlen(lit);
    return v.length == len && (!len || !memcmp(v.data, lit, len));
}

static bool sv_contains(AsterStringView v, const char *sub)
{
    size_t slen = strlen(sub);
    if (!slen) return true;
    if (v.length < slen) return false;
    for (size_t i = 0; i + slen <= v.length; ++i)
        if (!memcmp(v.data + i, sub, slen)) return true;
    return false;
}

static bool valid_utf8(AsterStringView v)
{
    size_t i = 0;
    while (i < v.length) {
        unsigned char c = (unsigned char)v.data[i];
        if (c < 0x80u) { ++i; continue; }
        size_t need = 0;
        if ((c & 0xE0u) == 0xC0u) need = 2u;
        else if ((c & 0xF0u) == 0xE0u) need = 3u;
        else if ((c & 0xF8u) == 0xF0u) need = 4u;
        else return false;
        if (i + need > v.length) return false;
        for (size_t k = 1u; k < need; ++k)
            if (((unsigned char)v.data[i + k] & 0xC0u) != 0x80u) return false;
        i += need;
    }
    return true;
}

/* Verify structural, preorder reading-order, string-termination, and UTF-8 invariants. */
static void verify_tree_invariants(const AsterA11yTree *tree)
{
    size_t count = aster_a11y_tree_node_count(tree);
    CHECK(count >= 1u);
    const AsterA11yNode *root = aster_a11y_tree_node(tree, 0);
    CHECK(root && root->role == ASTER_A11Y_ROLE_ROOT_WEB_AREA);
    CHECK(root->index == 0u && root->parent == ASTER_A11Y_NO_NODE && root->depth == 0u);
    CHECK(aster_a11y_tree_node(tree, (uint32_t)count) == NULL);

    for (uint32_t i = 0; i < (uint32_t)count; ++i) {
        const AsterA11yNode *n = aster_a11y_tree_node(tree, i);
        CHECK(n && n->index == i);
        CHECK(n->name.data && n->name.data[n->name.length] == '\0');
        CHECK(n->description.data && n->description.data[n->description.length] == '\0');
        CHECK(n->value.data && n->value.data[n->value.length] == '\0');
        CHECK(n->tag.data && n->tag.data[n->tag.length] == '\0');
        CHECK(n->role_description.data && n->role_description.data[n->role_description.length] == '\0');
        CHECK(valid_utf8(n->name));
        CHECK(valid_utf8(n->description));
        CHECK(valid_utf8(n->value));
        if (i > 0u) {
            CHECK(n->parent < i);
            const AsterA11yNode *p = aster_a11y_tree_node(tree, n->parent);
            CHECK(p && n->depth == p->depth + 1u);
        }
        uint32_t seen_children = 0;
        uint32_t prev = ASTER_A11Y_NO_NODE;
        for (uint32_t c = n->first_child; c != ASTER_A11Y_NO_NODE;) {
            CHECK(c > i && c < (uint32_t)count);
            if (prev != ASTER_A11Y_NO_NODE) CHECK(c > prev);
            const AsterA11yNode *cn = aster_a11y_tree_node(tree, c);
            CHECK(cn && cn->parent == i);
            prev = c;
            c = cn->next_sibling;
            ++seen_children;
        }
        CHECK(seen_children == n->child_count);
    }
}

static const AsterA11yNode *find_node(const AsterA11yTree *tree, AsterA11yRole role, const char *name)
{
    size_t count = aster_a11y_tree_node_count(tree);
    for (uint32_t i = 0; i < (uint32_t)count; ++i) {
        const AsterA11yNode *n = aster_a11y_tree_node(tree, i);
        if (n->role == role && (!name || sv_eq(n->name, name))) return n;
    }
    return NULL;
}

static uint32_t count_nodes_with_text(const AsterA11yTree *tree, const char *text)
{
    uint32_t hits = 0;
    size_t count = aster_a11y_tree_node_count(tree);
    for (uint32_t i = 0; i < (uint32_t)count; ++i) {
        const AsterA11yNode *n = aster_a11y_tree_node(tree, i);
        if (sv_contains(n->name, text) || sv_contains(n->description, text) || sv_contains(n->value, text))
            ++hits;
    }
    return hits;
}

/* 1. Representative page: landmarks, headings, links, images, text, tables, lists, Chinese. */
static void test_representative_page(void)
{
    TestMemory mem = { 0 };
    Aster *a = test_instance(&mem);
    AsterDocument *doc = NULL;
    OK(aster_document_create(a, &doc));

    const char html[] =
        "<!doctype html><html><head><title>  Aster 控制台  </title></head><body>"
        "<div class='shell'><div class='inner'>"
        "<header>"
        "  <h1>系统总览</h1>"
        "  <nav aria-label='主导航'>"
        "    <a href='/home' aria-current='page'>首页</a>"
        "    <a>占位非链接</a>"
        "    <a href='/docs'><span>文档中心</span></a>"
        "  </nav>"
        "</header>"
        "<main>"
        "  <section aria-labelledby='sec-h'>"
        "    <h2 id='sec-h'>设备状态</h2>"
        "    <p>当前在线 <span>3</span> 台设备，你好<span>世界</span></p>"
        "    <img src='logo.png' alt='设备图标' title='设备图标'>"
        "    <img src='spacer.png' alt=''>"
        "    <svg width='16' height='16'><title>信号强度</title><rect width='16' height='16'/></svg>"
        "    <ul><li>温度正常</li><li>网络已连接</li></ul>"
        "  </section>"
        "  <section><p>无名分区仅透明透传</p></section>"
        "  <article>"
        "    <header><h3>文章小标题</h3></header>"
        "    <p>点击 <a href='#detail'>查看详情</a> 继续</p>"
        "    <footer><p>作者注脚</p></footer>"
        "  </article>"
        "  <table>"
        "    <caption>传感器读数</caption>"
        "    <thead><tr><th>指标</th><th>数值</th></tr></thead>"
        "    <tbody><tr><th>温度</th><td>24.5℃</td></tr></tbody>"
        "  </table>"
        "  <details><summary>高级选项</summary><p>折叠内容不可见</p></details>"
        "</div></div>"
        "<footer><p>版权所有</p></footer>"
        "</body></html>";
    parse_html(doc, html);

    AsterA11yTree *tree = NULL;
    AsterA11yStats stats = { 0 };
    OK(aster_a11y_export(doc, NULL, &tree, &stats));
    CHECK(tree && stats.status == ASTER_OK && !stats.truncated);
    verify_tree_invariants(tree);

    const AsterA11yNode *root = aster_a11y_tree_node(tree, 0);
    CHECK(sv_eq(root->name, "Aster 控制台"));
    CHECK(root->name_source == ASTER_A11Y_NAME_HOST_LABEL);

    const AsterA11yNode *banner = find_node(tree, ASTER_A11Y_ROLE_BANNER, NULL);
    const AsterA11yNode *nav = find_node(tree, ASTER_A11Y_ROLE_NAVIGATION, "主导航");
    const AsterA11yNode *h1 = find_node(tree, ASTER_A11Y_ROLE_HEADING, "系统总览");
    const AsterA11yNode *home = find_node(tree, ASTER_A11Y_ROLE_LINK, "首页");
    const AsterA11yNode *docs = find_node(tree, ASTER_A11Y_ROLE_LINK, "文档中心");
    const AsterA11yNode *main_el = find_node(tree, ASTER_A11Y_ROLE_MAIN, NULL);
    const AsterA11yNode *region = find_node(tree, ASTER_A11Y_ROLE_REGION, "设备状态");
    const AsterA11yNode *h2 = find_node(tree, ASTER_A11Y_ROLE_HEADING, "设备状态");
    const AsterA11yNode *img = find_node(tree, ASTER_A11Y_ROLE_IMAGE, "设备图标");
    const AsterA11yNode *svg_img = find_node(tree, ASTER_A11Y_ROLE_IMAGE, "信号强度");
    const AsterA11yNode *cinfo = find_node(tree, ASTER_A11Y_ROLE_CONTENT_INFO, NULL);

    CHECK(banner && nav && h1 && home && docs && main_el && region && h2 && img && svg_img && cinfo);
    CHECK(h1->heading_level == 1u && h1->child_count == 0u);
    CHECK(h2->heading_level == 2u && h2->child_count == 0u);
    CHECK(home->parent == nav->index && home->current == ASTER_A11Y_CURRENT_PAGE);
    CHECK(docs->child_count == 0u); /* No duplicate staticText under leaf link. */
    CHECK(find_node(tree, ASTER_A11Y_ROLE_LINK, "占位非链接") == NULL); /* <a> without href is not a link. */
    CHECK(find_node(tree, ASTER_A11Y_ROLE_STATIC_TEXT, "占位非链接") != NULL);

    /* Reading order checks. */
    CHECK(banner->index < h1->index && h1->index < nav->index && nav->index < home->index);
    CHECK(home->index < docs->index && docs->index < main_el->index && main_el->index < cinfo->index);

    /* Coalesced inline text with Chinese spacing preserved. */
    CHECK(find_node(tree, ASTER_A11Y_ROLE_STATIC_TEXT, "当前在线 3 台设备，你好世界") != NULL);

    /* Decorative img alt="" omitted; title identical to alt deduplicated from description. */
    CHECK(img->name_source == ASTER_A11Y_NAME_ALT && img->description.length == 0u);
    CHECK(count_nodes_with_text(tree, "spacer") == 0u);

    /* Unnamed <section> does not become a region; article's header/footer are NOT banner/contentinfo. */
    uint32_t regions = 0, banners = 0, cinfos = 0;
    for (uint32_t i = 0; i < (uint32_t)aster_a11y_tree_node_count(tree); ++i) {
        AsterA11yRole r = aster_a11y_tree_node(tree, i)->role;
        if (r == ASTER_A11Y_ROLE_REGION) ++regions;
        if (r == ASTER_A11Y_ROLE_BANNER) ++banners;
        if (r == ASTER_A11Y_ROLE_CONTENT_INFO) ++cinfos;
    }
    CHECK(regions == 1u && banners == 1u && cinfos == 1u);

    /* Table headers and cells without duplicate staticText children. */
    const AsterA11yNode *tbl = find_node(tree, ASTER_A11Y_ROLE_TABLE, "传感器读数");
    const AsterA11yNode *col_h = find_node(tree, ASTER_A11Y_ROLE_COLUMN_HEADER, "指标");
    const AsterA11yNode *row_h = find_node(tree, ASTER_A11Y_ROLE_ROW_HEADER, "温度");
    const AsterA11yNode *cell = find_node(tree, ASTER_A11Y_ROLE_CELL, "24.5℃");
    CHECK(tbl && col_h && row_h && cell);
    CHECK(col_h->child_count == 0u && row_h->child_count == 0u && cell->child_count == 0u);

    /* Closed <details>: summary is button with expanded=false, body is hidden. */
    const AsterA11yNode *summary_btn = find_node(tree, ASTER_A11Y_ROLE_BUTTON, "高级选项");
    CHECK(summary_btn && summary_btn->expanded == ASTER_A11Y_TRISTATE_FALSE);
    CHECK(count_nodes_with_text(tree, "折叠内容不可见") == 0u);

    /* Mixed paragraph with inline link preserves reading order: "点击", link "查看详情", "继续". */
    const AsterA11yNode *t1 = find_node(tree, ASTER_A11Y_ROLE_STATIC_TEXT, "点击");
    const AsterA11yNode *lnk = find_node(tree, ASTER_A11Y_ROLE_LINK, "查看详情");
    const AsterA11yNode *t2 = find_node(tree, ASTER_A11Y_ROLE_STATIC_TEXT, "继续");
    CHECK(t1 && lnk && t2 && t1->index < lnk->index && lnk->index < t2->index);

    aster_a11y_tree_destroy(tree);
    OK(aster_document_destroy(doc));
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
}

/* 2. Forms, native controls, labels, states, disabled/checked/selected/ranges. */
static void test_forms_and_controls(void)
{
    TestMemory mem = { 0 };
    Aster *a = test_instance(&mem);
    AsterDocument *doc = NULL;
    OK(aster_document_create(a, &doc));

    const char html[] =
        "<!doctype html><html><body>"
        "<form aria-label='设备配置'>"
        "  <label for='dev-name'>设备名称</label>"
        "  <input id='dev-name' type='text' value='客厅温控' required placeholder='输入名称' aria-describedby='name-tip'>"
        "  <span id='name-tip'>最多 20 个字符</span>"
        "  <label><input id='agree' type='checkbox' checked> 同意协议</label>"
        "  <input id='ro' type='text' readonly value='只读值' aria-label='只读框'>"
        "  <input id='inv' type='email' aria-label='邮箱' aria-invalid='true' value='bad'>"
        "  <input id='vol' type='range' aria-label='音量' min='0' max='100' value='65'>"
        "  <progress aria-label='升级进度' value='40' max='100'></progress>"
        "  <select aria-label='城市'>"
        "    <option value='bj'>北京</option>"
        "    <option value='sh' selected>上海</option>"
        "    <optgroup label='停用分组' disabled><option>广州</option></optgroup>"
        "  </select>"
        "  <select aria-label='多选标签' multiple>"
        "    <option selected>蓝牙</option>"
        "    <option>串口</option>"
        "  </select>"
        "  <textarea aria-label='备注'>第一行</textarea>"
        "  <fieldset disabled>"
        "    <legend><button id='unlock'>解锁分组</button></legend>"
        "    <input id='locked-in' type='text' aria-label='已禁用输入' value='不可改'>"
        "  </fieldset>"
        "  <button type='submit'>保存配置</button>"
        "  <output aria-label='状态输出'>就绪</output>"
        "</form>"
        "</body></html>";
    parse_html(doc, html);

    AsterA11yTree *tree = NULL;
    OK(aster_a11y_export(doc, NULL, &tree, NULL));
    verify_tree_invariants(tree);

    const AsterA11yNode *form = find_node(tree, ASTER_A11Y_ROLE_FORM, "设备配置");
    CHECK(form != NULL);

    const AsterA11yNode *dev_name = find_node(tree, ASTER_A11Y_ROLE_TEXTBOX, "设备名称");
    CHECK(dev_name && dev_name->name_source == ASTER_A11Y_NAME_HOST_LABEL);
    CHECK(sv_eq(dev_name->value, "客厅温控"));
    CHECK(sv_eq(dev_name->description, "最多 20 个字符"));
    CHECK((dev_name->states & ASTER_A11Y_STATE_REQUIRED) != 0);
    CHECK((dev_name->states & ASTER_A11Y_STATE_EDITABLE) != 0);
    CHECK((dev_name->states & ASTER_A11Y_STATE_FOCUSABLE) != 0);

    /* Wrapping <label><input type=checkbox> 同意协议</label> must NOT duplicate text. */
    const AsterA11yNode *agree = find_node(tree, ASTER_A11Y_ROLE_CHECKBOX, "同意协议");
    CHECK(agree && agree->checked == ASTER_A11Y_TRISTATE_TRUE);
    CHECK(count_nodes_with_text(tree, "同意协议") == 1u);

    const AsterA11yNode *ro = find_node(tree, ASTER_A11Y_ROLE_TEXTBOX, "只读框");
    CHECK(ro && (ro->states & ASTER_A11Y_STATE_READONLY) != 0 && (ro->states & ASTER_A11Y_STATE_EDITABLE) == 0);

    const AsterA11yNode *inv = find_node(tree, ASTER_A11Y_ROLE_TEXTBOX, "邮箱");
    CHECK(inv && (inv->states & ASTER_A11Y_STATE_INVALID) != 0);

    const AsterA11yNode *vol = find_node(tree, ASTER_A11Y_ROLE_SLIDER, "音量");
    CHECK(vol && vol->has_value_min && vol->has_value_max && vol->has_value_now);
    CHECK(vol->value_min == 0.0 && vol->value_max == 100.0 && vol->value_now == 65.0);

    const AsterA11yNode *prog = find_node(tree, ASTER_A11Y_ROLE_PROGRESSBAR, "升级进度");
    CHECK(prog && prog->has_value_now && prog->value_now == 40.0 && prog->value_max == 100.0);

    const AsterA11yNode *city = find_node(tree, ASTER_A11Y_ROLE_COMBOBOX, "城市");
    CHECK(city && sv_eq(city->value, "上海") && (city->states & ASTER_A11Y_STATE_HAS_POPUP) != 0);
    const AsterA11yNode *opt_sh = find_node(tree, ASTER_A11Y_ROLE_OPTION, "上海");
    const AsterA11yNode *opt_gz = find_node(tree, ASTER_A11Y_ROLE_OPTION, "广州");
    CHECK(opt_sh && opt_sh->selected == ASTER_A11Y_TRISTATE_TRUE);
    CHECK(opt_gz && (opt_gz->states & ASTER_A11Y_STATE_DISABLED) != 0);

    const AsterA11yNode *multi = find_node(tree, ASTER_A11Y_ROLE_LISTBOX, "多选标签");
    CHECK(multi && (multi->states & ASTER_A11Y_STATE_MULTISELECTABLE) != 0);

    const AsterA11yNode *ta = find_node(tree, ASTER_A11Y_ROLE_TEXTBOX, "备注");
    CHECK(ta && (ta->states & ASTER_A11Y_STATE_MULTILINE) != 0 && sv_eq(ta->value, "第一行"));

    /* Disabled fieldset disables descendants except those inside its first <legend>. */
    const AsterA11yNode *unlock = find_node(tree, ASTER_A11Y_ROLE_BUTTON, "解锁分组");
    const AsterA11yNode *locked = find_node(tree, ASTER_A11Y_ROLE_TEXTBOX, "已禁用输入");
    CHECK(unlock && (unlock->states & ASTER_A11Y_STATE_DISABLED) == 0);
    CHECK(locked && (locked->states & ASTER_A11Y_STATE_DISABLED) != 0);

    const AsterA11yNode *out_st = find_node(tree, ASTER_A11Y_ROLE_STATUS, "状态输出");
    CHECK(out_st && out_st->live == ASTER_A11Y_LIVE_POLITE);

    aster_a11y_tree_destroy(tree);
    OK(aster_document_destroy(doc));
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
}

/* 3. Explicit ARIA roles, presentation conflict resolution, hidden & visibility semantics. */
static void test_aria_and_visibility(void)
{
    TestMemory mem = { 0 };
    Aster *a = test_instance(&mem);
    AsterDocument *doc = NULL;
    OK(aster_document_create(a, &doc));

    const char html[] =
        "<!doctype html><html><head><style>"
        ".dn { display: none; } .vh { visibility: hidden; } .vv { visibility: visible; }"
        ".cvh { content-visibility: hidden; } .dc { display: contents; }"
        "</style></head><body>"
        "<div role='unknown-future button' aria-pressed='mixed' aria-roledescription='三态开关'>切换</div>"
        "<div role='heading' aria-level='4'>ARIA四级标题</div>"
        "<ul role='presentation'><li>退化列表项</li></ul>"
        "<button role='none'>冲突保留按钮</button>"
        "<div class='dn'><button>不可见按钮</button></div>"
        "<div hidden><p>HTML隐藏</p></div>"
        "<div aria-hidden='true'><button aria-hidden='false'>ARIA隐藏子树</button></div>"
        "<div inert><button>惰性按钮</button></div>"
        "<div class='cvh'><p>CV隐藏文本</p></div>"
        "<div class='vh'>隐藏文本<button class='vv'>可见后代按钮</button></div>"
        "<div class='dc'><a href='#dc'>contents链接</a></div>"
        "<span id='hidden-lbl' class='dn'>隐藏标签源</span>"
        "<button aria-labelledby='hidden-lbl' aria-describedby='hidden-lbl'>内部文字</button>"
        "<template><button>模板内不可见</button></template>"
        "<dialog><p>未打开对话框</p></dialog>"
        "</body></html>";
    parse_html(doc, html);

    AsterA11yTree *tree = NULL;
    OK(aster_a11y_export(doc, NULL, &tree, NULL));
    verify_tree_invariants(tree);

    const AsterA11yNode *btn = find_node(tree, ASTER_A11Y_ROLE_BUTTON, "切换");
    CHECK(btn && (btn->states & ASTER_A11Y_STATE_EXPLICIT_ROLE) != 0);
    CHECK(btn->pressed == ASTER_A11Y_TRISTATE_MIXED);
    CHECK(sv_eq(btn->role_description, "三态开关"));

    const AsterA11yNode *ah = find_node(tree, ASTER_A11Y_ROLE_HEADING, "ARIA四级标题");
    CHECK(ah && ah->heading_level == 4u && (ah->states & ASTER_A11Y_STATE_EXPLICIT_ROLE) != 0);

    /* role=presentation removes list role, preserves text. */
    CHECK(find_node(tree, ASTER_A11Y_ROLE_LIST, NULL) == NULL);
    CHECK(find_node(tree, ASTER_A11Y_ROLE_STATIC_TEXT, "退化列表项") != NULL);

    /* Focusable <button role=none> ignores presentational role. */
    CHECK(find_node(tree, ASTER_A11Y_ROLE_BUTTON, "冲突保留按钮") != NULL);

    /* Hidden subtrees excluded. */
    CHECK(count_nodes_with_text(tree, "不可见按钮") == 0u);
    CHECK(count_nodes_with_text(tree, "HTML隐藏") == 0u);
    CHECK(count_nodes_with_text(tree, "ARIA隐藏子树") == 0u);
    CHECK(count_nodes_with_text(tree, "惰性按钮") == 0u);
    CHECK(count_nodes_with_text(tree, "CV隐藏文本") == 0u);
    CHECK(count_nodes_with_text(tree, "隐藏文本") == 0u);
    CHECK(count_nodes_with_text(tree, "模板内不可见") == 0u);
    CHECK(count_nodes_with_text(tree, "未打开对话框") == 0u);

    /* Descendant visibility:visible inside visibility:hidden IS exposed. */
    CHECK(find_node(tree, ASTER_A11Y_ROLE_BUTTON, "可见后代按钮") != NULL);
    /* display:contents promotes its children. */
    CHECK(find_node(tree, ASTER_A11Y_ROLE_LINK, "contents链接") != NULL);

    /* aria-labelledby CAN read display:none target; identical aria-describedby is deduplicated. */
    const AsterA11yNode *ref_btn = find_node(tree, ASTER_A11Y_ROLE_BUTTON, "隐藏标签源");
    CHECK(ref_btn && ref_btn->name_source == ASTER_A11Y_NAME_ARIA_LABELLEDBY);
    CHECK(ref_btn->description.length == 0u);

    aster_a11y_tree_destroy(tree);
    OK(aster_document_destroy(doc));
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
}

/* 4. Reference cycles, duplicate IDs, overlapping nested refs, and duplicate-text prevention. */
static void test_cycles_and_deduplication(void)
{
    TestMemory mem = { 0 };
    Aster *a = test_instance(&mem);
    AsterDocument *doc = NULL;
    OK(aster_document_create(a, &doc));

    const char html[] =
        "<!doctype html><html><body>"
        "<button id='self-btn' aria-labelledby='self-btn extra'>本尊</button>"
        "<span id='extra'>补充</span>"
        "<div id='cyc-a' role='button' aria-labelledby='cyc-b'></div>"
        "<div id='cyc-b' role='button' aria-labelledby='cyc-a'></div>"
        "<span id='dup-src'>不重复</span>"
        "<button aria-labelledby='dup-src dup-src'>忽略正文</button>"
        "<div id='outer'>外层 <span id='inner'>内层</span></div>"
        "<button aria-labelledby='outer inner'>忽略</button>"
        "<fieldset><legend>唯一标题</legend><input type='text' aria-label='字段'></fieldset>"
        "<button title='相同提示'>相同提示</button>"
        "</body></html>";
    parse_html(doc, html);

    AsterA11yTree *tree = NULL;
    OK(aster_a11y_export(doc, NULL, &tree, NULL));
    verify_tree_invariants(tree);

    CHECK(find_node(tree, ASTER_A11Y_ROLE_BUTTON, "本尊 补充") != NULL);
    CHECK(find_node(tree, ASTER_A11Y_ROLE_BUTTON, "不重复") != NULL);
    CHECK(find_node(tree, ASTER_A11Y_ROLE_BUTTON, "不重复 不重复") == NULL);
    CHECK(find_node(tree, ASTER_A11Y_ROLE_BUTTON, "外层 内层") != NULL);
    CHECK(find_node(tree, ASTER_A11Y_ROLE_BUTTON, "外层 内层 内层") == NULL);

    /* Fieldset legend consumed once as group name, not repeated as staticText child. */
    const AsterA11yNode *fs = find_node(tree, ASTER_A11Y_ROLE_GROUP, "唯一标题");
    CHECK(fs != NULL && count_nodes_with_text(tree, "唯一标题") == 1u);

    /* Button title identical to name is not duplicated into description. */
    const AsterA11yNode *same = find_node(tree, ASTER_A11Y_ROLE_BUTTON, "相同提示");
    CHECK(same && same->description.length == 0u);

    aster_a11y_tree_destroy(tree);
    OK(aster_document_destroy(doc));
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
}

/* 5. Password and sensitive value redaction (positive & negative controls, zero leakage). */
static void test_password_and_sensitive_redaction(void)
{
    TestMemory mem = { 0 };
    Aster *a = test_instance(&mem);
    AsterDocument *doc = NULL;
    AsterScript *script = NULL;
    size_t js_errors = 0;
    OK(aster_document_create(a, &doc));
    AsterScriptConfig sc = { .log = js_log, .context = &js_errors, .stack_limit = ASTER_TEST_STACK_LIMIT };
    OK(aster_script_create(doc, &sc, &script));

    const char html[] =
        "<!doctype html><html><body>"
        "<label for='pw'>登录密码</label>"
        "<input id='pw' type='password' value='SECRET_PW_1' placeholder='请输入密码' aria-valuetext='SECRET_VT_1'>"
        "<input id='otp' type='text' aria-label='验证码' autocomplete='one-time-code' value='SECRET_OTP_2'>"
        "<input id='cc' type='text' aria-label='卡号' autocomplete='section-pay cc-number' value='SECRET_CC_3'>"
        "<input id='csc' type='text' aria-label='安全码' autocomplete='cc-csc' value='SECRET_CSC_4'>"
        "<input id='csrf' type='hidden' value='SECRET_CSRF_5'>"
        "<div id='wrap'>前缀 <input type='password' value='SECRET_EMBED_6'> 后缀</div>"
        "<button aria-labelledby='pw'>密码引用按钮</button>"
        "<button aria-labelledby='csrf'>隐藏引用按钮</button>"
        "<button aria-labelledby='wrap'>包裹引用按钮</button>"
        "<label for='otp-ta'>一次性口令</label>"
        "<textarea id='otp-ta' autocomplete='one-time-code'>SECRET_TA_1</textarea>"
        "<button aria-labelledby='otp-ta'>提交口令</button>"
        "<button aria-describedby='otp-ta'>口令说明按钮</button>"
        "<textarea id='labeled-otp' aria-label='安全验证码' autocomplete='one-time-code'>SECRET_TA_2</textarea>"
        "<button aria-labelledby='labeled-otp'>备用按钮</button>"
        "<div id='ta-wrap'>前文 <textarea autocomplete='one-time-code'>SECRET_TA_WRAP_3</textarea> 后文</div>"
        "<button aria-labelledby='ta-wrap'>包裹文本域按钮</button>"
        "<button aria-describedby='ta-wrap'>包裹描述按钮</button>"
        "<textarea role='heading' aria-label='敏感标题框' autocomplete='one-time-code'>SECRET_TA_HEADING_4</textarea>"
        "<textarea disabled role='presentation' autocomplete='one-time-code'>SECRET_TA_PRES_5</textarea>"
        "<div contenteditable='true' autocomplete='one-time-code' aria-label='安全编辑区'><span id='ce-inner'>SECRET_CE_6</span></div>"
        "<button aria-labelledby='ce-inner'>编辑区引用按钮</button>"
        "<textarea id='pub-ta' aria-label='公开文本域'>公开备注内容</textarea>"
        "<button id='pub-ref-btn' aria-labelledby='pub-ta'>公开回退</button>"
        "<textarea id='pub-val-ta'>公开直接值</textarea>"
        "<button id='pub-val-btn' aria-labelledby='pub-val-ta'>值回退</button>"
        "<input id='dyn-pw' type='text' aria-label='动态敏感框' value='普通文本'>"
        "</body></html>";
    parse_html(doc, html);
    eval_js(script, "document.getElementById('pw').value = 'SECRET_PW_JS_7';");
    CHECK(js_errors == 0u);

    AsterA11yTree *tree = NULL;
    OK(aster_a11y_export(doc, NULL, &tree, NULL));
    verify_tree_invariants(tree);

    const AsterA11yNode *pw = find_node(tree, ASTER_A11Y_ROLE_TEXTBOX, "登录密码");
    const AsterA11yNode *otp = find_node(tree, ASTER_A11Y_ROLE_TEXTBOX, "验证码");
    const AsterA11yNode *cc = find_node(tree, ASTER_A11Y_ROLE_TEXTBOX, "卡号");
    const AsterA11yNode *csc = find_node(tree, ASTER_A11Y_ROLE_TEXTBOX, "安全码");
    const AsterA11yNode *otp_ta = find_node(tree, ASTER_A11Y_ROLE_TEXTBOX, "一次性口令");
    const AsterA11yNode *ce = find_node(tree, ASTER_A11Y_ROLE_TEXTBOX, "安全编辑区");
    const AsterA11yNode *ta_h = find_node(tree, ASTER_A11Y_ROLE_HEADING, "敏感标题框");
    CHECK(pw && otp && cc && csc && otp_ta && ce && ta_h);
    CHECK((pw->states & ASTER_A11Y_STATE_PROTECTED) != 0 && pw->value.length == 0u);
    CHECK((otp->states & ASTER_A11Y_STATE_PROTECTED) != 0 && otp->value.length == 0u);
    CHECK((cc->states & ASTER_A11Y_STATE_PROTECTED) != 0 && cc->value.length == 0u);
    CHECK((csc->states & ASTER_A11Y_STATE_PROTECTED) != 0 && csc->value.length == 0u);
    CHECK((otp_ta->states & ASTER_A11Y_STATE_PROTECTED) != 0 && otp_ta->value.length == 0u);
    CHECK(otp_ta->name_source == ASTER_A11Y_NAME_HOST_LABEL);
    CHECK((ce->states & ASTER_A11Y_STATE_PROTECTED) != 0 && ce->child_count == 0u);
    CHECK((ta_h->states & ASTER_A11Y_STATE_PROTECTED) != 0 && ta_h->child_count == 0u);

    /* Referencing sensitive controls must never leak value; author aria-label stays usable. */
    const AsterA11yNode *ta_btn = find_node(tree, ASTER_A11Y_ROLE_BUTTON, "提交口令");
    const AsterA11yNode *ta_desc_btn = find_node(tree, ASTER_A11Y_ROLE_BUTTON, "口令说明按钮");
    const AsterA11yNode *lbl_btn = find_node(tree, ASTER_A11Y_ROLE_BUTTON, "安全验证码");
    const AsterA11yNode *wrap_desc_btn = find_node(tree, ASTER_A11Y_ROLE_BUTTON, "包裹描述按钮");
    CHECK(ta_btn != NULL);
    CHECK(ta_desc_btn != NULL && ta_desc_btn->description.length == 0u);
    CHECK(lbl_btn != NULL && lbl_btn->name_source == ASTER_A11Y_NAME_ARIA_LABELLEDBY);
    CHECK(find_node(tree, ASTER_A11Y_ROLE_BUTTON, "前缀 后缀") != NULL);
    CHECK(find_node(tree, ASTER_A11Y_ROLE_BUTTON, "前文 后文") != NULL);
    CHECK(wrap_desc_btn != NULL && sv_eq(wrap_desc_btn->description, "前文 后文"));
    CHECK(find_node(tree, ASTER_A11Y_ROLE_BUTTON, "编辑区引用按钮") != NULL);

    /* Positive controls: non-sensitive textarea/input still expose values & labels normally. */
    const AsterA11yNode *pub_ta = find_node(tree, ASTER_A11Y_ROLE_TEXTBOX, "公开文本域");
    const AsterA11yNode *dyn_pw = find_node(tree, ASTER_A11Y_ROLE_TEXTBOX, "动态敏感框");
    CHECK(pub_ta && (pub_ta->states & ASTER_A11Y_STATE_PROTECTED) == 0 && sv_eq(pub_ta->value, "公开备注内容"));
    CHECK(find_node(tree, ASTER_A11Y_ROLE_BUTTON, "公开文本域") != NULL);
    CHECK(find_node(tree, ASTER_A11Y_ROLE_BUTTON, "公开直接值") != NULL);
    CHECK(dyn_pw && (dyn_pw->states & ASTER_A11Y_STATE_PROTECTED) == 0 && sv_eq(dyn_pw->value, "普通文本"));

    /* Ensure NONE of the secrets appear anywhere in any exported string. */
    CHECK(count_nodes_with_text(tree, "SECRET_") == 0u);
    aster_a11y_tree_destroy(tree);

    /* Dynamic transition to sensitive: values immediately redacted on re-export. */
    eval_js(script,
        "const pt = document.getElementById('pub-ta');"
        "pt.removeAttribute('aria-label');"
        "pt.setAttribute('autocomplete', 'one-time-code');"
        "pt.value = 'SECRET_TA_DYN_8';"
        "const dp = document.getElementById('dyn-pw');"
        "dp.type = 'password';"
        "dp.value = 'SECRET_PW_DYN_9';");
    CHECK(js_errors == 0u);

    AsterA11yTree *tree2 = NULL;
    OK(aster_a11y_export(doc, NULL, &tree2, NULL));
    verify_tree_invariants(tree2);
    const AsterA11yNode *dyn_pw2 = find_node(tree2, ASTER_A11Y_ROLE_TEXTBOX, "动态敏感框");
    CHECK(dyn_pw2 && (dyn_pw2->states & ASTER_A11Y_STATE_PROTECTED) != 0 && dyn_pw2->value.length == 0u);
    CHECK(find_node(tree2, ASTER_A11Y_ROLE_BUTTON, "公开回退") != NULL);
    CHECK(count_nodes_with_text(tree2, "SECRET_") == 0u);
    CHECK(count_nodes_with_text(tree2, "公开备注内容") == 0u);

    aster_a11y_tree_destroy(tree2);
    OK(aster_script_destroy(script));
    OK(aster_document_destroy(doc));
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
}

/* 6. Shadow DOM, named/default/fallback slots, unassigned light DOM, and ID scoping. */
static void test_shadow_dom_and_slots(void)
{
    TestMemory mem = { 0 };
    Aster *a = test_instance(&mem);
    AsterDocument *doc = NULL;
    AsterScript *script = NULL;
    size_t js_errors = 0;
    OK(aster_document_create(a, &doc));
    AsterScriptConfig sc = { .log = js_log, .context = &js_errors, .stack_limit = ASTER_TEST_STACK_LIMIT };
    OK(aster_script_create(doc, &sc, &script));

    const char html[] =
        "<!doctype html><html><body>"
        "<span id='scoped-lbl'>光DOM同名标签</span>"
        "<div id='card'>"
        "  <h2 slot='title'>组件卡片标题</h2>"
        "  <p>默认插槽正文</p>"
        "  <button slot='orphan'>未分配槽位按钮</button>"
        "</div>"
        "<div id='fallback-host'></div>"
        "</body></html>";
    parse_html(doc, html);

    eval_js(script,
        "const card = document.getElementById('card');"
        "const sr = card.attachShadow({ mode: 'open' });"
        "const sec = document.createElement('section');"
        "sec.setAttribute('aria-labelledby', 'scoped-lbl');"
        "const sl = document.createElement('span');"
        "sl.id = 'scoped-lbl'; sl.style.display = 'none'; sl.textContent = '影子域标签';"
        "const s1 = document.createElement('slot'); s1.setAttribute('name', 'title');"
        "const s2 = document.createElement('slot');"
        "const sb = document.createElement('button');"
        "sb.setAttribute('aria-labelledby', 'scoped-lbl'); sb.textContent = '影子按钮';"
        "sec.appendChild(sl); sec.appendChild(s1); sec.appendChild(s2); sec.appendChild(sb);"
        "sr.appendChild(sec);"
        "const fh = document.getElementById('fallback-host');"
        "const fsr = fh.attachShadow({ mode: 'closed' });"
        "const fs = document.createElement('slot');"
        "const fb = document.createElement('button'); fb.textContent = '插槽回退按钮';"
        "fs.appendChild(fb); fsr.appendChild(fs);");
    CHECK(js_errors == 0u);

    AsterA11yTree *tree = NULL;
    OK(aster_a11y_export(doc, NULL, &tree, NULL));
    verify_tree_invariants(tree);

    const AsterA11yNode *sec = find_node(tree, ASTER_A11Y_ROLE_REGION, "影子域标签");
    const AsterA11yNode *title = find_node(tree, ASTER_A11Y_ROLE_HEADING, "组件卡片标题");
    const AsterA11yNode *body = find_node(tree, ASTER_A11Y_ROLE_STATIC_TEXT, "默认插槽正文");
    const AsterA11yNode *sbtn = find_node(tree, ASTER_A11Y_ROLE_BUTTON, "影子域标签");
    const AsterA11yNode *fbtn = find_node(tree, ASTER_A11Y_ROLE_BUTTON, "插槽回退按钮");
    CHECK(sec && title && body && sbtn && fbtn);
    CHECK(title->parent == sec->index);
    CHECK(title->index < body->index && body->index < sbtn->index);
    CHECK(count_nodes_with_text(tree, "未分配槽位按钮") == 0u);

    aster_a11y_tree_destroy(tree);
    OK(aster_script_destroy(script));
    OK(aster_document_destroy(doc));
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
}

/* 7. Dynamic page changes & re-export; old snapshot stays immutable. */
static void test_dynamic_updates_and_modal(void)
{
    TestMemory mem = { 0 };
    Aster *a = test_instance(&mem);
    AsterDocument *doc = NULL;
    AsterScript *script = NULL;
    size_t js_errors = 0;
    OK(aster_document_create(a, &doc));
    AsterScriptConfig sc = { .log = js_log, .context = &js_errors, .stack_limit = ASTER_TEST_STACK_LIMIT };
    OK(aster_script_create(doc, &sc, &script));

    const char html[] =
        "<!doctype html><html><body>"
        "<h1 id='h'>初始标题</h1>"
        "<input id='cb' type='checkbox' aria-label='开关'>"
        "<button id='btn' aria-expanded='false'>菜单</button>"
        "<details id='det'><summary>详情</summary><p>动态展开正文</p></details>"
        "<dialog id='dlg' aria-label='确认弹窗'><button>确认</button></dialog>"
        "</body></html>";
    parse_html(doc, html);

    AsterA11yTree *snap1 = NULL;
    AsterA11yStats st1 = { 0 };
    OK(aster_a11y_export(doc, NULL, &snap1, &st1));
    verify_tree_invariants(snap1);
    CHECK(find_node(snap1, ASTER_A11Y_ROLE_HEADING, "初始标题") != NULL);
    CHECK(find_node(snap1, ASTER_A11Y_ROLE_CHECKBOX, "开关")->checked == ASTER_A11Y_TRISTATE_FALSE);
    CHECK(find_node(snap1, ASTER_A11Y_ROLE_BUTTON, "菜单")->expanded == ASTER_A11Y_TRISTATE_FALSE);
    CHECK(count_nodes_with_text(snap1, "动态展开正文") == 0u);

    eval_js(script,
        "document.getElementById('h').textContent = '更新后标题';"
        "const cb = document.getElementById('cb'); cb.indeterminate = true;"
        "const btn = document.getElementById('btn'); btn.setAttribute('aria-expanded', 'true'); btn.disabled = true;"
        "document.getElementById('det').setAttribute('open', '');");
    CHECK(js_errors == 0u);

    AsterA11yTree *snap2 = NULL;
    AsterA11yStats st2 = { 0 };
    OK(aster_a11y_export(doc, NULL, &snap2, &st2));
    verify_tree_invariants(snap2);
    CHECK(st2.document_revision > st1.document_revision);
    CHECK(find_node(snap2, ASTER_A11Y_ROLE_HEADING, "更新后标题") != NULL);
    CHECK(find_node(snap2, ASTER_A11Y_ROLE_CHECKBOX, "开关")->checked == ASTER_A11Y_TRISTATE_MIXED);
    const AsterA11yNode *btn2 = find_node(snap2, ASTER_A11Y_ROLE_BUTTON, "菜单");
    CHECK(btn2 && btn2->expanded == ASTER_A11Y_TRISTATE_TRUE && (btn2->states & ASTER_A11Y_STATE_DISABLED) != 0);
    CHECK(find_node(snap2, ASTER_A11Y_ROLE_STATIC_TEXT, "动态展开正文") != NULL);

    /* Open modal dialog: background content becomes inert and excluded. */
    eval_js(script, "document.getElementById('dlg').showModal();");
    CHECK(js_errors == 0u);
    AsterA11yTree *snap3 = NULL;
    OK(aster_a11y_export(doc, NULL, &snap3, NULL));
    verify_tree_invariants(snap3);
    const AsterA11yNode *dlg = find_node(snap3, ASTER_A11Y_ROLE_DIALOG, "确认弹窗");
    CHECK(dlg && (dlg->states & ASTER_A11Y_STATE_MODAL) != 0);
    CHECK(find_node(snap3, ASTER_A11Y_ROLE_BUTTON, "确认") != NULL);
    CHECK(count_nodes_with_text(snap3, "更新后标题") == 0u);

    /* Close modal dialog: background page returns. */
    eval_js(script, "document.getElementById('dlg').close();");
    CHECK(js_errors == 0u);
    AsterA11yTree *snap4 = NULL;
    OK(aster_a11y_export(doc, NULL, &snap4, NULL));
    verify_tree_invariants(snap4);
    CHECK(find_node(snap4, ASTER_A11Y_ROLE_HEADING, "更新后标题") != NULL);
    CHECK(find_node(snap4, ASTER_A11Y_ROLE_DIALOG, "确认弹窗") == NULL);

    /* Snap1 must remain completely intact and unaffected by later mutations. */
    CHECK(find_node(snap1, ASTER_A11Y_ROLE_HEADING, "初始标题") != NULL);

    aster_a11y_tree_destroy(snap1);
    aster_a11y_tree_destroy(snap2);
    aster_a11y_tree_destroy(snap3);
    aster_a11y_tree_destroy(snap4);
    OK(aster_script_destroy(script));
    OK(aster_document_destroy(doc));
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
}

/* 8. View bridge contract: focused state, optional bounds, and BUSY propagation. */
typedef struct {
    AsterNode *focused;
    AsterDocument *doc;
    bool busy;
    bool flushed_layout;
} StubView;

static AsterStatus stub_view_flush(void *opaque, bool layout)
{
    StubView *v = opaque;
    v->flushed_layout = layout;
    if (v->busy) return ASTER_BUSY;
    CssDocumentStyle *styles = NULL;
    AsterStatus st = css_document_style_acquire(v->doc, &styles);
    return st == ASTER_OK ? css_document_style_flush(styles) : st;
}

static AsterNode *stub_view_active(void *opaque)
{
    return ((StubView *)opaque)->focused;
}

static bool stub_view_rect_cached(void *opaque, AsterNode *node, double out[4])
{
    StubView *v = opaque;
    if (node == v->focused) {
        out[0] = 12.0; out[1] = 24.0; out[2] = 120.0; out[3] = 36.0;
        return true;
    }
    return false;
}

static void test_view_bridge_focus_bounds_and_busy(void)
{
    TestMemory mem = { 0 };
    Aster *a = test_instance(&mem);
    AsterDocument *doc = NULL;
    OK(aster_document_create(a, &doc));
    parse_html(doc, "<!doctype html><html><body><button id='go'>启动</button></body></html>");

    AsterNode *btn_dom = NULL;
    for (AsterNode *n = doc->root; n; n = dom_subtree_next(n, doc->root)) {
        if (dom_is(n, "button")) { btn_dom = n; break; }
    }
    CHECK(btn_dom != NULL);

    StubView sv = { .focused = btn_dom, .doc = doc, .busy = false, .flushed_layout = false };
    doc->view = &sv;
    doc->view_flush = stub_view_flush;
    doc->view_active = stub_view_active;
    doc->view_rect_cached = stub_view_rect_cached;

    AsterA11yOptions opt;
    aster_a11y_options_init(&opt);
    opt.include_bounds = true;
    AsterA11yTree *tree = NULL;
    OK(aster_a11y_export(doc, &opt, &tree, NULL));
    CHECK(sv.flushed_layout);
    const AsterA11yNode *btn = find_node(tree, ASTER_A11Y_ROLE_BUTTON, "启动");
    CHECK(btn && (btn->states & ASTER_A11Y_STATE_FOCUSED) != 0);
    CHECK((btn->states & ASTER_A11Y_STATE_HAS_BOUNDS) != 0);
    CHECK(btn->bounds.x == 12.0 && btn->bounds.y == 24.0 &&
          btn->bounds.width == 120.0 && btn->bounds.height == 36.0);
    aster_a11y_tree_destroy(tree);

    sv.busy = true;
    AsterA11yStats bst = { 0 };
    CHECK(aster_a11y_export(doc, &opt, &tree, &bst) == ASTER_BUSY);
    CHECK(tree == NULL && bst.status == ASTER_BUSY);

    doc->view = NULL;
    doc->view_flush = NULL;
    doc->view_active = NULL;
    doc->view_rect_cached = NULL;
    OK(aster_document_destroy(doc));
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
}

/* 9. Bounded traversal, truncation vs fail policies, UTF-8 safe clamping, cancellation & errors. */
typedef struct {
    uint32_t calls;
    uint32_t cancel_after;
} CancelCtx;

static bool cancel_hook(void *opaque)
{
    CancelCtx *c = opaque;
    return c->calls++ >= c->cancel_after;
}

typedef struct {
    AsterDocument *doc;
    AsterStatus status;
    bool ran;
} CloseInPumpCtx;

static void close_in_pump_timer(Aster *a, void *opaque)
{
    CloseInPumpCtx *c = opaque;
    /* Inside aster_pump, aster_close defers document teardown until pump exits,
     * so c->doc remains valid here and export must report ASTER_CLOSED safely. */
    aster_close(a);
    CHECK(aster_destroy(a) == ASTER_BUSY);
    AsterA11yTree *tree = NULL;
    AsterA11yStats st = { 0 };
    c->status = aster_a11y_export(c->doc, NULL, &tree, &st);
    CHECK(tree == NULL && st.status == ASTER_CLOSED);
    c->ran = true;
}

static void test_limits_truncation_cancellation_and_errors(void)
{
    TestMemory mem = { 0 };
    Aster *a = test_instance(&mem);
    AsterDocument *doc = NULL;
    OK(aster_document_create(a, &doc));

    const char html[] =
        "<!doctype html><html><body>"
        "<main>"
        "  <section aria-label='第一区'><ul><li><p>深层文本</p></li></ul></section>"
        "  <button>按钮一</button><button>按钮二</button><button>按钮三</button>"
        "  <p>中文截断测试字符串一二三四五六七八九十</p>"
        "</main>"
        "</body></html>";
    parse_html(doc, html);

    /* Invalid arguments. */
    AsterA11yTree *tree = NULL;
    AsterA11yStats st = { 0 };
    CHECK(aster_a11y_export(NULL, NULL, &tree, &st) == ASTER_INVALID && st.status == ASTER_INVALID);
    CHECK(aster_a11y_export(doc, NULL, NULL, &st) == ASTER_INVALID && st.status == ASTER_INVALID);

    /* max_nodes: TRUNCATE vs FAIL. */
    AsterA11yOptions opt;
    aster_a11y_options_init(&opt);
    opt.max_nodes = 3u;
    opt.limit_policy = ASTER_A11Y_LIMIT_TRUNCATE;
    OK(aster_a11y_export(doc, &opt, &tree, &st));
    CHECK(tree && st.truncated && (st.truncation_flags & ASTER_A11Y_TRUNC_NODES) != 0);
    CHECK(st.node_count == 3u && st.omitted_nodes >= 1u);
    verify_tree_invariants(tree);
    aster_a11y_tree_destroy(tree);

    opt.limit_policy = ASTER_A11Y_LIMIT_FAIL;
    CHECK(aster_a11y_export(doc, &opt, &tree, &st) == ASTER_LIMIT);
    CHECK(tree == NULL && st.status == ASTER_LIMIT && (st.truncation_flags & ASTER_A11Y_TRUNC_NODES) != 0);

    /* max_depth: TRUNCATE skips deep branch but still exports shallower siblings; FAIL aborts. */
    aster_a11y_options_init(&opt);
    opt.max_depth = 2u;
    opt.limit_policy = ASTER_A11Y_LIMIT_TRUNCATE;
    OK(aster_a11y_export(doc, &opt, &tree, &st));
    CHECK(tree && st.truncated && (st.truncation_flags & ASTER_A11Y_TRUNC_DEPTH) != 0);
    CHECK(st.max_depth_reached <= 2u);
    CHECK(find_node(tree, ASTER_A11Y_ROLE_BUTTON, "按钮一") != NULL);
    verify_tree_invariants(tree);
    aster_a11y_tree_destroy(tree);

    opt.limit_policy = ASTER_A11Y_LIMIT_FAIL;
    CHECK(aster_a11y_export(doc, &opt, &tree, &st) == ASTER_LIMIT && tree == NULL);

    /* max_text_bytes: clamps Chinese UTF-8 cleanly on codepoint boundary! */
    aster_a11y_options_init(&opt);
    opt.max_text_bytes = 10u; /* 3 Chinese chars = 9 bytes; 4th would be 12 > 10. */
    opt.limit_policy = ASTER_A11Y_LIMIT_TRUNCATE;
    OK(aster_a11y_export(doc, &opt, &tree, &st));
    CHECK(tree && st.truncated && (st.truncation_flags & ASTER_A11Y_TRUNC_TEXT) != 0);
    verify_tree_invariants(tree); /* Checks valid_utf8() on every node! */
    CHECK(find_node(tree, ASTER_A11Y_ROLE_STATIC_TEXT, "中文截") != NULL);
    aster_a11y_tree_destroy(tree);

    /* max_bytes: smaller than header -> ASTER_LIMIT; tight budget -> truncated within max_bytes. */
    aster_a11y_options_init(&opt);
    opt.max_bytes = 16u;
    CHECK(aster_a11y_export(doc, &opt, &tree, &st) == ASTER_LIMIT && tree == NULL);
    CHECK((st.truncation_flags & ASTER_A11Y_TRUNC_BYTES) != 0);

    aster_a11y_options_init(&opt);
    opt.max_bytes = 1024u;
    opt.limit_policy = ASTER_A11Y_LIMIT_TRUNCATE;
    OK(aster_a11y_export(doc, &opt, &tree, &st));
    CHECK(tree && st.peak_bytes <= 1024u && st.snapshot_bytes <= 1024u);
    CHECK(st.truncated && (st.truncation_flags & ASTER_A11Y_TRUNC_BYTES) != 0);
    verify_tree_invariants(tree);
    aster_a11y_tree_destroy(tree);

    /* max_dom_visits: bounded visit count. */
    aster_a11y_options_init(&opt);
    opt.max_dom_visits = 4u;
    opt.limit_policy = ASTER_A11Y_LIMIT_FAIL;
    CHECK(aster_a11y_export(doc, &opt, &tree, &st) == ASTER_LIMIT && tree == NULL);
    CHECK((st.truncation_flags & ASTER_A11Y_TRUNC_DOM_VISITS) != 0);

    /* Cooperative cancellation: immediate and mid-traversal. */
    CancelCtx cc = { .calls = 0, .cancel_after = 0 };
    aster_a11y_options_init(&opt);
    opt.should_cancel = cancel_hook;
    opt.cancel_context = &cc;
    CHECK(aster_a11y_export(doc, &opt, &tree, &st) == ASTER_CANCELLED && tree == NULL && st.status == ASTER_CANCELLED);

    cc = (CancelCtx){ .calls = 0, .cancel_after = 1 };
    CHECK(aster_a11y_export(doc, &opt, &tree, &st) == ASTER_CANCELLED && tree == NULL && st.status == ASTER_CANCELLED);

    /* Closed instance during deferred close inside aster_pump returns ASTER_CLOSED
     * while doc is still valid; aster_pump completes document teardown cleanly. */
    CloseInPumpCtx close_ctx = { .doc = doc, .status = ASTER_OK, .ran = false };
    uint64_t timer_id = 0, delay = 0;
    OK(aster_timer_start(a, 0, 0, close_in_pump_timer, &close_ctx, &timer_id));
    CHECK(aster_pump(a, 4, &delay) == ASTER_CLOSED);
    CHECK(close_ctx.ran && close_ctx.status == ASTER_CLOSED);
    /* aster_close completed deferred document destruction; only the Aster struct remains. */
    CHECK(aster_memory_stats(a).live_blocks == 1u);
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
}

/* 10. Exhaustive OOM fault injection on export allocations (zero leaks on every failure point). */
static void test_oom_fault_injection(void)
{
    TestMemory mem = { 0 };
    Aster *a = test_instance(&mem);
    AsterDocument *doc = NULL;
    OK(aster_document_create(a, &doc));

    const char html[] =
        "<!doctype html><html><head><title>预算测试</title></head><body>"
        "<main><h1>标题</h1><form><label for='u'>用户</label><input id='u' value='abc'>"
        "<button aria-describedby='tip'>提交</button><span id='tip'>确认保存</span></form></main>"
        "</body></html>";
    parse_html(doc, html);

    /* Pre-warm CSS style tree once so we isolate export's own allocations at every failure slot. */
    AsterA11yTree *warm = NULL;
    OK(aster_a11y_export(doc, NULL, &warm, NULL));
    aster_a11y_tree_destroy(warm);

    size_t baseline = mem.bytes;
    size_t required = 0;
    for (size_t fail = 0;; ++fail) {
        size_t start = mem.calls;
        if (fail) mem.fail_at = start + fail;
        AsterA11yTree *tree = NULL;
        AsterA11yStats st = { 0 };
        AsterStatus res = aster_a11y_export(doc, NULL, &tree, &st);
        mem.fail_at = 0;
        if (!fail) {
            CHECK(res == ASTER_OK && tree != NULL);
            required = mem.calls - start;
            CHECK(required > 0u);
        } else if (res != ASTER_OK) {
            CHECK(res == ASTER_NOMEM && tree == NULL && st.status == ASTER_NOMEM);
        }
        aster_a11y_tree_destroy(tree);
        CHECK(mem.bytes == baseline);
        if (fail >= required) break;
    }

    CHECK(strcmp(aster_a11y_role_name(ASTER_A11Y_ROLE_BUTTON), "button") == 0);
    CHECK(strcmp(aster_a11y_tristate_name(ASTER_A11Y_TRISTATE_MIXED), "mixed") == 0);
    CHECK(strcmp(aster_a11y_name_source_name(ASTER_A11Y_NAME_ARIA_LABELLEDBY), "aria-labelledby") == 0);

    OK(aster_document_destroy(doc));
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
}

/* 11. should_cancel callback contract: close-in-callback (initial & subsequent),
 * reentrancy guard, destroy-in-callback BUSY, and mid-traversal DOM mutation guard. */
typedef enum {
    CB_MODE_CLOSE_FALSE = 0,
    CB_MODE_CLOSE_TRUE = 1,
    CB_MODE_REENTER_ONLY = 2,
    CB_MODE_MUTATE_DOM = 3
} CancelCallbackMode;

typedef struct {
    Aster *owner;
    AsterDocument *doc;
    AsterNode *mutate_target;
    uint32_t calls;
    uint32_t trigger_on;
    CancelCallbackMode mode;
    bool triggered;
} LifecycleCancelCtx;

static bool lifecycle_cancel_hook(void *opaque)
{
    LifecycleCancelCtx *c = opaque;
    uint32_t idx = c->calls++;
    if (idx != c->trigger_on) return false;
    c->triggered = true;

    /* Engine callback invariants: destroy, document destroy, pump, and re-entrant
     * export MUST all reject with ASTER_BUSY on both initial and subsequent callbacks. */
    CHECK(aster_destroy(c->owner) == ASTER_BUSY);
    CHECK(aster_document_destroy(c->doc) == ASTER_BUSY);
    uint64_t delay = 0;
    CHECK(aster_pump(c->owner, 1, &delay) == ASTER_BUSY);
    AsterA11yTree *nested = NULL;
    AsterA11yStats nst = { 0 };
    CHECK(aster_a11y_export(c->doc, NULL, &nested, &nst) == ASTER_BUSY);
    CHECK(nested == NULL && nst.status == ASTER_BUSY);

    if (c->mode == CB_MODE_CLOSE_FALSE) {
        aster_close(c->owner);
        return false; /* Must still abort immediately with ASTER_CLOSED without UAF! */
    }
    if (c->mode == CB_MODE_CLOSE_TRUE) {
        aster_close(c->owner);
        return true;
    }
    if (c->mode == CB_MODE_MUTATE_DOM && c->mutate_target) {
        OK(aster_node_set_attribute(c->mutate_target, "aria-label", "回调修改后", strlen("回调修改后")));
        return false;
    }
    return false;
}

static void run_close_in_cancel_case(uint32_t trigger_on, CancelCallbackMode mode)
{
    TestMemory mem = { 0 };
    Aster *a = test_instance(&mem);
    AsterDocument *doc = NULL;
    OK(aster_document_create(a, &doc));
    const char html[] =
        "<!doctype html><html><head><title>回调关闭测试</title></head><body>"
        "<main><h1>标题一</h1><p>第一段</p><button>按钮一</button><button>按钮二</button>"
        "<button>按钮三</button><button>按钮四</button><ul><li>甲</li><li>乙</li><li>丙</li></ul>"
        "</main></body></html>";
    parse_html(doc, html);

    LifecycleCancelCtx cc = {
        .owner = a, .doc = doc, .mutate_target = NULL,
        .calls = 0, .trigger_on = trigger_on, .mode = mode, .triggered = false
    };
    AsterA11yOptions opt;
    aster_a11y_options_init(&opt);
    opt.should_cancel = lifecycle_cancel_hook;
    opt.cancel_context = &cc;

    AsterA11yTree *tree = NULL;
    AsterA11yStats st = { 0 };
    CHECK(aster_a11y_export(doc, &opt, &tree, &st) == ASTER_CLOSED);
    CHECK(cc.triggered && tree == NULL && st.status == ASTER_CLOSED);
    /* Deferred close completed on export exit; document and all export scratch are freed. */
    CHECK(aster_memory_stats(a).live_blocks == 1u);
    OK(aster_destroy(a));
    CHECK(!mem.bytes && !mem.blocks);
}

static void test_cancel_callback_lifecycle_and_reentrancy(void)
{
    /* 11a: Initial should_cancel (call 0) closes instance and returns false / true. */
    run_close_in_cancel_case(0u, CB_MODE_CLOSE_FALSE);
    run_close_in_cancel_case(0u, CB_MODE_CLOSE_TRUE);

    /* 11b: Subsequent mid-traversal should_cancel (call 1 and call 2) closes instance. */
    run_close_in_cancel_case(1u, CB_MODE_CLOSE_FALSE);
    run_close_in_cancel_case(1u, CB_MODE_CLOSE_TRUE);
    run_close_in_cancel_case(2u, CB_MODE_CLOSE_FALSE);

    /* 11c: Re-entrant export inside initial & subsequent callback without close succeeds cleanly. */
    for (uint32_t on = 0; on <= 2u; ++on) {
        TestMemory mem = { 0 };
        Aster *a = test_instance(&mem);
        AsterDocument *doc = NULL;
        OK(aster_document_create(a, &doc));
        parse_html(doc,
            "<!doctype html><html><body><main><h1>重入测试</h1>"
            "<button>一</button><button>二</button><button>三</button><button>四</button>"
            "<ul><li>甲</li><li>乙</li><li>丙</li><li>丁</li></ul></main></body></html>");
        LifecycleCancelCtx cc = {
            .owner = a, .doc = doc, .mutate_target = NULL,
            .calls = 0, .trigger_on = on, .mode = CB_MODE_REENTER_ONLY, .triggered = false
        };
        AsterA11yOptions opt;
        aster_a11y_options_init(&opt);
        opt.should_cancel = lifecycle_cancel_hook;
        opt.cancel_context = &cc;
        AsterA11yTree *tree = NULL;
        AsterA11yStats st = { 0 };
        OK(aster_a11y_export(doc, &opt, &tree, &st));
        CHECK(cc.triggered && tree != NULL && st.status == ASTER_OK);
        verify_tree_invariants(tree);
        CHECK(find_node(tree, ASTER_A11Y_ROLE_HEADING, "重入测试") != NULL);
        aster_a11y_tree_destroy(tree);
        OK(aster_document_destroy(doc));
        OK(aster_destroy(a));
        CHECK(!mem.bytes && !mem.blocks);
    }

    /* 11d: Mid-traversal DOM mutation inside should_cancel aborts safely with ASTER_BUSY,
     * leaves zero leaks, and allows a fresh subsequent export. */
    for (uint32_t on = 1u; on <= 2u; ++on) {
        TestMemory mem = { 0 };
        Aster *a = test_instance(&mem);
        AsterDocument *doc = NULL;
        OK(aster_document_create(a, &doc));
        parse_html(doc,
            "<!doctype html><html><head><title>变更测试</title></head><body>"
            "<main><button id='m'>原名</button>"
            "<p>甲</p><p>乙</p><p>丙</p><p>丁</p><p>戊</p><p>己</p><p>庚</p><p>辛</p>"
            "</main></body></html>");
        AsterNode *btn = NULL;
        for (AsterNode *n = doc->root; n; n = dom_subtree_next(n, doc->root)) {
            if (dom_is(n, "button")) { btn = n; break; }
        }
        CHECK(btn != NULL);

        LifecycleCancelCtx cc = {
            .owner = a, .doc = doc, .mutate_target = btn,
            .calls = 0, .trigger_on = on, .mode = CB_MODE_MUTATE_DOM, .triggered = false
        };
        AsterA11yOptions opt;
        aster_a11y_options_init(&opt);
        opt.should_cancel = lifecycle_cancel_hook;
        opt.cancel_context = &cc;
        AsterA11yTree *tree = NULL;
        AsterA11yStats st = { 0 };
        CHECK(aster_a11y_export(doc, &opt, &tree, &st) == ASTER_BUSY);
        CHECK(cc.triggered && tree == NULL && st.status == ASTER_BUSY);

        /* Document stays intact; subsequent export sees the mutated label. */
        OK(aster_a11y_export(doc, NULL, &tree, &st));
        CHECK(tree != NULL && find_node(tree, ASTER_A11Y_ROLE_BUTTON, "回调修改后") != NULL);
        aster_a11y_tree_destroy(tree);
        OK(aster_document_destroy(doc));
        OK(aster_destroy(a));
        CHECK(!mem.bytes && !mem.blocks);
    }
}

int main(void)
{
    test_representative_page();
    test_forms_and_controls();
    test_aria_and_visibility();
    test_cycles_and_deduplication();
    test_password_and_sensitive_redaction();
    test_shadow_dom_and_slots();
    test_dynamic_updates_and_modal();
    test_view_bridge_focus_bounds_and_busy();
    test_limits_truncation_cancellation_and_errors();
    test_oom_fault_injection();
    test_cancel_callback_lifecycle_and_reentrancy();
    puts("PASS: Aster accessibility semantic tree export (11 suites)");
    return 0;
}
