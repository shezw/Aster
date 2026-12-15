/* Aster | A S T E R | WAI-ARIA & HTML-AAM role mapping | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#include "a11y_internal.h"

typedef struct {
    const char *token;
    AsterA11yRole role;
} AriaRoleEntry;

static const AriaRoleEntry aria_role_table[] = {
    { "alert",            ASTER_A11Y_ROLE_ALERT },
    { "alertdialog",      ASTER_A11Y_ROLE_ALERT_DIALOG },
    { "article",          ASTER_A11Y_ROLE_ARTICLE },
    { "banner",           ASTER_A11Y_ROLE_BANNER },
    { "blockquote",       ASTER_A11Y_ROLE_BLOCKQUOTE },
    { "button",           ASTER_A11Y_ROLE_BUTTON },
    { "caption",          ASTER_A11Y_ROLE_CAPTION },
    { "cell",             ASTER_A11Y_ROLE_CELL },
    { "checkbox",         ASTER_A11Y_ROLE_CHECKBOX },
    { "columnheader",     ASTER_A11Y_ROLE_COLUMN_HEADER },
    { "combobox",         ASTER_A11Y_ROLE_COMBOBOX },
    { "complementary",    ASTER_A11Y_ROLE_COMPLEMENTARY },
    { "contentinfo",      ASTER_A11Y_ROLE_CONTENT_INFO },
    { "definition",       ASTER_A11Y_ROLE_DEFINITION },
    { "dialog",           ASTER_A11Y_ROLE_DIALOG },
    { "document",         ASTER_A11Y_ROLE_DOCUMENT },
    { "figure",           ASTER_A11Y_ROLE_FIGURE },
    { "form",             ASTER_A11Y_ROLE_FORM },
    { "generic",          ASTER_A11Y_ROLE_GENERIC },
    { "grid",             ASTER_A11Y_ROLE_GRID },
    { "gridcell",         ASTER_A11Y_ROLE_GRID_CELL },
    { "group",            ASTER_A11Y_ROLE_GROUP },
    { "heading",          ASTER_A11Y_ROLE_HEADING },
    { "img",              ASTER_A11Y_ROLE_IMAGE },
    { "image",            ASTER_A11Y_ROLE_IMAGE },
    { "link",             ASTER_A11Y_ROLE_LINK },
    { "list",             ASTER_A11Y_ROLE_LIST },
    { "listbox",          ASTER_A11Y_ROLE_LISTBOX },
    { "listitem",         ASTER_A11Y_ROLE_LIST_ITEM },
    { "main",             ASTER_A11Y_ROLE_MAIN },
    { "menu",             ASTER_A11Y_ROLE_MENU },
    { "menubar",          ASTER_A11Y_ROLE_MENU_BAR },
    { "menuitem",         ASTER_A11Y_ROLE_MENU_ITEM },
    { "menuitemcheckbox", ASTER_A11Y_ROLE_MENU_ITEM_CHECKBOX },
    { "menuitemradio",    ASTER_A11Y_ROLE_MENU_ITEM_RADIO },
    { "meter",            ASTER_A11Y_ROLE_METER },
    { "navigation",       ASTER_A11Y_ROLE_NAVIGATION },
    { "option",           ASTER_A11Y_ROLE_OPTION },
    { "paragraph",        ASTER_A11Y_ROLE_PARAGRAPH },
    { "progressbar",      ASTER_A11Y_ROLE_PROGRESSBAR },
    { "radio",            ASTER_A11Y_ROLE_RADIO },
    { "radiogroup",       ASTER_A11Y_ROLE_RADIO_GROUP },
    { "region",           ASTER_A11Y_ROLE_REGION },
    { "row",              ASTER_A11Y_ROLE_ROW },
    { "rowheader",        ASTER_A11Y_ROLE_ROW_HEADER },
    { "search",           ASTER_A11Y_ROLE_SEARCH },
    { "searchbox",        ASTER_A11Y_ROLE_SEARCHBOX },
    { "separator",        ASTER_A11Y_ROLE_SEPARATOR },
    { "slider",           ASTER_A11Y_ROLE_SLIDER },
    { "spinbutton",       ASTER_A11Y_ROLE_SPINBUTTON },
    { "status",           ASTER_A11Y_ROLE_STATUS },
    { "switch",           ASTER_A11Y_ROLE_SWITCH },
    { "tab",              ASTER_A11Y_ROLE_TAB },
    { "table",            ASTER_A11Y_ROLE_TABLE },
    { "tablist",          ASTER_A11Y_ROLE_TAB_LIST },
    { "tabpanel",         ASTER_A11Y_ROLE_TAB_PANEL },
    { "term",             ASTER_A11Y_ROLE_TERM },
    { "textbox",          ASTER_A11Y_ROLE_TEXTBOX },
    { "toolbar",          ASTER_A11Y_ROLE_TOOLBAR },
    { "tooltip",          ASTER_A11Y_ROLE_TOOLTIP },
    { "tree",             ASTER_A11Y_ROLE_TREE },
    { "treeitem",         ASTER_A11Y_ROLE_TREE_ITEM }
};

const char *aster_a11y_role_name(AsterA11yRole role)
{
    switch (role) {
    case ASTER_A11Y_ROLE_NONE:             return "none";
    case ASTER_A11Y_ROLE_ROOT_WEB_AREA:    return "rootWebArea";
    case ASTER_A11Y_ROLE_DOCUMENT:         return "document";
    case ASTER_A11Y_ROLE_GENERIC:          return "generic";
    case ASTER_A11Y_ROLE_GROUP:            return "group";
    case ASTER_A11Y_ROLE_PARAGRAPH:        return "paragraph";
    case ASTER_A11Y_ROLE_HEADING:          return "heading";
    case ASTER_A11Y_ROLE_STATIC_TEXT:      return "staticText";
    case ASTER_A11Y_ROLE_IMAGE:            return "image";
    case ASTER_A11Y_ROLE_FIGURE:           return "figure";
    case ASTER_A11Y_ROLE_BLOCKQUOTE:       return "blockquote";
    case ASTER_A11Y_ROLE_SEPARATOR:        return "separator";
    case ASTER_A11Y_ROLE_LIST:             return "list";
    case ASTER_A11Y_ROLE_LIST_ITEM:        return "listitem";
    case ASTER_A11Y_ROLE_DESCRIPTION_LIST: return "descriptionList";
    case ASTER_A11Y_ROLE_TERM:             return "term";
    case ASTER_A11Y_ROLE_DEFINITION:       return "definition";
    case ASTER_A11Y_ROLE_TABLE:            return "table";
    case ASTER_A11Y_ROLE_ROW:              return "row";
    case ASTER_A11Y_ROLE_COLUMN_HEADER:    return "columnheader";
    case ASTER_A11Y_ROLE_ROW_HEADER:       return "rowheader";
    case ASTER_A11Y_ROLE_CELL:             return "cell";
    case ASTER_A11Y_ROLE_GRID:             return "grid";
    case ASTER_A11Y_ROLE_GRID_CELL:        return "gridcell";
    case ASTER_A11Y_ROLE_CAPTION:          return "caption";
    case ASTER_A11Y_ROLE_BANNER:           return "banner";
    case ASTER_A11Y_ROLE_NAVIGATION:       return "navigation";
    case ASTER_A11Y_ROLE_MAIN:             return "main";
    case ASTER_A11Y_ROLE_COMPLEMENTARY:    return "complementary";
    case ASTER_A11Y_ROLE_CONTENT_INFO:     return "contentinfo";
    case ASTER_A11Y_ROLE_REGION:           return "region";
    case ASTER_A11Y_ROLE_ARTICLE:          return "article";
    case ASTER_A11Y_ROLE_FORM:             return "form";
    case ASTER_A11Y_ROLE_SEARCH:           return "search";
    case ASTER_A11Y_ROLE_LINK:             return "link";
    case ASTER_A11Y_ROLE_BUTTON:           return "button";
    case ASTER_A11Y_ROLE_CHECKBOX:         return "checkbox";
    case ASTER_A11Y_ROLE_RADIO:            return "radio";
    case ASTER_A11Y_ROLE_RADIO_GROUP:      return "radiogroup";
    case ASTER_A11Y_ROLE_SWITCH:           return "switch";
    case ASTER_A11Y_ROLE_TEXTBOX:          return "textbox";
    case ASTER_A11Y_ROLE_SEARCHBOX:        return "searchbox";
    case ASTER_A11Y_ROLE_SPINBUTTON:       return "spinbutton";
    case ASTER_A11Y_ROLE_SLIDER:           return "slider";
    case ASTER_A11Y_ROLE_COMBOBOX:         return "combobox";
    case ASTER_A11Y_ROLE_LISTBOX:          return "listbox";
    case ASTER_A11Y_ROLE_OPTION:           return "option";
    case ASTER_A11Y_ROLE_PROGRESSBAR:      return "progressbar";
    case ASTER_A11Y_ROLE_METER:            return "meter";
    case ASTER_A11Y_ROLE_STATUS:           return "status";
    case ASTER_A11Y_ROLE_ALERT:            return "alert";
    case ASTER_A11Y_ROLE_ALERT_DIALOG:     return "alertdialog";
    case ASTER_A11Y_ROLE_DIALOG:           return "dialog";
    case ASTER_A11Y_ROLE_TAB_LIST:         return "tablist";
    case ASTER_A11Y_ROLE_TAB:              return "tab";
    case ASTER_A11Y_ROLE_TAB_PANEL:        return "tabpanel";
    case ASTER_A11Y_ROLE_MENU:             return "menu";
    case ASTER_A11Y_ROLE_MENU_BAR:         return "menubar";
    case ASTER_A11Y_ROLE_MENU_ITEM:        return "menuitem";
    case ASTER_A11Y_ROLE_MENU_ITEM_CHECKBOX: return "menuitemcheckbox";
    case ASTER_A11Y_ROLE_MENU_ITEM_RADIO:  return "menuitemradio";
    case ASTER_A11Y_ROLE_TREE:             return "tree";
    case ASTER_A11Y_ROLE_TREE_ITEM:        return "treeitem";
    case ASTER_A11Y_ROLE_TOOLTIP:          return "tooltip";
    case ASTER_A11Y_ROLE_TOOLBAR:          return "toolbar";
    case ASTER_A11Y_ROLE_LABEL:            return "label";
    }
    return "none";
}

const char *aster_a11y_tristate_name(AsterA11yTristate state)
{
    switch (state) {
    case ASTER_A11Y_TRISTATE_NONE:  return "none";
    case ASTER_A11Y_TRISTATE_FALSE: return "false";
    case ASTER_A11Y_TRISTATE_TRUE:  return "true";
    case ASTER_A11Y_TRISTATE_MIXED: return "mixed";
    }
    return "none";
}

const char *aster_a11y_name_source_name(AsterA11yNameSource source)
{
    switch (source) {
    case ASTER_A11Y_NAME_NONE:            return "none";
    case ASTER_A11Y_NAME_ARIA_LABELLEDBY: return "aria-labelledby";
    case ASTER_A11Y_NAME_ARIA_LABEL:      return "aria-label";
    case ASTER_A11Y_NAME_HOST_LABEL:      return "host-label";
    case ASTER_A11Y_NAME_ALT:             return "alt";
    case ASTER_A11Y_NAME_VALUE:           return "value";
    case ASTER_A11Y_NAME_CONTENTS:        return "contents";
    case ASTER_A11Y_NAME_PLACEHOLDER:     return "placeholder";
    case ASTER_A11Y_NAME_TITLE:           return "title";
    }
    return "none";
}

unsigned a11y_role_flags(AsterA11yRole role)
{
    switch (role) {
    case ASTER_A11Y_ROLE_BUTTON:
        return A11Y_RF_NAME_FROM_CONTENT | A11Y_RF_PRESENTATIONAL_CHILDREN | A11Y_RF_INTERACTIVE;
    case ASTER_A11Y_ROLE_LINK:
        return A11Y_RF_NAME_FROM_CONTENT | A11Y_RF_INTERACTIVE;
    case ASTER_A11Y_ROLE_HEADING:
    case ASTER_A11Y_ROLE_CELL:
    case ASTER_A11Y_ROLE_COLUMN_HEADER:
    case ASTER_A11Y_ROLE_ROW_HEADER:
    case ASTER_A11Y_ROLE_GRID_CELL:
    case ASTER_A11Y_ROLE_LABEL:
    case ASTER_A11Y_ROLE_CAPTION:
    case ASTER_A11Y_ROLE_TOOLTIP:
        return A11Y_RF_NAME_FROM_CONTENT;
    case ASTER_A11Y_ROLE_CHECKBOX:
    case ASTER_A11Y_ROLE_RADIO:
    case ASTER_A11Y_ROLE_SWITCH:
    case ASTER_A11Y_ROLE_MENU_ITEM_CHECKBOX:
    case ASTER_A11Y_ROLE_MENU_ITEM_RADIO:
        return A11Y_RF_NAME_FROM_CONTENT | A11Y_RF_PRESENTATIONAL_CHILDREN |
               A11Y_RF_CHECKABLE | A11Y_RF_INTERACTIVE;
    case ASTER_A11Y_ROLE_OPTION:
    case ASTER_A11Y_ROLE_TAB:
        return A11Y_RF_NAME_FROM_CONTENT | A11Y_RF_PRESENTATIONAL_CHILDREN |
               A11Y_RF_SELECTABLE | A11Y_RF_INTERACTIVE;
    case ASTER_A11Y_ROLE_MENU_ITEM:
        return A11Y_RF_NAME_FROM_CONTENT | A11Y_RF_PRESENTATIONAL_CHILDREN | A11Y_RF_INTERACTIVE;
    case ASTER_A11Y_ROLE_TREE_ITEM:
        return A11Y_RF_NAME_FROM_CONTENT | A11Y_RF_SELECTABLE | A11Y_RF_INTERACTIVE;
    case ASTER_A11Y_ROLE_IMAGE:
        return A11Y_RF_PRESENTATIONAL_CHILDREN;
    case ASTER_A11Y_ROLE_SLIDER:
        return A11Y_RF_PRESENTATIONAL_CHILDREN | A11Y_RF_RANGE | A11Y_RF_INTERACTIVE;
    case ASTER_A11Y_ROLE_PROGRESSBAR:
    case ASTER_A11Y_ROLE_METER:
        return A11Y_RF_PRESENTATIONAL_CHILDREN | A11Y_RF_RANGE;
    case ASTER_A11Y_ROLE_SPINBUTTON:
        return A11Y_RF_RANGE | A11Y_RF_INTERACTIVE | A11Y_RF_TEXT_INPUT;
    case ASTER_A11Y_ROLE_TEXTBOX:
    case ASTER_A11Y_ROLE_SEARCHBOX:
    case ASTER_A11Y_ROLE_COMBOBOX:
        return A11Y_RF_INTERACTIVE | A11Y_RF_TEXT_INPUT;
    case ASTER_A11Y_ROLE_LISTBOX:
        return A11Y_RF_INTERACTIVE;
    case ASTER_A11Y_ROLE_ROW:
        return A11Y_RF_SELECTABLE;
    case ASTER_A11Y_ROLE_BANNER:
    case ASTER_A11Y_ROLE_NAVIGATION:
    case ASTER_A11Y_ROLE_MAIN:
    case ASTER_A11Y_ROLE_COMPLEMENTARY:
    case ASTER_A11Y_ROLE_CONTENT_INFO:
    case ASTER_A11Y_ROLE_REGION:
    case ASTER_A11Y_ROLE_FORM:
    case ASTER_A11Y_ROLE_SEARCH:
        return A11Y_RF_LANDMARK;
    default:
        return A11Y_RF_NONE;
    }
}

bool a11y_parse_explicit_role(const AsterNode *node, AsterA11yRole *out_role, bool *out_presentational)
{
    *out_role = ASTER_A11Y_ROLE_NONE;
    *out_presentational = false;
    if (!node || node->type != ASTER_NODE_ELEMENT) return false;
    bool present = false;
    AsterStringView attr = aster_node_attribute(node, "role", &present);
    if (!present || !attr.length) return false;

    /* WAI-ARIA role attribute is a space-separated fallback token list;
     * the first recognized concrete (or presentational) role wins. */
    size_t i = 0;
    while (i < attr.length) {
        while (i < attr.length && html_space((unsigned char)attr.data[i])) ++i;
        size_t start = i;
        while (i < attr.length && !html_space((unsigned char)attr.data[i])) ++i;
        size_t len = i - start;
        if (!len) continue;
        AsterStringView tok = { attr.data + start, len };
        if (a11y_ascii_eq_ci(tok, "presentation") || a11y_ascii_eq_ci(tok, "none")) {
            *out_presentational = true;
            return true;
        }
        for (size_t k = 0; k < sizeof(aria_role_table) / sizeof(aria_role_table[0]); ++k) {
            if (a11y_ascii_eq_ci(tok, aria_role_table[k].token)) {
                *out_role = aria_role_table[k].role;
                return true;
            }
        }
    }
    return false;
}

