/* Aster | A S T E R | Host-oriented structured accessibility semantic tree | 2026-12-16
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com */
#ifndef ASTER_ACCESSIBILITY_H
#define ASTER_ACCESSIBILITY_H
#include "document.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct AsterA11yTree AsterA11yTree;

#define ASTER_A11Y_NO_NODE UINT32_MAX

typedef enum {
    ASTER_A11Y_ROLE_NONE = 0,
    ASTER_A11Y_ROLE_ROOT_WEB_AREA,
    ASTER_A11Y_ROLE_DOCUMENT,
    ASTER_A11Y_ROLE_GENERIC,
    ASTER_A11Y_ROLE_GROUP,
    ASTER_A11Y_ROLE_PARAGRAPH,
    ASTER_A11Y_ROLE_HEADING,
    ASTER_A11Y_ROLE_STATIC_TEXT,
    ASTER_A11Y_ROLE_IMAGE,
    ASTER_A11Y_ROLE_FIGURE,
    ASTER_A11Y_ROLE_BLOCKQUOTE,
    ASTER_A11Y_ROLE_SEPARATOR,
    ASTER_A11Y_ROLE_LIST,
    ASTER_A11Y_ROLE_LIST_ITEM,
    ASTER_A11Y_ROLE_DESCRIPTION_LIST,
    ASTER_A11Y_ROLE_TERM,
    ASTER_A11Y_ROLE_DEFINITION,
    ASTER_A11Y_ROLE_TABLE,
    ASTER_A11Y_ROLE_ROW,
    ASTER_A11Y_ROLE_COLUMN_HEADER,
    ASTER_A11Y_ROLE_ROW_HEADER,
    ASTER_A11Y_ROLE_CELL,
    ASTER_A11Y_ROLE_GRID,
    ASTER_A11Y_ROLE_GRID_CELL,
    ASTER_A11Y_ROLE_CAPTION,
    ASTER_A11Y_ROLE_BANNER,
    ASTER_A11Y_ROLE_NAVIGATION,
    ASTER_A11Y_ROLE_MAIN,
    ASTER_A11Y_ROLE_COMPLEMENTARY,
    ASTER_A11Y_ROLE_CONTENT_INFO,
    ASTER_A11Y_ROLE_REGION,
    ASTER_A11Y_ROLE_ARTICLE,
    ASTER_A11Y_ROLE_FORM,
    ASTER_A11Y_ROLE_SEARCH,
    ASTER_A11Y_ROLE_LINK,
    ASTER_A11Y_ROLE_BUTTON,
    ASTER_A11Y_ROLE_CHECKBOX,
    ASTER_A11Y_ROLE_RADIO,
    ASTER_A11Y_ROLE_RADIO_GROUP,
    ASTER_A11Y_ROLE_SWITCH,
    ASTER_A11Y_ROLE_TEXTBOX,
    ASTER_A11Y_ROLE_SEARCHBOX,
    ASTER_A11Y_ROLE_SPINBUTTON,
    ASTER_A11Y_ROLE_SLIDER,
    ASTER_A11Y_ROLE_COMBOBOX,
    ASTER_A11Y_ROLE_LISTBOX,
    ASTER_A11Y_ROLE_OPTION,
    ASTER_A11Y_ROLE_PROGRESSBAR,
    ASTER_A11Y_ROLE_METER,
    ASTER_A11Y_ROLE_STATUS,
    ASTER_A11Y_ROLE_ALERT,
    ASTER_A11Y_ROLE_ALERT_DIALOG,
    ASTER_A11Y_ROLE_DIALOG,
    ASTER_A11Y_ROLE_TAB_LIST,
    ASTER_A11Y_ROLE_TAB,
    ASTER_A11Y_ROLE_TAB_PANEL,
    ASTER_A11Y_ROLE_MENU,
    ASTER_A11Y_ROLE_MENU_BAR,
    ASTER_A11Y_ROLE_MENU_ITEM,
    ASTER_A11Y_ROLE_MENU_ITEM_CHECKBOX,
    ASTER_A11Y_ROLE_MENU_ITEM_RADIO,
    ASTER_A11Y_ROLE_TREE,
    ASTER_A11Y_ROLE_TREE_ITEM,
    ASTER_A11Y_ROLE_TOOLTIP,
    ASTER_A11Y_ROLE_TOOLBAR,
    ASTER_A11Y_ROLE_LABEL
} AsterA11yRole;

typedef enum {
    ASTER_A11Y_TRISTATE_NONE = 0,
    ASTER_A11Y_TRISTATE_FALSE = 1,
    ASTER_A11Y_TRISTATE_TRUE = 2,
    ASTER_A11Y_TRISTATE_MIXED = 3
} AsterA11yTristate;

typedef enum {
    ASTER_A11Y_LIVE_OFF = 0,
    ASTER_A11Y_LIVE_POLITE = 1,
    ASTER_A11Y_LIVE_ASSERTIVE = 2
} AsterA11yLive;

