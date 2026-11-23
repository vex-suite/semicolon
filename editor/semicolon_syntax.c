#include "vex.h"
#include "editor/semicolon_syntax.h"
#include "adapters/c/c23_highlights.h"
#include "re/primitive/vex-string.h"
#include "nio/semicolon_memory.h"
#include "re/type/re_type.h"
#include <string.h>

;;DEFINITION
/** SemicolonSyntax is the R6 consumer bridge between Language's conservative C23
 * highlight pass and Determinant pens. It copies editor rows into one immutable
 * normalized snapshot so multiline comments are classified as a document, never
 * independent lines. Only cold document replacement analyses/allocates. Hot byte
 * projections binary search Language's ordered spans; scroll and caret movement
 * need no new analysis. Palette choices belong here, not inside either R3 owner.
 * Language's function/type/variable/macro and preprocessor-directive distinction,
 * including the string-role header path after #include, is a local lexical
 * heuristic, not parsing, diagnostics or symbol resolution. */

;;OVERVIEW
/** ============================================================================
 * CLASS: SemicolonSyntax (editor/semicolon_syntax.c)
 * STRUCT FIELDS (Mirroring this opaque class)
 *   utf8 *source                  owned immutable normalized source
 *   bytes length                 source bytes, excluding NUL
 *   bytes *starts                owned line-start offsets plus end sentinel
 *   bytes lineCount              initialized row count
 *   C23Highlights *highlights     owned ordered Language semantic-ish spans
 *   TerminalPen pens[SYNTAX_ROLE_IDENTIFIER + 1u] current role palette
 *   bytes refusals               storage refusals in this owner's lifetime
 * FUNCTION REGISTRY
 *   SemicolonSyntax *SemicolonSyntax_0(), SemicolonSyntax(), zero()
 *   fn SemicolonSyntax_free(SemicolonSyntax *self)
 *   bool SemicolonSyntax_setLines(self,string const *lines,
 *                                const bytes *lengths,bytes count)
 *   bool SemicolonSyntax_acceptsPath(string path)
 *   bool SemicolonSyntax_setPen(self,SyntaxRole role,TerminalPen pen)
 *   TerminalPen SemicolonSyntax_getPen(const self,SyntaxRole role)
 *   TerminalPen SemicolonSyntax_penAt(const self,bytes line,bytes byte)
 *   bytes SemicolonSyntax_getLineCount/getSpanCount/exhaustionCount(const self)
 *   TerminalProjection SemicolonSyntax_toString/toStringStruct(const self)
 * PRIVATE FUNCTIONS
 *   refuse(self,request)           report first storage refusal; count every one
 * CONTRACT
 *   External serialization; no borrowed input survives setLines. Configuration
 *   and failed replacement preserve all previously admitted bytes and colors.
 *   Counts/owned geometry change only through admission/lifecycle, not setters
 *   that forge initialized storage (Conflict Triage Law managed accessor seam).
 *   No public source projection: terminal controls remain the host's sanitized
 *   glyphs. INVALID and unclassified bytes use ordinary text, not error styling.
 *   Capacity is growable with checked arithmetic; refusal count resets on new
 *   construction, not successful replacement. Null queries return safe defaults.
 * ============================================================================ */

struct SemicolonSyntax {
    utf8 *source;
    bytes length;
    bytes *starts;
    bytes lineCount;
    C23Highlights *highlights;
    TerminalPen pens[SYNTAX_ROLE_IDENTIFIER + 1u];
    bytes refusals;
};