static bool row_has_td_sibling(const AsterNode *th)
{
    if (!th->parent || !dom_is(th->parent, "tr")) return false;
    for (const AsterNode *c = th->parent->first; c; c = c->next)
        if (dom_is(c, "td")) return true;
    return false;
}

static bool has_header_parent_in_thead(const AsterNode *th)
{
    for (const AsterNode *p = th->parent; p; p = p->parent) {
        if (dom_is(p, "thead")) return true;
        if (dom_is(p, "table") || dom_is(p, "tbody") || dom_is(p, "tfoot")) break;
    }
    return false;
}

static AsterA11yRole implicit_input_role(const AsterNode *node)
{
    DomInputType type = dom_input_type(node);
    switch (type) {
    case DOM_INPUT_CHECKBOX: return ASTER_A11Y_ROLE_CHECKBOX;
    case DOM_INPUT_RADIO:    return ASTER_A11Y_ROLE_RADIO;
    case DOM_INPUT_SUBMIT:
    case DOM_INPUT_RESET:
    case DOM_INPUT_BUTTON:
    case DOM_INPUT_IMAGE:
    case DOM_INPUT_FILE:
    case DOM_INPUT_COLOR:    return ASTER_A11Y_ROLE_BUTTON;
    case DOM_INPUT_RANGE:    return ASTER_A11Y_ROLE_SLIDER;
    case DOM_INPUT_NUMBER:   return ASTER_A11Y_ROLE_SPINBUTTON;
    case DOM_INPUT_SEARCH:   return a11y_has_attr(node, "list") ? ASTER_A11Y_ROLE_COMBOBOX : ASTER_A11Y_ROLE_SEARCHBOX;
    case DOM_INPUT_TEXT:
    case DOM_INPUT_TEL:
    case DOM_INPUT_URL:
    case DOM_INPUT_EMAIL:    return a11y_has_attr(node, "list") ? ASTER_A11Y_ROLE_COMBOBOX : ASTER_A11Y_ROLE_TEXTBOX;
    case DOM_INPUT_PASSWORD:
    case DOM_INPUT_DATE:
    case DOM_INPUT_MONTH:
    case DOM_INPUT_WEEK:
    case DOM_INPUT_TIME:
    case DOM_INPUT_DATETIME:
    case DOM_INPUT_TEXTAREA: return ASTER_A11Y_ROLE_TEXTBOX;
    case DOM_INPUT_HIDDEN:   return ASTER_A11Y_ROLE_NONE;
    }
    return ASTER_A11Y_ROLE_TEXTBOX;
}