typedef enum {
    ASTER_A11Y_ORIENTATION_NONE = 0,
    ASTER_A11Y_ORIENTATION_HORIZONTAL = 1,
    ASTER_A11Y_ORIENTATION_VERTICAL = 2
} AsterA11yOrientation;

typedef enum {
    ASTER_A11Y_CURRENT_NONE = 0,
    ASTER_A11Y_CURRENT_TRUE = 1,
    ASTER_A11Y_CURRENT_PAGE = 2,
    ASTER_A11Y_CURRENT_STEP = 3,
    ASTER_A11Y_CURRENT_LOCATION = 4,
    ASTER_A11Y_CURRENT_DATE = 5,
    ASTER_A11Y_CURRENT_TIME = 6
} AsterA11yCurrent;

typedef enum {
    ASTER_A11Y_NAME_NONE = 0,
    ASTER_A11Y_NAME_ARIA_LABELLEDBY = 1,
    ASTER_A11Y_NAME_ARIA_LABEL = 2,
    ASTER_A11Y_NAME_HOST_LABEL = 3,
    ASTER_A11Y_NAME_ALT = 4,
    ASTER_A11Y_NAME_VALUE = 5,
    ASTER_A11Y_NAME_CONTENTS = 6,
    ASTER_A11Y_NAME_PLACEHOLDER = 7,
    ASTER_A11Y_NAME_TITLE = 8
} AsterA11yNameSource;

typedef enum {
    ASTER_A11Y_STATE_NONE            = 0,
    ASTER_A11Y_STATE_DISABLED        = 1u << 0,
    ASTER_A11Y_STATE_READONLY        = 1u << 1,
    ASTER_A11Y_STATE_REQUIRED        = 1u << 2,
    ASTER_A11Y_STATE_INVALID         = 1u << 3,
    ASTER_A11Y_STATE_FOCUSED         = 1u << 4,
    ASTER_A11Y_STATE_FOCUSABLE       = 1u << 5,
    ASTER_A11Y_STATE_BUSY            = 1u << 6,
    ASTER_A11Y_STATE_MODAL           = 1u << 7,
    ASTER_A11Y_STATE_MULTILINE       = 1u << 8,
    ASTER_A11Y_STATE_MULTISELECTABLE = 1u << 9,
    ASTER_A11Y_STATE_PROTECTED       = 1u << 10, /* Password or sensitive value withheld. */
    ASTER_A11Y_STATE_EDITABLE        = 1u << 11,
    ASTER_A11Y_STATE_HAS_POPUP       = 1u << 12,
    ASTER_A11Y_STATE_EXPLICIT_ROLE   = 1u << 13, /* Role came from ARIA role attribute. */
    ASTER_A11Y_STATE_HAS_BOUNDS      = 1u << 14  /* bounds populated from attached view. */
} AsterA11yStateFlags;

typedef enum {
    ASTER_A11Y_LIMIT_TRUNCATE = 0, /* Stop cleanly at bounds and return OK with truncated=true. */
    ASTER_A11Y_LIMIT_FAIL     = 1  /* Abort with ASTER_LIMIT and *out=NULL when a bound is hit. */
} AsterA11yLimitPolicy;

typedef enum {
    ASTER_A11Y_TRUNC_NONE       = 0,
    ASTER_A11Y_TRUNC_NODES      = 1u << 0,
    ASTER_A11Y_TRUNC_DEPTH      = 1u << 1,
    ASTER_A11Y_TRUNC_BYTES      = 1u << 2,
    ASTER_A11Y_TRUNC_TEXT       = 1u << 3,
    ASTER_A11Y_TRUNC_DOM_VISITS = 1u << 4,
    ASTER_A11Y_TRUNC_REF_LIMIT  = 1u << 5
} AsterA11yTruncationFlags;

/* Optional owner-thread cooperative cancellation hook. Returning true aborts
 * export cleanly with ASTER_CANCELLED and releases all temporary allocations.
 *
 * Callback contract (both initial and subsequent invocations):
 *  - Runs while the runtime callback guard is active and this document export
 *    is marked busy: aster_destroy(), aster_document_destroy(), aster_pump(),
 *    and re-entrant aster_a11y_export() on the same document return ASTER_BUSY.
 *  - Calling aster_close() is allowed; teardown is deferred until export
 *    releases temporary buffers and unwinds, returning ASTER_CLOSED (even if
 *    the callback returned false).
 *  - Mutating the document mid-traversal aborts safely with ASTER_BUSY. */
typedef bool (*AsterA11yCancelCheck)(void *context);

typedef struct {
    double x, y, width, height;
} AsterA11yRect;

/* All limits use conservative defaults when zero. Per-export max_bytes caps
 * both the returned snapshot and temporary export buffers within the instance
 * memory budget (AsterConfig.memory_limit still applies). */