;;GETTER
static inline utf8 *SemicolonSyntax_source(const SemicolonSyntax *self)
{
    return (*self).source;
}
;;SETTER
static inline fn SemicolonSyntax_setSource(SemicolonSyntax *self, utf8 *v)
{
    (*self).source = v;
}
;;GETTER
static inline bytes SemicolonSyntax_length(const SemicolonSyntax *self)
{
    return (*self).length;
}
;;SETTER
static inline fn SemicolonSyntax_setLength(SemicolonSyntax *self, bytes v)
{
    (*self).length = v;
}
;;GETTER
static inline bytes *SemicolonSyntax_starts(const SemicolonSyntax *self)
{
    return (*self).starts;
}
;;SETTER
static inline fn SemicolonSyntax_setStarts(SemicolonSyntax *self, bytes *v)
{
    (*self).starts = v;
}
;;GETTER
static inline bytes SemicolonSyntax_lineCount(const SemicolonSyntax *self)
{
    return (*self).lineCount;
}
;;SETTER
static inline fn SemicolonSyntax_setLineCount(SemicolonSyntax *self, bytes v)
{
    (*self).lineCount = v;
}
;;GETTER
static inline C23Highlights *SemicolonSyntax_highlights(const SemicolonSyntax *self)
{
    return (*self).highlights;
}
;;SETTER
static inline fn SemicolonSyntax_setHighlights(SemicolonSyntax *self, C23Highlights *v)
{
    (*self).highlights = v;
}
;;GETTER
static inline TerminalPen *SemicolonSyntax_pensMut(SemicolonSyntax *self)
{
    return (*self).pens;
}
;;GETTER
static inline const TerminalPen *SemicolonSyntax_pens(const SemicolonSyntax *self)
{
    return (*self).pens;
}
;;GETTER
static inline bytes SemicolonSyntax_refusals(const SemicolonSyntax *self)
{
    return (*self).refusals;
}
;;SETTER
static inline fn SemicolonSyntax_setRefusals(SemicolonSyntax *self, bytes v)
{
    (*self).refusals = v;
}

/** Defaults initialize configurable pens, never override a consumer's current pen. */
#define SYNTAX_TEXT_DEFAULT TERMINAL_RGB(0xF0, 0xF0, 0xF0)
#define SYNTAX_KEYWORD_DEFAULT TERMINAL_RGB(0x00, 0x80, 0x00)
#define SYNTAX_TYPE_DEFAULT TERMINAL_RGB(0x4E, 0xC9, 0xB0)
#define SYNTAX_FUNCTION_DEFAULT TERMINAL_RGB(0x4F, 0xC1, 0xFF)
#define SYNTAX_VARIABLE_DEFAULT TERMINAL_RGB(0x9C, 0xDC, 0xFE)
#define SYNTAX_MACRO_DEFAULT TERMINAL_RGB(0xDC, 0xDC, 0xAA)
#define SYNTAX_LITERAL_DEFAULT TERMINAL_RGB(0xA0, 0xF5, 0xA0)
#define SYNTAX_COMMENT_DEFAULT TERMINAL_RGB(0x80, 0x80, 0x80)
#define SYNTAX_DOC_COMMENT_DEFAULT TERMINAL_RGB(0x6A, 0x99, 0x55)

static bool refuse(SemicolonSyntax *self, bytes request) {
    if (SemicolonSyntax_refusals(self) == 0u)
        THROW("SemicolonSyntax storage refused: request %zu bytes; allocation/extent bound reached", request);
    if (SemicolonSyntax_refusals(self) != SIZE_MAX)
        SemicolonSyntax_setRefusals(self, SemicolonSyntax_refusals(self) + 1u);
    return false;
}

SemicolonSyntax *SemicolonSyntax_0() {
    SemicolonSyntax *self = (SemicolonSyntax*) MemoryArena_alloc(Semicolon_arena(), TYPE_BYTE_ARRAY, sizeof(*self));
    if (self == nullptr) {
        THROW("SemicolonSyntax owner allocation refused: request %zu bytes", sizeof *self);
        return nullptr;
    }
    memset(self, 0, sizeof(*self));
    TerminalPen *pens = SemicolonSyntax_pensMut(self);
    for (bytes role = 0u; role <= SYNTAX_ROLE_IDENTIFIER; ++role)
        pens[role] = TerminalPen(TERMINAL_STYLE_NONE, SYNTAX_TEXT_DEFAULT);
    pens[SYNTAX_ROLE_KEYWORD] = TerminalPen(0u, SYNTAX_KEYWORD_DEFAULT);
    pens[SYNTAX_ROLE_TYPE] = TerminalPen(0u, SYNTAX_TYPE_DEFAULT);
    pens[SYNTAX_ROLE_TYPE_PARAMETER] = pens[SYNTAX_ROLE_TYPE];
    pens[SYNTAX_ROLE_TYPE_ARGUMENT] = pens[SYNTAX_ROLE_TYPE];
    pens[SYNTAX_ROLE_FUNCTION] = TerminalPen(0u, SYNTAX_FUNCTION_DEFAULT);
    pens[SYNTAX_ROLE_METHOD] = pens[SYNTAX_ROLE_FUNCTION];
    pens[SYNTAX_ROLE_CONSTRUCTOR] = pens[SYNTAX_ROLE_FUNCTION];
    pens[SYNTAX_ROLE_VARIABLE] = TerminalPen(0u, SYNTAX_VARIABLE_DEFAULT);
    pens[SYNTAX_ROLE_PARAMETER] = pens[SYNTAX_ROLE_VARIABLE];
    pens[SYNTAX_ROLE_FIELD] = pens[SYNTAX_ROLE_VARIABLE];
    pens[SYNTAX_ROLE_MEMBER] = pens[SYNTAX_ROLE_VARIABLE];
    pens[SYNTAX_ROLE_MACRO] = TerminalPen(TERMINAL_STYLE_BOLD, SYNTAX_MACRO_DEFAULT);
    pens[SYNTAX_ROLE_MACRO_INVOCATION] = pens[SYNTAX_ROLE_MACRO];
    pens[SYNTAX_ROLE_CONSTANT] = pens[SYNTAX_ROLE_MACRO];
    pens[SYNTAX_ROLE_STRING] = TerminalPen(0u, SYNTAX_LITERAL_DEFAULT);
    pens[SYNTAX_ROLE_CHARACTER] = pens[SYNTAX_ROLE_STRING];
    pens[SYNTAX_ROLE_NUMBER] = pens[SYNTAX_ROLE_STRING];
    pens[SYNTAX_ROLE_COMMENT] = TerminalPen(0u, SYNTAX_COMMENT_DEFAULT);
    pens[SYNTAX_ROLE_DOC_COMMENT] = TerminalPen(0u, SYNTAX_DOC_COMMENT_DEFAULT);
    pens[SYNTAX_ROLE_BRACKET].style = TERMINAL_STYLE_BOLD;
    return self;
}