static A11yRoleResolution implicit_html_role(const AsterNode *node, bool in_sectioning,
                                             bool focusable, bool has_global_aria,
                                             bool has_accessible_name)
{
    A11yRoleResolution res = { ASTER_A11Y_ROLE_GENERIC, false, false, 0 };
    const char *tag = html_string(&node->name);
    size_t len = node->name.length;

    if (len == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6') {
        res.role = ASTER_A11Y_ROLE_HEADING;
        res.heading_level = (uint8_t)(tag[1] - '0');
        return res;
    }
    if (dom_is(node, "a") || dom_is(node, "area")) {
        res.role = a11y_has_attr(node, "href") ? ASTER_A11Y_ROLE_LINK : ASTER_A11Y_ROLE_GENERIC;
        return res;
    }
    if (dom_is(node, "button")) { res.role = ASTER_A11Y_ROLE_BUTTON; return res; }
    if (dom_is(node, "summary")) {
        res.role = dom_summary_owner(node) ? ASTER_A11Y_ROLE_BUTTON : ASTER_A11Y_ROLE_GENERIC;
        return res;
    }
    if (dom_is(node, "input")) { res.role = implicit_input_role(node); return res; }
    if (dom_is(node, "textarea")) { res.role = ASTER_A11Y_ROLE_TEXTBOX; return res; }
    if (dom_is(node, "select")) {
        res.role = (dom_select_multiple(node) || dom_select_size(node, true) > 1u)
                 ? ASTER_A11Y_ROLE_LISTBOX : ASTER_A11Y_ROLE_COMBOBOX;
        return res;
    }
    if (dom_is(node, "option")) { res.role = ASTER_A11Y_ROLE_OPTION; return res; }
    if (dom_is(node, "optgroup") || dom_is(node, "fieldset") || dom_is(node, "details")) {
        res.role = ASTER_A11Y_ROLE_GROUP;
        return res;
    }
    if (dom_is(node, "img")) {
        bool has_alt = false;
        AsterStringView alt = aster_node_attribute(node, "alt", &has_alt);
        if (has_alt && alt.length == 0 && !focusable && !has_global_aria && !a11y_has_attr(node, "title")) {
            res.role = ASTER_A11Y_ROLE_NONE;
            res.presentational = true;
        } else {
            res.role = ASTER_A11Y_ROLE_IMAGE;
        }
        return res;
    }
    if (dom_is(node, "p"))          { res.role = ASTER_A11Y_ROLE_PARAGRAPH; return res; }
    if (dom_is(node, "nav"))        { res.role = ASTER_A11Y_ROLE_NAVIGATION; return res; }
    if (dom_is(node, "main"))       { res.role = ASTER_A11Y_ROLE_MAIN; return res; }
    if (dom_is(node, "aside"))      { res.role = ASTER_A11Y_ROLE_COMPLEMENTARY; return res; }
    if (dom_is(node, "article"))    { res.role = ASTER_A11Y_ROLE_ARTICLE; return res; }
    if (dom_is(node, "search"))     { res.role = ASTER_A11Y_ROLE_SEARCH; return res; }
    if (dom_is(node, "form"))       { res.role = ASTER_A11Y_ROLE_FORM; return res; }
    if (dom_is(node, "header"))     { res.role = in_sectioning ? ASTER_A11Y_ROLE_GENERIC : ASTER_A11Y_ROLE_BANNER; return res; }
    if (dom_is(node, "footer"))     { res.role = in_sectioning ? ASTER_A11Y_ROLE_GENERIC : ASTER_A11Y_ROLE_CONTENT_INFO; return res; }
    if (dom_is(node, "section"))    { res.role = has_accessible_name ? ASTER_A11Y_ROLE_REGION : ASTER_A11Y_ROLE_GENERIC; return res; }
    if (dom_is(node, "ul") || dom_is(node, "ol") || dom_is(node, "menu")) { res.role = ASTER_A11Y_ROLE_LIST; return res; }
    if (dom_is(node, "li"))         { res.role = ASTER_A11Y_ROLE_LIST_ITEM; return res; }
    if (dom_is(node, "dl"))         { res.role = ASTER_A11Y_ROLE_DESCRIPTION_LIST; return res; }
    if (dom_is(node, "dt") || dom_is(node, "dfn")) { res.role = ASTER_A11Y_ROLE_TERM; return res; }
    if (dom_is(node, "dd"))         { res.role = ASTER_A11Y_ROLE_DEFINITION; return res; }
    if (dom_is(node, "table"))      { res.role = ASTER_A11Y_ROLE_TABLE; return res; }
    if (dom_is(node, "tr"))         { res.role = ASTER_A11Y_ROLE_ROW; return res; }
    if (dom_is(node, "td"))         { res.role = ASTER_A11Y_ROLE_CELL; return res; }
    if (dom_is(node, "th")) {
        if (a11y_attr_eq_ci(node, "scope", "row") || a11y_attr_eq_ci(node, "scope", "rowgroup"))
            res.role = ASTER_A11Y_ROLE_ROW_HEADER;
        else if (a11y_attr_eq_ci(node, "scope", "col") || a11y_attr_eq_ci(node, "scope", "colgroup") || has_header_parent_in_thead(node))
            res.role = ASTER_A11Y_ROLE_COLUMN_HEADER;
        else if (row_has_td_sibling(node))
            res.role = ASTER_A11Y_ROLE_ROW_HEADER;
        else
            res.role = ASTER_A11Y_ROLE_COLUMN_HEADER;
        return res;
    }
    if (dom_is(node, "caption") || dom_is(node, "figcaption")) { res.role = ASTER_A11Y_ROLE_CAPTION; return res; }
    if (dom_is(node, "figure"))     { res.role = ASTER_A11Y_ROLE_FIGURE; return res; }
    if (dom_is(node, "blockquote")) { res.role = ASTER_A11Y_ROLE_BLOCKQUOTE; return res; }
    if (dom_is(node, "hr"))         { res.role = ASTER_A11Y_ROLE_SEPARATOR; return res; }
    if (dom_is(node, "dialog"))     { res.role = ASTER_A11Y_ROLE_DIALOG; return res; }
    if (dom_is(node, "progress"))   { res.role = ASTER_A11Y_ROLE_PROGRESSBAR; return res; }
    if (dom_is(node, "meter"))      { res.role = ASTER_A11Y_ROLE_METER; return res; }
    if (dom_is(node, "output"))     { res.role = ASTER_A11Y_ROLE_STATUS; return res; }
    if (dom_is(node, "label"))      { res.role = ASTER_A11Y_ROLE_LABEL; return res; }
    if (dom_editing_host(node))     { res.role = ASTER_A11Y_ROLE_TEXTBOX; return res; }
    return res;
}