typedef struct {
    uint32_t max_nodes;          /* Zero selects 4096. */
    uint32_t max_depth;          /* Zero selects 64. */
    uint32_t max_dom_visits;     /* Zero selects 32768. */
    size_t max_bytes;            /* Zero selects 256 KiB. */
    size_t max_text_bytes;       /* Zero selects 1024 bytes per string field. */
    AsterA11yLimitPolicy limit_policy;
    bool include_bounds;         /* Query attached view bounds when available. */
    AsterA11yCancelCheck should_cancel;
    void *cancel_context;
} AsterA11yOptions;

/* Export summary. Always written when stats != NULL, including on failure,
 * truncation, budget exhaustion, or cancellation. */
typedef struct {
    AsterStatus status;
    bool truncated;
    uint32_t truncation_flags;   /* Bitmask of AsterA11yTruncationFlags. */
    uint32_t node_count;
    uint32_t dom_visited;
    uint32_t omitted_nodes;
    uint32_t max_depth_reached;
    size_t snapshot_bytes;       /* Retained heap bytes owned by AsterA11yTree. */
    size_t peak_bytes;           /* Peak heap bytes used during export. */
    uint64_t document_revision;  /* Document revision captured at export time. */
} AsterA11yStats;

/* Immutable snapshot node. Nodes are stored in preorder reading order
 * (0 .. node_count - 1). String views point into the owning AsterA11yTree
 * and remain valid until aster_a11y_tree_destroy(). */
typedef struct {
    uint32_t index;
    uint32_t parent;
    uint32_t first_child;
    uint32_t next_sibling;
    uint32_t child_count;
    uint32_t depth;
    AsterA11yRole role;
    AsterA11yNameSource name_source;
    uint32_t states;             /* Bitmask of AsterA11yStateFlags. */
    AsterA11yTristate checked;
    AsterA11yTristate pressed;
    AsterA11yTristate expanded;
    AsterA11yTristate selected;
    AsterA11yLive live;
    AsterA11yOrientation orientation;
    AsterA11yCurrent current;
    uint8_t heading_level;       /* 1..255 for headings; 0 otherwise. */
    bool has_value_min, has_value_max, has_value_now;
    double value_min, value_max, value_now;
    AsterStringView name;
    AsterStringView description;
    AsterStringView value;       /* Always empty when ASTER_A11Y_STATE_PROTECTED is set. */
    AsterStringView tag;
    AsterStringView role_description;
    AsterA11yRect bounds;
} AsterA11yNode;

void aster_a11y_options_init(AsterA11yOptions *options);

/* Build an immutable accessibility semantic tree snapshot from the document's
 * current DOM, Shadow DOM/slots, computed CSS visibility, and control state.
 * Call again after page mutations to obtain an updated snapshot.
 *
 * Ownership & lifetime:
 *  - Caller owns *out and must release it with aster_a11y_tree_destroy()
 *    before aster_destroy(instance).
 *  - The snapshot does not retain DOM nodes or CSS styles; mutating or
 *    destroying the document after export does not invalidate *out.
 *  - Calling aster_close(instance) outside an active callback/pump immediately
 *    destroys all documents owned by that instance; callers must not pass a
 *    freed AsterDocument handle to aster_a11y_export() or
 *    aster_document_destroy() afterwards.
 *
 * Error contract:
 *  - ASTER_INVALID: document or out is NULL.
 *  - ASTER_CLOSED: instance close is pending (e.g. inside a pump/callback or
 *    requested by should_cancel) or document is being destroyed.
 *  - ASTER_BUSY: re-entrant export, style/view flush in progress, or the
 *    document was mutated during a mid-traversal should_cancel callback.
 *  - ASTER_NOMEM: allocator failure or instance memory_limit exhausted.
 *  - ASTER_LIMIT: per-export limit exceeded under ASTER_A11Y_LIMIT_FAIL, or
 *    max_bytes is too small to hold the snapshot header/root itself.
 *  - ASTER_CANCELLED: options->should_cancel returned true without closing. */
AsterStatus aster_a11y_export(AsterDocument *document,
                              const AsterA11yOptions *options,
                              AsterA11yTree **out,
                              AsterA11yStats *stats);

void aster_a11y_tree_destroy(AsterA11yTree *tree);

size_t aster_a11y_tree_node_count(const AsterA11yTree *tree);
const AsterA11yNode *aster_a11y_tree_node(const AsterA11yTree *tree, uint32_t index);
AsterA11yStats aster_a11y_tree_stats(const AsterA11yTree *tree);

const char *aster_a11y_role_name(AsterA11yRole role);
const char *aster_a11y_tristate_name(AsterA11yTristate state);
const char *aster_a11y_name_source_name(AsterA11yNameSource source);

#ifdef __cplusplus
}
#endif
#endif