fn SemicolonSyntax_free(SemicolonSyntax *self) {
    if (self == nullptr)
        return;
    C23Highlights_free(SemicolonSyntax_highlights(self));
    MemoryArena_free(Semicolon_arena(), SemicolonSyntax_source(self));
    MemoryArena_free(Semicolon_arena(), SemicolonSyntax_starts(self));
    MemoryArena_free(Semicolon_arena(), self);
}

bool SemicolonSyntax_acceptsPath(string path) {
    if (path == nullptr)
        return false;
    string extension = strrchr(path, '.');
    if (extension == nullptr)
        return false;
    string ext = extension;
    return string_equals(ext, ".c")
        || string_equals(ext, ".h");
}

bool SemicolonSyntax_setLines(SemicolonSyntax *self, string const *lines,
                              const bytes *lengths, bytes count) {
    if (self == nullptr || (count != 0u && (lines == nullptr || lengths == nullptr))) {
        THROW("SemicolonSyntax rejected missing editor rows");
        return false;
    }
    if (count >= SIZE_MAX / sizeof(bytes))
        return refuse(self, SIZE_MAX);
    bytes length = 0u;
    for (bytes line = 0u; line < count; ++line) {
        if (lines[line] == nullptr && lengths[line] != 0u) {
            THROW("SemicolonSyntax rejected missing row bytes");
            return false;
        }
        if (lengths[line] >= SIZE_MAX - length)
            return refuse(self, SIZE_MAX);
        length += lengths[line] + 1u;
    }
    if (length == SIZE_MAX)
        return refuse(self, SIZE_MAX);
    utf8 *source = (utf8*) MemoryArena_alloc(Semicolon_arena(), TYPE_BYTE_ARRAY, length + 1u);
    bytes *starts = (bytes*) MemoryArena_alloc(Semicolon_arena(), TYPE_BYTE_ARRAY, (count + 1u) * sizeof *starts);
    if (source == nullptr || starts == nullptr) {
        bytes request = source == nullptr ? length + 1u : (count + 1u) * sizeof *starts;
        MemoryArena_free(Semicolon_arena(), source);
        MemoryArena_free(Semicolon_arena(), starts);
        return refuse(self, request);
    }
    bytes at = 0u;
    for (bytes line = 0u; line < count; ++line) {
        starts[line] = at;
        if (lengths[line] != 0u)
            memcpy(source + at, lines[line], lengths[line]);
        at += lengths[line];
        source[at++] = '\n';
    }
    starts[count] = at;
    source[at] = '\0';
    C23Highlights *highlights = C23Highlights(1u, source, length);
    if (highlights == nullptr) {
        MemoryArena_free(Semicolon_arena(), source);
        MemoryArena_free(Semicolon_arena(), starts);
        if (SemicolonSyntax_refusals(self) != SIZE_MAX)
            SemicolonSyntax_setRefusals(self, SemicolonSyntax_refusals(self) + 1u);
        return false;
    }
    C23Highlights_free(SemicolonSyntax_highlights(self));
    MemoryArena_free(Semicolon_arena(), SemicolonSyntax_source(self));
    MemoryArena_free(Semicolon_arena(), SemicolonSyntax_starts(self));
    SemicolonSyntax_setSource(self, source);
    SemicolonSyntax_setLength(self, length);
    SemicolonSyntax_setStarts(self, starts);
    SemicolonSyntax_setLineCount(self, count);
    SemicolonSyntax_setHighlights(self, highlights);
    return true;
}