A11yRoleResolution a11y_resolve_role(const AsterNode *node, bool in_sectioning,
                                     bool focusable, bool has_global_aria,
                                     bool has_accessible_name)
{
    A11yRoleResolution res = { ASTER_A11Y_ROLE_GENERIC, false, false, 0 };
    if (!node || node->type != ASTER_NODE_ELEMENT) return res;

    AsterA11yRole explicit_role = ASTER_A11Y_ROLE_NONE;
    bool presentational = false;
    if (a11y_parse_explicit_role(node, &explicit_role, &presentational)) {
        if (presentational) {
            /* WAI-ARIA Presentational Roles Conflict Resolution:
             * ignore role=presentation/none on focusable elements or elements
             * with global ARIA states/properties. */
            if (!focusable && !has_global_aria) {
                res.role = ASTER_A11Y_ROLE_NONE;
                res.explicit_role = true;
                res.presentational = true;
                return res;
            }
        } else if (explicit_role != ASTER_A11Y_ROLE_NONE) {
            res.role = explicit_role;
            res.explicit_role = true;
            if (explicit_role == ASTER_A11Y_ROLE_HEADING) {
                uint8_t lvl = 2; /* ARIA default aria-level for role=heading is 2. */
                AsterStringView raw = aster_node_attribute(node, "aria-level", NULL);
                if (raw.length) (void)a11y_parse_positive_level(raw, &lvl);
                res.heading_level = lvl;
            }
            return res;
        }
    }

    if (node->ns == ASTER_NS_HTML) {
        res = implicit_html_role(node, in_sectioning, focusable, has_global_aria, has_accessible_name);
        if (res.role == ASTER_A11Y_ROLE_HEADING) {
            AsterStringView raw = aster_node_attribute(node, "aria-level", NULL);
            uint8_t lvl = res.heading_level;
            if (raw.length && a11y_parse_positive_level(raw, &lvl)) res.heading_level = lvl;
        }
        return res;
    }

    if (node->ns == ASTER_NS_SVG) {
        if (!strcmp(html_string(&node->name), "svg")) {
            /* Expose <svg> as image when named or focusable; otherwise inspect children. */
            if (has_accessible_name || focusable || has_global_aria)
                res.role = ASTER_A11Y_ROLE_IMAGE;
            else
                res.role = ASTER_A11Y_ROLE_GENERIC;
        }
        return res;
    }

    return res;
}