bool SemicolonSyntax_setPen(SemicolonSyntax *self, SyntaxRole role, TerminalPen pen) {
    if (self == nullptr || !SyntaxRole_isValid(role)) {
        THROW("SemicolonSyntax rejected palette role");
        return false;
    }
    SemicolonSyntax_pensMut(self)[role] = pen;
    return true;
}

TerminalPen SemicolonSyntax_getPen(const SemicolonSyntax *self, SyntaxRole role) {
    return self == nullptr || !SyntaxRole_isValid(role) ? TerminalPen()
                                                     : SemicolonSyntax_pens(self)[role];
}

TerminalPen SemicolonSyntax_penAt(const SemicolonSyntax *self, bytes line, bytes byte) {
    if (self == nullptr || line >= SemicolonSyntax_lineCount(self))
        return TerminalPen();
    const bytes *starts = SemicolonSyntax_starts(self);
    const TerminalPen *pens = SemicolonSyntax_pens(self);
    bytes start = starts[line];
    bytes end = starts[line + 1u];
    if (byte >= end - start - 1u)
        return pens[SYNTAX_ROLE_IDENTIFIER];
    bytes offset = start + byte;
    SyntaxRole role = C23Highlights_roleAt(SemicolonSyntax_highlights(self), offset);
    if (!SyntaxRole_isValid(role))
        return pens[SYNTAX_ROLE_IDENTIFIER];
    return pens[role];
}

bytes SemicolonSyntax_getLineCount(const SemicolonSyntax *self) {
    return self == nullptr ? 0u : SemicolonSyntax_lineCount(self);
}

bytes SemicolonSyntax_getSpanCount(const SemicolonSyntax *self) {
    return self == nullptr ? 0u : C23Highlights_getCount(SemicolonSyntax_highlights(self));
}

bytes SemicolonSyntax_exhaustionCount(const SemicolonSyntax *self) {
    return self == nullptr ? 0u : SemicolonSyntax_refusals(self);
}

TerminalProjection SemicolonSyntax_toString(const SemicolonSyntax *self) {
    if (self == nullptr)
        return TerminalProjection_format("nullptr");
    return TerminalProjection_format("SemicolonSyntax(lines=%zu, spans=%zu)",
                                     SemicolonSyntax_lineCount(self),
                                     C23Highlights_getCount(SemicolonSyntax_highlights(self)));
}

TerminalProjection SemicolonSyntax_toStringStruct(const SemicolonSyntax *self) {
    if (self == nullptr)
        return TerminalProjection_format("nullptr");
    TerminalProjection projection = TerminalProjection_format(
        "SemicolonSyntax { source=%p, length=%zu, starts=%p, lineCount=%zu, highlights=%p, spanCount=%zu, pens=[",
        (any) SemicolonSyntax_source(self), SemicolonSyntax_length(self), (any) SemicolonSyntax_starts(self),
        SemicolonSyntax_lineCount(self), (any) SemicolonSyntax_highlights(self),
        C23Highlights_getCount(SemicolonSyntax_highlights(self)));
    const TerminalPen *pens = SemicolonSyntax_pens(self);
    for (bytes role = 0u; role <= SYNTAX_ROLE_IDENTIFIER; ++role) {
        TerminalPen pen = pens[role];
        TerminalProjection next = TerminalProjection_format(
            "%s%s%zu:{fg=%08x,bg=%08x,style=%u}", projection.text,
            role == 0u ? "" : ",", role, pen.fg, pen.bg, pen.style);
        next.truncated = next.truncated || projection.truncated;
        projection = next;
    }
    TerminalProjection result = TerminalProjection_format("%s], refusals=%zu }",
                                                         projection.text, SemicolonSyntax_refusals(self));
    result.truncated = result.truncated || projection.truncated;
    return result;
}
