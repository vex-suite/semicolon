#include "vex.h"
#include "tui/v2/mainpanel.h"
#include "tui/v2/bottompart.h"
#include "tui/v2/codecanvas.h"
#include "tui/v2/filetree.h"
#include "tui/v2/palette.h"
#include "nio/mem.h"
#include "oop/oop.h"
#include "format/terminal_style.h"
#include "re/primitive/char_sequence.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "nio/semicolon_memory.h"

;;DEFINITION
/** Semicolon v2 top-level MainPanel and application state coordinator.
 * Composes the canonical application frame (header row, file rail, divider seam,
 * code editor canvas and status footer) according to Interactables Preferences. */
;;OVERVIEW
/** ========================================================================
 * CLASS: SemicolonMainPanel (suite/projects/semicolon/src/tui/v2/mainpanel.c)
 * OWNS: root component tree, top-level layout anchoring and SemicolonState lifecycle.
 * BORROWS: SemicolonRail, SemicolonCode and SemicolonFooter factories.
 * CONVENTIONS: Descriptive cameled identifiers, zero -> operators, Memory_alloc.
 * ======================================================================== */

bytes SemicolonUtil_cellsOf(const utf8 *byteSpan, bytes byteLength) {
    if (byteSpan == nullptr || byteLength == 0u)
        return 0u;
    bytes cellCount = 0u;
    bytes byteOffset = 0u;
    while (byteOffset < byteLength) {
        TerminalCanvasDecodedScalar decoded = TerminalCanvas_utf8Decode(byteSpan + byteOffset, byteLength - byteOffset);
        if (decoded.bytes == 0u) {
            ++cellCount;
            ++byteOffset;
            continue;
        }
        cellCount += TerminalCanvas_widthOf(decoded.codepoint);
        byteOffset += decoded.bytes;
    }
    return cellCount;
}

bytes SemicolonUtil_bytesForCells(const utf8 *byteSpan, bytes byteLength, bytes cellTarget) {
    if (byteSpan == nullptr || byteLength == 0u || cellTarget == 0u)
        return 0u;
    bytes consumedCells = 0u;
    bytes byteOffset = 0u;
    while (byteOffset < byteLength && consumedCells < cellTarget) {
        TerminalCanvasDecodedScalar decoded = TerminalCanvas_utf8Decode(byteSpan + byteOffset, byteLength - byteOffset);
        if (decoded.bytes == 0u) {
            ++consumedCells;
            ++byteOffset;
            continue;
        }
        consumedCells += TerminalCanvas_widthOf(decoded.codepoint);
        byteOffset += decoded.bytes;
    }
    return byteOffset;
}

fn SemicolonUtil_copyCellsEllipsis(const utf8 *sourceString, bytes maximumCells,
                                     utf8 *destinationBuffer, bytes destinationCapacity) {
    if (sourceString == nullptr || destinationBuffer == nullptr || destinationCapacity == 0u)
        return;
    bytes stringLength = strlen(sourceString);
    if (SemicolonUtil_cellsOf(sourceString, stringLength) <= maximumCells) {
        (discard) snprintf(destinationBuffer, destinationCapacity, "%s", sourceString);
        return;
    }
    if (maximumCells == 0u) {
        destinationBuffer[0] = '\0';
        return;
    }

    bytes byteOffset = 0u;
    bytes usedCells = 0u;
    while (byteOffset < stringLength) {
        TerminalCanvasDecodedScalar decoded = TerminalCanvas_utf8Decode(sourceString + byteOffset, stringLength - byteOffset);
        bytes cellWidth = decoded.bytes == 0u ? 1u : TerminalCanvas_widthOf(decoded.codepoint);
        bytes stepBytes = decoded.bytes == 0u ? 1u : decoded.bytes;
        if (usedCells + cellWidth + 1u > maximumCells)
            break;
        usedCells += cellWidth;
        byteOffset += stepBytes;
    }

    if (byteOffset + 3u >= destinationCapacity)
        byteOffset = destinationCapacity > 4u ? destinationCapacity - 4u : 0u;
    memcpy(destinationBuffer, sourceString, byteOffset);
    memcpy(destinationBuffer + byteOffset, "…", 3u);
    destinationBuffer[byteOffset + 3u] = '\0';
}

const utf8 *SemicolonUtil_iconUtf8(u32 codepointValue) {
    static utf8 staticUtf8Buffer[8];
    bytes writeIndex = 0u;
    if (codepointValue < 0x80u) {
        staticUtf8Buffer[writeIndex++] = (utf8) codepointValue;
    } else if (codepointValue < 0x800u) {
        staticUtf8Buffer[writeIndex++] = (utf8) (0xC0u | (codepointValue >> 6u));
        staticUtf8Buffer[writeIndex++] = (utf8) (0x80u | (codepointValue & 0x3Fu));
    } else {
        staticUtf8Buffer[writeIndex++] = (utf8) (0xE0u | (codepointValue >> 12u));
        staticUtf8Buffer[writeIndex++] = (utf8) (0x80u | ((codepointValue >> 6u) & 0x3Fu));
        staticUtf8Buffer[writeIndex++] = (utf8) (0x80u | (codepointValue & 0x3Fu));
    }
    staticUtf8Buffer[writeIndex] = '\0';
    return staticUtf8Buffer;
}

static fn SemicolonState_initDefaults(SemicolonState *semicolonState) {
    SemicolonState_setThemeAccentColor(semicolonState, SEMICOLON_V2_ACCENT);
    SemicolonState_setNerdIcons(semicolonState, true);
    SemicolonState_setDumpMode(semicolonState, false);
    SemicolonState_setRawTerminalWidth(semicolonState, 112u);
    SemicolonState_setRawTerminalHeight(semicolonState, 23u);
    SemicolonState_setRawRailWidth(semicolonState, SEMICOLON_V2_RAIL_DEFAULT_WIDTH);
    SemicolonState_setRawRailRestoreWidth(semicolonState, SEMICOLON_V2_RAIL_DEFAULT_WIDTH);
    SemicolonState_setRawRailVisible(semicolonState, true);
    SemicolonState_setIsCursorVisible(semicolonState, true);
    SemicolonState_setLineNumberWidth(semicolonState, SEMICOLON_V2_GUTTER_MIN_WIDTH);
}

SemicolonState *SemicolonState_0() {
    SemicolonState *semicolonState = (SemicolonState*) MemoryArena_alloc(Semicolon_arena(), TYPE_BYTE_ARRAY, sizeof(SemicolonState));
    if (semicolonState == nullptr)
        return nullptr;
    memset(semicolonState, 0, sizeof(SemicolonState));
    SemicolonState_initDefaults(semicolonState);
    return semicolonState;
}

fn SemicolonState_destroy(SemicolonState *semicolonState) {
    if (semicolonState == nullptr)
        return;

    TerminalTreeView *treeView = SemicolonState_getTreeView(semicolonState);
    if (treeView != nullptr) {
        TerminalTreeView_free(treeView);
        SemicolonState_setTreeView(semicolonState, nullptr);
    }

    SemicolonRailEntry *railEntries = SemicolonState_railEntriesMut(semicolonState);
    if (railEntries != nullptr) {
        Memory_free(railEntries);
        SemicolonState_setRailEntries(semicolonState, nullptr);
    }

    SemicolonIgnorePattern *ignorePatterns = SemicolonState_ignorePatternsMut(semicolonState);
    if (ignorePatterns != nullptr) {
        bytes patternCount = SemicolonState_ignorePatternCount(semicolonState);
        for (bytes patternIndex = 0u; patternIndex < patternCount; ++patternIndex) {
            if (ignorePatterns[patternIndex].patternText != nullptr)
                Memory_free(ignorePatterns[patternIndex].patternText);
        }
        Memory_free(ignorePatterns);
        SemicolonState_setIgnorePatterns(semicolonState, nullptr);
    }

    utf8 **fileLines = SemicolonState_fileLinesMut(semicolonState);
    if (fileLines != nullptr) {
        bytes lineCount = SemicolonState_rawFileLineCount(semicolonState);
        for (bytes lineIndex = 0u; lineIndex < lineCount; ++lineIndex) {
            if (fileLines[lineIndex] != nullptr)
                Memory_free(fileLines[lineIndex]);
        }
        Memory_free(fileLines);
        SemicolonState_setFileLines(semicolonState, nullptr);
    }
    bytes *fileLineLengths = SemicolonState_fileLineLengthsMut(semicolonState);
    if (fileLineLengths != nullptr) {
        Memory_free(fileLineLengths);
        SemicolonState_setFileLineLengths(semicolonState, nullptr);
    }

    SemicolonSyntax *syntax = SemicolonState_syntaxHighlighter(semicolonState);
    if (syntax != nullptr) {
        SemicolonSyntax_free(syntax);
        SemicolonState_setSyntaxHighlighter(semicolonState, nullptr);
    }

    TerminalMarkdownView *markdownView = SemicolonState_getMarkdownView(semicolonState);
    if (markdownView != nullptr) {
        TerminalMarkdownView_free(markdownView);
        SemicolonState_setMarkdownView(semicolonState, nullptr);
    }

    Memory_free(semicolonState);
}

TerminalPanel *createHeaderPanel(SemicolonState *semicolonState) {
    TerminalPanel *headerBar = TerminalPanel();
    if (headerBar == nullptr)
        return nullptr;
    if (!TerminalPanel_setLayout(headerBar, TERMINAL_PANEL_FLEX)) {
        TerminalPanel_free(headerBar);
        return nullptr;
    }

    TerminalText *gripText = TerminalText("");
    (discard) TerminalText_setForegroundColor(gripText, SEMICOLON_V2_MUTED);
    SemicolonState_setHeaderGripText(semicolonState, gripText);
    (discard) TerminalPanel_addText(headerBar, gripText, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, 0u));

    TerminalText *projectSpacer = TerminalText("");
    (discard) TerminalText_setForegroundColor(projectSpacer, SEMICOLON_V2_TEXT);
    SemicolonState_setHeaderProjectSpacerText(semicolonState, projectSpacer);
    SemicolonState_setHeaderProjectSpacerChildId(semicolonState, TerminalPanel_addText(
        headerBar, projectSpacer,
        TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, SemicolonState_rawRailWidth(semicolonState))));

    const utf8 *openName = SemicolonState_getOpenFileName(semicolonState);
    if (SemicolonState_rawTabCount(semicolonState) == 0u && openName[0] != '\0') {
        SemicolonState_setRawTabCount(semicolonState, 1u);
        SemicolonState_setRawActiveTabIndex(semicolonState, 0u);
        SemicolonEditorTab *firstTab = SemicolonState_tabAt(semicolonState, 0u);
        (discard) snprintf(SemicolonEditorTab_labelMut(firstTab), 256u, "%s", openName);
        (discard) snprintf(SemicolonEditorTab_pathMut(firstTab), SEMICOLON_V2_MAX_PATH,
                        "%s", SemicolonState_getOpenFilePath(semicolonState));
        SemicolonEditorTab_setPreviewMode(firstTab, SemicolonState_rawIsMarkdownFile(semicolonState));
    }

    SemicolonState_setHeaderPanel(semicolonState, headerBar);
    SemicolonHeader_syncTabs(semicolonState);
    return headerBar;
}

TerminalPanel *createMainPanel(SemicolonState *semicolonState) {
    if (semicolonState == nullptr)
        return nullptr;

    TerminalPanel *rootPanel = TerminalPanel();
    TerminalPanel *headerPanel = createHeaderPanel(semicolonState);
    TerminalPanel *footerPanel = createFooterPanel(semicolonState);
    TerminalPanel *railPanel = createRailPanel(semicolonState);
    TerminalPanel *codePanel = createCodePanel(semicolonState);

    if (rootPanel == nullptr || headerPanel == nullptr || footerPanel == nullptr
        || railPanel == nullptr || codePanel == nullptr) {
        if (rootPanel != nullptr)
            TerminalPanel_free(rootPanel);
        if (headerPanel != nullptr)
            TerminalPanel_free(headerPanel);
        if (footerPanel != nullptr)
            TerminalPanel_free(footerPanel);
        if (railPanel != nullptr)
            TerminalPanel_free(railPanel);
        if (codePanel != nullptr)
            TerminalPanel_free(codePanel);
        return nullptr;
    }

    if (!TerminalPanel_setLayout(rootPanel, TERMINAL_PANEL_FLEX)) {
        TerminalPanel_free(rootPanel);
        TerminalPanel_free(headerPanel);
        TerminalPanel_free(footerPanel);
        TerminalPanel_free(railPanel);
        TerminalPanel_free(codePanel);
        return nullptr;
    }

    SemicolonState_setHeaderChildId(semicolonState, TerminalPanel_addPanel(
        rootPanel, headerPanel, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_TOP, 1u)));
    SemicolonState_setFooterChildId(semicolonState, TerminalPanel_addPanel(
        rootPanel, footerPanel, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_BOTTOM, 1u)));
    SemicolonState_setRailChildId(semicolonState, TerminalPanel_addPanel(
        rootPanel, railPanel, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, SemicolonState_rawRailWidth(semicolonState))));
    SemicolonState_setCodeChildId(semicolonState, TerminalPanel_addPanel(
        rootPanel, codePanel, TerminalAnchor_0()));

    if (!TerminalPanel_isChildId(SemicolonState_headerChildId(semicolonState))
        || !TerminalPanel_isChildId(SemicolonState_footerChildId(semicolonState))
        || !TerminalPanel_isChildId(SemicolonState_railChildId(semicolonState))
        || !TerminalPanel_isChildId(SemicolonState_codeChildId(semicolonState))) {
        TerminalPanel_free(rootPanel);
        return nullptr;
    }

    SemicolonState_setRootMainPanel(semicolonState, rootPanel);
    return rootPanel;
}

fn SemicolonMainPanel_setRailWidth(SemicolonState *semicolonState, bytes newRailWidth) {
    TerminalPanel *rootPanel = SemicolonState_getRootMainPanel(semicolonState);
    if (semicolonState == nullptr || rootPanel == nullptr)
        return;
    if (newRailWidth < SEMICOLON_V2_RAIL_MIN_WIDTH)
        newRailWidth = SEMICOLON_V2_RAIL_MIN_WIDTH;
    bytes terminalWidth = SemicolonState_rawTerminalWidth(semicolonState);
    bytes maximumAllowedWidth = terminalWidth > 25u ? terminalWidth - 25u
                                                      : SEMICOLON_V2_RAIL_MIN_WIDTH;
    if (newRailWidth > maximumAllowedWidth)
        newRailWidth = maximumAllowedWidth;

    if (!TerminalPanel_setAnchor(rootPanel, SemicolonState_railChildId(semicolonState),
                                 TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, newRailWidth)))
        return;

    SemicolonState_setRawRailWidth(semicolonState, newRailWidth);
    SemicolonState_setRawRailRestoreWidth(semicolonState, newRailWidth);

    TerminalPanel *headerPanel = SemicolonState_headerPanel(semicolonState);
    TerminalChildId spacerChildId = SemicolonState_headerProjectSpacerChildId(semicolonState);
    if (headerPanel != nullptr && TerminalPanel_isChildId(spacerChildId)) {
        (discard) TerminalPanel_setAnchor(headerPanel, spacerChildId,
                                       TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, newRailWidth));
    }
    SemicolonHeader_syncTabs(semicolonState);
}

fn SemicolonHeader_syncTabs(SemicolonState *semicolonState) {
    if (semicolonState == nullptr)
        return;
    TerminalPanel *headerBar = SemicolonState_headerPanel(semicolonState);
    if (headerBar == nullptr)
        return;

    bytes railWidth = SemicolonState_rawRailVisible(semicolonState)
                      ? SemicolonState_rawRailWidth(semicolonState) : 0u;
    TerminalChildId spacerChildId = SemicolonState_headerProjectSpacerChildId(semicolonState);
    if (TerminalPanel_isChildId(spacerChildId)) {
        (discard) TerminalPanel_setAnchor(headerBar, spacerChildId,
                                       TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, railWidth));
    }

    bytes tabCount = SemicolonState_rawTabCount(semicolonState);
    bytes activeTabIndex = SemicolonState_rawActiveTabIndex(semicolonState);
    bool isNerdIcons = SemicolonState_rawIsNerdIcons(semicolonState);

    for (bytes tabIndex = tabCount; tabIndex < SEMICOLON_V2_MAX_TABS; ++tabIndex) {
        SemicolonEditorTab *extraTab = SemicolonState_tabAt(semicolonState, tabIndex);
        TerminalChildId extraChildId = SemicolonEditorTab_childId(extraTab);
        TerminalText *extraTextView = SemicolonEditorTab_textView(extraTab);
        if (TerminalPanel_isChildId(extraChildId)) {
            TerminalText *detachedText = TerminalPanel_detachText(headerBar, extraChildId);
            if (detachedText != nullptr)
                TerminalText_free(detachedText);
            SemicolonEditorTab_setChildId(extraTab, (TerminalChildId) { 0 });
        } else if (extraTextView != nullptr) {
            TerminalText_free(extraTextView);
        }
        SemicolonEditorTab_setTextView(extraTab, nullptr);
        SemicolonEditorTab_setPixelWidth(extraTab, 0u);
    }

    for (bytes tabIndex = 0u; tabIndex < tabCount; ++tabIndex) {
        SemicolonEditorTab *tabRecord = SemicolonState_tabAt(semicolonState, tabIndex);
        TerminalChildId tabChildId = SemicolonEditorTab_childId(tabRecord);
        if (TerminalPanel_isChildId(tabChildId)) {
            (discard) TerminalPanel_detachText(headerBar, tabChildId);
            SemicolonEditorTab_setChildId(tabRecord, (TerminalChildId) { 0 });
        }
    }

    bytes usedWidth = railWidth;
    bytes rawTerminalWidth = SemicolonState_rawTerminalWidth(semicolonState);
    bytes totalWidth = rawTerminalWidth > 0u ? rawTerminalWidth : 80u;

    for (bytes tabIndex = 0u; tabIndex < tabCount; ++tabIndex) {
        SemicolonEditorTab *tabRecord = SemicolonState_tabAt(semicolonState, tabIndex);
        bool isActiveTab = (tabIndex == activeTabIndex);
        const utf8 *iconGlyph = SemicolonRail_getFileIcon(SemicolonEditorTab_labelMut(tabRecord), isNerdIcons);
        utf8 *tabDisplay = SemicolonEditorTab_displayMut(tabRecord);
        utf8 *tabShown = SemicolonEditorTab_shownMut(tabRecord);
        (discard) snprintf(tabDisplay, 256u, "%s %s  \uf00d", iconGlyph, SemicolonEditorTab_labelMut(tabRecord));
        (discard) snprintf(tabShown, 256u, "%s", tabDisplay);

        TerminalText *tabTextView = SemicolonEditorTab_textView(tabRecord);
        if (tabTextView == nullptr) {
            tabTextView = TerminalText(tabShown);
            if (tabTextView == nullptr)
                continue;
            SemicolonEditorTab_setTextView(tabRecord, tabTextView);
        } else {
            (discard) TerminalText_setText(tabTextView, tabShown, strlen(tabShown));
        }
        (discard) TerminalText_setBrackets(tabTextView, '[', ']');

        bytes measuredCells = TerminalText_measure(tabTextView);
        if (usedWidth + measuredCells > totalWidth) {
            bytes availableCells = totalWidth > usedWidth ? totalWidth - usedWidth : 0u;
            if (availableCells < 5u) {
                SemicolonEditorTab_setPixelX(tabRecord, usedWidth);
                SemicolonEditorTab_setPixelWidth(tabRecord, 0u);
                (discard) TerminalText_setText(tabTextView, "", 0u);
                (discard) TerminalText_setBrackets(tabTextView, 0u, 0u);
                SemicolonEditorTab_setChildId(tabRecord, TerminalPanel_addText(
                    headerBar, tabTextView, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, 0u)));
                continue;
            }
            SemicolonUtil_copyCellsEllipsis(tabDisplay, availableCells - 2u, tabShown, 256u);
            (discard) TerminalText_setText(tabTextView, tabShown, strlen(tabShown));
            measuredCells = TerminalText_measure(tabTextView);
        }

        SemicolonEditorTab_setPixelX(tabRecord, usedWidth);
        SemicolonEditorTab_setPixelWidth(tabRecord, measuredCells);

        SemicolonEditorTab_setChildId(tabRecord, TerminalPanel_addText(
            headerBar, tabTextView, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, measuredCells)));
        (discard) TerminalText_setForegroundColor(tabTextView, isActiveTab ? SEMICOLON_V2_TEXT : SEMICOLON_V2_MUTED);
        (discard) TerminalText_setBackgroundColor(tabTextView, isActiveTab ? SEMICOLON_V2_SELECTION : TERMINAL_COLOR_DEFAULT);

        usedWidth += measuredCells;
    }
}

bool SemicolonHeader_handleTabClick(SemicolonState *semicolonState, bytes clickX, TerminalPointerButton pointerButton) {
    if (semicolonState == nullptr)
        return false;
    bytes railWidth = SemicolonState_rawRailVisible(semicolonState)
                      ? SemicolonState_rawRailWidth(semicolonState) : 0u;
    if (clickX < railWidth)
        return false;

    bytes tabCount = SemicolonState_rawTabCount(semicolonState);
    for (bytes tabIndex = 0u; tabIndex < tabCount; ++tabIndex) {
        SemicolonEditorTab *tabRecord = SemicolonState_tabAt(semicolonState, tabIndex);
        bytes pixelX = SemicolonEditorTab_pixelX(tabRecord);
        bytes pixelWidth = SemicolonEditorTab_pixelWidth(tabRecord);
        if (pixelWidth == 0u || clickX < pixelX || clickX >= pixelX + pixelWidth)
            continue;

        if (pointerButton == TERMINAL_BUTTON_MIDDLE || (clickX + 3u >= pixelX + pixelWidth)) {
            return SemicolonState_closeTab(semicolonState, tabIndex);
        }

        return SemicolonState_switchTab(semicolonState, tabIndex);
    }
    return false;
}

fn SemicolonMainPanel_setRailVisible(SemicolonState *semicolonState, bool isVisible) {
    TerminalPanel *rootPanel = SemicolonState_getRootMainPanel(semicolonState);
    if (semicolonState == nullptr || rootPanel == nullptr
        || SemicolonState_rawRailVisible(semicolonState) == isVisible)
        return;
    TerminalChildId railChildId = SemicolonState_railChildId(semicolonState);
    if (isVisible) {
        bytes restoreWidth = SemicolonState_rawRailRestoreWidth(semicolonState);
        bytes restoredWidth = restoreWidth >= SEMICOLON_V2_RAIL_MIN_WIDTH
                             ? restoreWidth : SEMICOLON_V2_RAIL_DEFAULT_WIDTH;
        bytes terminalWidth = SemicolonState_rawTerminalWidth(semicolonState);
        bytes maximumAllowed = terminalWidth > 25u ? terminalWidth - 25u : SEMICOLON_V2_RAIL_MIN_WIDTH;
        if (restoredWidth > maximumAllowed)
            restoredWidth = maximumAllowed;
        if (!TerminalPanel_setAnchor(rootPanel, railChildId,
                                     TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, restoredWidth)))
            return;
        SemicolonState_setRawRailVisible(semicolonState, true);
        SemicolonState_setRawRailWidth(semicolonState, restoredWidth);
        SemicolonState_setRawRailRestoreWidth(semicolonState, restoredWidth);
    } else {
        if (!TerminalPanel_setAnchor(rootPanel, railChildId,
                                     TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, 0u)))
            return;
        SemicolonState_setRawRailVisible(semicolonState, false);
        SemicolonState_setRawRailWidth(semicolonState, 0u);
    }
    TerminalPanel *headerPanel = SemicolonState_headerPanel(semicolonState);
    TerminalChildId spacerChildId = SemicolonState_headerProjectSpacerChildId(semicolonState);
    if (headerPanel != nullptr && TerminalPanel_isChildId(spacerChildId)) {
        (discard) TerminalPanel_setAnchor(headerPanel, spacerChildId,
                                       TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT,
                                                        SemicolonState_rawRailWidth(semicolonState)));
    }
    SemicolonHeader_syncTabs(semicolonState);
}

bool SemicolonState_switchTab(SemicolonState *semicolonState, bytes tabIndex) {
    if (semicolonState == nullptr || tabIndex >= SemicolonState_rawTabCount(semicolonState))
        return false;
    SemicolonState_setRawActiveTabIndex(semicolonState, tabIndex);
    const utf8 *targetPath = SemicolonEditorTab_pathMut(SemicolonState_tabAt(semicolonState, tabIndex));
    if (!CharSequence_equals(CharSequence_cstr(SemicolonState_getOpenFilePath(semicolonState)), CharSequence_cstr(targetPath))) {
        if (!SemicolonCode_loadFile(semicolonState, targetPath))
            return false;
        (discard) SemicolonRail_revealPath(semicolonState, targetPath);
        SemicolonFooter_updateBreadcrumb(semicolonState, targetPath);
    }
    SemicolonHeader_syncTabs(semicolonState);
    SemicolonCache_save(semicolonState);
    return true;
}

bool SemicolonState_closeTab(SemicolonState *semicolonState, bytes tabIndex) {
    bytes tabCount = SemicolonState_rawTabCount(semicolonState);
    if (semicolonState == nullptr || tabIndex >= tabCount)
        return false;
    if (tabCount <= 1u)
        return true;

    bytes activeTabIndex = SemicolonState_rawActiveTabIndex(semicolonState);
    bytes nextActive = activeTabIndex;
    if (tabIndex == activeTabIndex) {
        nextActive = tabIndex + 1u < tabCount ? tabIndex : tabIndex - 1u;
    } else if (tabIndex < activeTabIndex) {
        nextActive = activeTabIndex - 1u;
    }

    SemicolonEditorTab removedTab = *SemicolonState_tabAt(semicolonState, tabIndex);
    TerminalPanel *headerPanel = SemicolonState_headerPanel(semicolonState);
    if (headerPanel != nullptr && TerminalPanel_isChildId(removedTab.tabChildId)) {
        TerminalText *detachedText = TerminalPanel_detachText(headerPanel, removedTab.tabChildId);
        if (detachedText != nullptr)
            TerminalText_free(detachedText);
    } else if (removedTab.tabTextView != nullptr) {
        TerminalText_free(removedTab.tabTextView);
    }

    if (tabIndex + 1u < tabCount) {
        memmove(SemicolonState_tabAt(semicolonState, tabIndex),
                SemicolonState_tabAt(semicolonState, tabIndex + 1u),
                (tabCount - tabIndex - 1u) * sizeof(SemicolonEditorTab));
    }
    bytes newCount = tabCount - 1u;
    SemicolonState_setRawTabCount(semicolonState, newCount);
    memset(SemicolonState_tabAt(semicolonState, newCount), 0, sizeof(SemicolonEditorTab));

    bool switchResult = SemicolonState_switchTab(semicolonState, nextActive);
    SemicolonHeader_syncTabs(semicolonState);
    SemicolonCache_save(semicolonState);
    return switchResult;
}

bool SemicolonState_openFile(SemicolonState *semicolonState, const utf8 *filePath) {
    if (semicolonState == nullptr || filePath == nullptr || *filePath == '\0')
        return false;

    bytes tabCount = SemicolonState_rawTabCount(semicolonState);
    for (bytes tabIndex = 0u; tabIndex < tabCount; ++tabIndex) {
        if (CharSequence_equals(CharSequence_cstr(SemicolonEditorTab_pathMut(SemicolonState_tabAt(semicolonState, tabIndex))), CharSequence_cstr(filePath))) {
            return SemicolonState_switchTab(semicolonState, tabIndex);
        }
    }

    if (!SemicolonCode_loadFile(semicolonState, filePath))
        return false;

    (discard) SemicolonRail_revealPath(semicolonState, filePath);
    SemicolonFooter_updateBreadcrumb(semicolonState, filePath);

    const utf8 *openFileName = SemicolonState_getOpenFileName(semicolonState);
    bool isMd = SemicolonState_rawIsMarkdownFile(semicolonState);

    if (tabCount < SEMICOLON_V2_MAX_TABS) {
        bytes newIndex = tabCount;
        SemicolonState_setRawTabCount(semicolonState, tabCount + 1u);
        SemicolonState_setRawActiveTabIndex(semicolonState, newIndex);
        SemicolonEditorTab *newTab = SemicolonState_tabAt(semicolonState, newIndex);
        (discard) snprintf(SemicolonEditorTab_labelMut(newTab), 256u, "%s", openFileName);
        (discard) snprintf(SemicolonEditorTab_pathMut(newTab), SEMICOLON_V2_MAX_PATH, "%s", filePath);
        SemicolonEditorTab_setPreviewMode(newTab, isMd);
    } else {
        bytes activeIdx = SemicolonState_rawActiveTabIndex(semicolonState);
        SemicolonEditorTab *activeTab = SemicolonState_tabAt(semicolonState, activeIdx);
        (discard) snprintf(SemicolonEditorTab_labelMut(activeTab), 256u, "%s", openFileName);
        (discard) snprintf(SemicolonEditorTab_pathMut(activeTab), SEMICOLON_V2_MAX_PATH, "%s", filePath);
        SemicolonEditorTab_setPreviewMode(activeTab, isMd);
    }

    SemicolonHeader_syncTabs(semicolonState);
    SemicolonCache_save(semicolonState);
    return true;
}

fn SemicolonMainPanel_paintSplitter(SemicolonState *semicolonState, TerminalCanvas *terminalCanvas, bool isHovered) {
    if (semicolonState == nullptr || terminalCanvas == nullptr)
        return;
    bytes canvasWidth = TerminalCanvas_getWidth(terminalCanvas);
    bytes canvasHeight = TerminalCanvas_getHeight(terminalCanvas);
    if (canvasHeight < 5u || canvasWidth == 0u)
        return;

    bytes middleRowY = canvasHeight / 2u;
    if (!SemicolonState_rawRailVisible(semicolonState)) {
        u32 accentColor = SemicolonState_rawThemeAccent(semicolonState);
        for (bytes yIndex = middleRowY - 1u; yIndex <= middleRowY + 1u; ++yIndex) {
            TerminalCanvas_text(terminalCanvas, 0u, yIndex, "|", 1u,
                                TerminalPen_3(TERMINAL_STYLE_BOLD, accentColor,
                                              TERMINAL_COLOR_DEFAULT));
        }
        return;
    }

    bytes railPanelWidth = SemicolonState_rawRailWidth(semicolonState);
    if (!isHovered || railPanelWidth == 0u || railPanelWidth >= canvasWidth)
        return;

    bytes dividerColumnX = railPanelWidth;
    for (bytes yIndex = middleRowY - 1u; yIndex <= middleRowY + 1u && yIndex + 1u < canvasHeight; ++yIndex) {
        TerminalCanvas_text(terminalCanvas, dividerColumnX, yIndex, "|", 1u,
                            TerminalPen_3(TERMINAL_STYLE_NONE, TERMINAL_RGB(0x55, 0x58, 0x62),
                                          TERMINAL_COLOR_DEFAULT));
    }
}

static fn SemicolonCache_pathFor(const utf8 *rootDirectory, utf8 *destinationBuffer, bytes destinationCapacity) {
    u64 hashValue = 1469598103934665603ull;
    for (const utf8 *cursorPointer = rootDirectory; *cursorPointer != '\0'; ++cursorPointer) {
        hashValue ^= (u8) *cursorPointer;
        hashValue *= 1099511628211ull;
    }
    const utf8 *stateOverride = getenv("SEMICOLON_STATE");
    if (stateOverride != nullptr && *stateOverride != '\0') {
        (discard) snprintf(destinationBuffer, destinationCapacity, "%s/%016llx.state",
                        stateOverride, (u64) hashValue);
        return;
    }
    const utf8 *xdgState = getenv("XDG_STATE_HOME");
    if (xdgState != nullptr && *xdgState != '\0') {
        (discard) snprintf(destinationBuffer, destinationCapacity, "%s/semicolon/%016llx.state",
                        xdgState, (u64) hashValue);
        return;
    }
    const utf8 *homeDirectory = getenv("HOME");
    if (homeDirectory == nullptr)
        homeDirectory = ".";
#if defined(VEX_PLATFORM_APPLE)
    (discard) snprintf(destinationBuffer, destinationCapacity,
                    "%s/Library/Application Support/vexgraph/semicolon/%016llx.state",
                    homeDirectory, (u64) hashValue);
#else
    (discard) snprintf(destinationBuffer, destinationCapacity,
                    "%s/.local/state/vexgraph/semicolon/%016llx.state",
                    homeDirectory, (u64) hashValue);
#endif
}

static bool SemicolonCache_ensureDirectory(const utf8 *targetPath) {
    utf8 directoryBuffer[1024];
    (discard) snprintf(directoryBuffer, sizeof directoryBuffer, "%s", targetPath);
    for (utf8 *slashPointer = directoryBuffer + 1; *slashPointer != '\0'; ++slashPointer) {
        if (*slashPointer != '/')
            continue;
        *slashPointer = '\0';
        if (mkdir(directoryBuffer, 0700) != 0 && errno != EEXIST)
            return false;
        *slashPointer = '/';
    }
    return mkdir(directoryBuffer, 0700) == 0 || errno == EEXIST;
}

fn SemicolonCache_load(SemicolonState *semicolonState, const utf8 *rootDirectory) {
    if (semicolonState == nullptr || rootDirectory == nullptr || *rootDirectory == '\0')
        return;
    utf8 stateFilePath[SEMICOLON_V2_MAX_PATH];
    SemicolonCache_pathFor(rootDirectory, stateFilePath, sizeof stateFilePath);
    FILE *fileHandle = fopen(stateFilePath, "r");
    if (fileHandle == nullptr)
        return;

    utf8 lineBuffer[1024];
    bool isSameRoot = false;
    utf8 cachedOpenPath[SEMICOLON_V2_MAX_PATH];
    cachedOpenPath[0] = '\0';
    bytes cachedRailWidth = 0u;
    bool cachedRailHidden = false;
    bool cachedRailCustom = false;
    bool cachedMarkdownPreview = false;
    bool cachedMarkdownValid = false;

    while (fgets(lineBuffer, sizeof lineBuffer, fileHandle) != nullptr) {
        lineBuffer[strcspn(lineBuffer, "\r\n")] = '\0';
        CharSequence lineSeq = CharSequence_cstr(lineBuffer);
        if (CharSequence_hasPrefix(lineSeq, "root ")) {
            isSameRoot = CharSequence_equals(CharSequence_cstr(lineBuffer + 5), CharSequence_cstr(rootDirectory));
        } else if (CharSequence_hasPrefix(lineSeq, "open ")) {
            (discard) snprintf(cachedOpenPath, sizeof cachedOpenPath, "%s", lineBuffer + 5);
        } else if (CharSequence_hasPrefix(lineSeq, "markdown-preview ")) {
            cachedMarkdownPreview = (strtoul(lineBuffer + 17, nullptr, 10) != 0);
            cachedMarkdownValid = true;
        } else if (CharSequence_hasPrefix(lineSeq, "rail ")) {
            cachedRailWidth = (bytes) strtoul(lineBuffer + 5, nullptr, 10);
        } else if (CharSequence_hasPrefix(lineSeq, "rail-custom ")) {
            cachedRailCustom = (strtoul(lineBuffer + 12, nullptr, 10) != 0);
        } else if (CharSequence_hasPrefix(lineSeq, "hidden ")) {
            cachedRailHidden = (strtoul(lineBuffer + 7, nullptr, 10) != 0);
        }
    }
    (discard) fclose(fileHandle);

    if (!isSameRoot)
        return;

    if (cachedRailWidth >= SEMICOLON_V2_RAIL_MIN_WIDTH) {
        SemicolonState_setRawRailWidth(semicolonState, cachedRailWidth);
        SemicolonState_setRawRailRestoreWidth(semicolonState, cachedRailWidth);
        SemicolonState_setRailCustomized(semicolonState, cachedRailCustom);
    }
    if (cachedRailHidden) {
        SemicolonState_setRawRailVisible(semicolonState, false);
        SemicolonState_setRawRailRestoreWidth(semicolonState,
            cachedRailWidth >= SEMICOLON_V2_RAIL_MIN_WIDTH
            ? cachedRailWidth : SEMICOLON_V2_RAIL_DEFAULT_WIDTH);
        SemicolonState_setRawRailWidth(semicolonState, 0u);
    }
    if (cachedMarkdownValid) {
        SemicolonState_setRawMarkdownPreview(semicolonState, cachedMarkdownPreview);
    }
    if (cachedOpenPath[0] != '\0' && access(cachedOpenPath, R_OK) == 0) {
        (discard) snprintf(SemicolonState_openFilePathMut(semicolonState), SEMICOLON_V2_MAX_PATH,
                        "%s", cachedOpenPath);
    }
}

fn SemicolonCache_save(const SemicolonState *semicolonState) {
    if (semicolonState == nullptr)
        return;
    const utf8 *rootDir = SemicolonState_getRailRootDirectory(semicolonState);
    if (rootDir[0] == '\0')
        return;
    utf8 stateFilePath[SEMICOLON_V2_MAX_PATH];
    SemicolonCache_pathFor(rootDir, stateFilePath, sizeof stateFilePath);
    utf8 directoryPath[SEMICOLON_V2_MAX_PATH];
    (discard) snprintf(directoryPath, sizeof directoryPath, "%s", stateFilePath);
    utf8 *slashPointer = strrchr(directoryPath, '/');
    if (slashPointer != nullptr) {
        *slashPointer = '\0';
        if (!SemicolonCache_ensureDirectory(directoryPath))
            return;
    }
    utf8 temporaryPath[SEMICOLON_V2_MAX_PATH + 8u];
    (discard) snprintf(temporaryPath, sizeof temporaryPath, "%s.tmp", stateFilePath);
    FILE *fileHandle = fopen(temporaryPath, "w");
    if (fileHandle == nullptr)
        return;

    fprintf(fileHandle, "root %s\n", rootDir);
    fprintf(fileHandle, "open %s\n", SemicolonState_getOpenFilePath(semicolonState));
    fprintf(fileHandle, "markdown-preview %d\n",
            (SemicolonState_rawIsMarkdownFile(semicolonState)
             && SemicolonState_rawIsMarkdownPreview(semicolonState)) ? 1 : 0);
    bool isRailVisible = SemicolonState_rawRailVisible(semicolonState);
    bytes saveRailWidth = isRailVisible ? SemicolonState_rawRailWidth(semicolonState)
                                        : SemicolonState_rawRailRestoreWidth(semicolonState);
    fprintf(fileHandle, "rail %zu\n", saveRailWidth);
    fprintf(fileHandle, "rail-custom %d\n", SemicolonState_rawRailCustomized(semicolonState) ? 1 : 0);
    fprintf(fileHandle, "hidden %d\n", !isRailVisible ? 1 : 0);
    u32 accent = SemicolonState_rawThemeAccent(semicolonState);
    fprintf(fileHandle, "accent #%02X%02X%02X\n",
            TERMINAL_COLOR_RED(accent),
            TERMINAL_COLOR_GREEN(accent),
            TERMINAL_COLOR_BLUE(accent));

    bool isFlushed = (fflush(fileHandle) == 0);
    bool isClosed = (fclose(fileHandle) == 0);
    if (!isFlushed || !isClosed || rename(temporaryPath, stateFilePath) != 0) {
        (discard) remove(temporaryPath);
    }
}

bytes SemicolonState_getTerminalWidth(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawTerminalWidth(semicolonState) : 0u;
}

bytes SemicolonState_getTerminalHeight(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawTerminalHeight(semicolonState) : 0u;
}

fn SemicolonState_setTerminalDimensions(SemicolonState *semicolonState, bytes terminalWidth, bytes terminalHeight) {
    if (semicolonState == nullptr)
        return;
    SemicolonState_setRawTerminalWidth(semicolonState, terminalWidth);
    SemicolonState_setRawTerminalHeight(semicolonState, terminalHeight);
}

bytes SemicolonState_getScrollTop(const SemicolonState *semicolonState) {
    if (semicolonState == nullptr)
        return 0u;
    TerminalMarkdownView *markdownView = SemicolonState_getMarkdownView(semicolonState);
    if (SemicolonState_rawIsMarkdownFile(semicolonState)
        && SemicolonState_rawIsMarkdownPreview(semicolonState)
        && markdownView != nullptr) {
        return TerminalMarkdownView_getScroll(markdownView);
    }
    return SemicolonState_editorScrollTop(semicolonState);
}

bytes SemicolonState_getScrollLeft(const SemicolonState *semicolonState) {
    if (semicolonState == nullptr)
        return 0u;
    TerminalMarkdownView *markdownView = SemicolonState_getMarkdownView(semicolonState);
    if (SemicolonState_rawIsMarkdownFile(semicolonState)
        && SemicolonState_rawIsMarkdownPreview(semicolonState)
        && markdownView != nullptr) {
        return TerminalMarkdownView_getScrollX(markdownView);
    }
    return SemicolonState_editorScrollLeft(semicolonState);
}

fn SemicolonState_setScrollTop(SemicolonState *semicolonState, bytes scrollTop) {
    if (semicolonState == nullptr)
        return;
    SemicolonState_setEditorScrollTop(semicolonState, scrollTop);
    TerminalMarkdownView *markdownView = SemicolonState_getMarkdownView(semicolonState);
    if (SemicolonState_rawIsMarkdownFile(semicolonState)
        && SemicolonState_rawIsMarkdownPreview(semicolonState)
        && markdownView != nullptr) {
        (discard) TerminalMarkdownView_setScroll(markdownView, scrollTop);
    }
}

fn SemicolonState_setScrollLeft(SemicolonState *semicolonState, bytes scrollLeft) {
    if (semicolonState == nullptr)
        return;
    SemicolonState_setEditorScrollLeft(semicolonState, scrollLeft);
    TerminalMarkdownView *markdownView = SemicolonState_getMarkdownView(semicolonState);
    if (SemicolonState_rawIsMarkdownFile(semicolonState)
        && SemicolonState_rawIsMarkdownPreview(semicolonState)
        && markdownView != nullptr) {
        (discard) TerminalMarkdownView_setScrollX(markdownView, scrollLeft);
    }
}

fn SemicolonState_scrollVertical(SemicolonState *semicolonState, i64 deltaRows) {
    if (semicolonState == nullptr)
        return;
    TerminalMarkdownView *markdownView = SemicolonState_getMarkdownView(semicolonState);
    if (SemicolonState_rawIsMarkdownFile(semicolonState)
        && SemicolonState_rawIsMarkdownPreview(semicolonState)
        && markdownView != nullptr) {
        (discard) TerminalMarkdownView_scrollBy(markdownView, (i64) deltaRows);
        SemicolonState_setEditorScrollTop(semicolonState, TerminalMarkdownView_getScroll(markdownView));
        return;
    }
    bytes scrollTop = SemicolonState_editorScrollTop(semicolonState);
    if (deltaRows < 0) {
        bytes absRows = (bytes) (-deltaRows);
        SemicolonState_setEditorScrollTop(semicolonState, scrollTop <= absRows ? 0u : scrollTop - absRows);
    } else {
        bytes absRows = (bytes) deltaRows;
        bytes lineCount = SemicolonState_rawFileLineCount(semicolonState);
        bytes maxRows = lineCount > 0u ? lineCount - 1u : 0u;
        SemicolonState_setEditorScrollTop(semicolonState,
            scrollTop + absRows >= maxRows ? maxRows : scrollTop + absRows);
    }
}

fn SemicolonState_scrollHorizontal(SemicolonState *semicolonState, i64 deltaColumns) {
    if (semicolonState == nullptr)
        return;
    TerminalMarkdownView *markdownView = SemicolonState_getMarkdownView(semicolonState);
    if (SemicolonState_rawIsMarkdownFile(semicolonState)
        && SemicolonState_rawIsMarkdownPreview(semicolonState)
        && markdownView != nullptr) {
        (discard) TerminalMarkdownView_scrollXBy(markdownView, (i64) deltaColumns);
        SemicolonState_setEditorScrollLeft(semicolonState, TerminalMarkdownView_getScrollX(markdownView));
        return;
    }
    bytes scrollLeft = SemicolonState_editorScrollLeft(semicolonState);
    if (deltaColumns < 0) {
        bytes absCols = (bytes) (-deltaColumns);
        SemicolonState_setEditorScrollLeft(semicolonState, scrollLeft <= absCols ? 0u : scrollLeft - absCols);
    } else {
        bytes absCols = (bytes) deltaColumns;
        SemicolonState_setEditorScrollLeft(semicolonState, scrollLeft + absCols);
    }
}

fn SemicolonState_scrollToTop(SemicolonState *semicolonState) {
    if (semicolonState == nullptr)
        return;
    SemicolonState_setEditorScrollTop(semicolonState, 0u);
    TerminalMarkdownView *markdownView = SemicolonState_getMarkdownView(semicolonState);
    if (SemicolonState_rawIsMarkdownFile(semicolonState)
        && SemicolonState_rawIsMarkdownPreview(semicolonState)
        && markdownView != nullptr) {
        (discard) TerminalMarkdownView_setScroll(markdownView, 0u);
    }
}

fn SemicolonState_scrollToBottom(SemicolonState *semicolonState) {
    if (semicolonState == nullptr)
        return;
    TerminalMarkdownView *markdownView = SemicolonState_getMarkdownView(semicolonState);
    if (SemicolonState_rawIsMarkdownFile(semicolonState)
        && SemicolonState_rawIsMarkdownPreview(semicolonState)
        && markdownView != nullptr) {
        bytes maxScroll = TerminalMarkdownView_maxScroll(markdownView);
        (discard) TerminalMarkdownView_setScroll(markdownView, maxScroll);
        SemicolonState_setEditorScrollTop(semicolonState, maxScroll);
        return;
    }
    bytes lineCount = SemicolonState_rawFileLineCount(semicolonState);
    bytes maxRows = lineCount > 0u ? lineCount - 1u : 0u;
    SemicolonState_setEditorScrollTop(semicolonState, maxRows);
}

bytes SemicolonState_getRailWidth(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawRailWidth(semicolonState) : 0u;
}

bytes SemicolonState_getRailRestoreWidth(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawRailRestoreWidth(semicolonState) : 0u;
}

fn SemicolonState_setRailWidth(SemicolonState *semicolonState, bytes railWidth) {
    if (semicolonState == nullptr)
        return;
    SemicolonMainPanel_setRailWidth(semicolonState, railWidth);
    SemicolonState_setRailCustomized(semicolonState, true);
    SemicolonCache_save(semicolonState);
}

bool SemicolonState_isRailVisible(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawRailVisible(semicolonState) : false;
}

fn SemicolonState_setRailVisible(SemicolonState *semicolonState, bool isVisible) {
    if (semicolonState == nullptr)
        return;
    SemicolonMainPanel_setRailVisible(semicolonState, isVisible);
    SemicolonCache_save(semicolonState);
}

fn SemicolonState_toggleRailVisible(SemicolonState *semicolonState) {
    if (semicolonState == nullptr)
        return;
    SemicolonState_setRailVisible(semicolonState, !SemicolonState_rawRailVisible(semicolonState));
}

bool SemicolonState_isRailCustomized(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawRailCustomized(semicolonState) : false;
}

;;SETTER
fn SemicolonState_setRailCustomized(SemicolonState *semicolonState, bool isCustomized) {
    if (semicolonState == nullptr)
        return;
    (*semicolonState).isRailWidthCustomized = isCustomized;
}

bool SemicolonState_isSplitterHovered(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawIsSplitterHovered(semicolonState) : false;
}

;;SETTER
fn SemicolonState_setSplitterHovered(SemicolonState *semicolonState, bool isHovered) {
    if (semicolonState == nullptr)
        return;
    (*semicolonState).isSplitterHovered = isHovered;
}

bool SemicolonState_isSplitterDragging(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawIsSplitterDragging(semicolonState) : false;
}

;;SETTER
fn SemicolonState_setSplitterDragging(SemicolonState *semicolonState, bool isDragging) {
    if (semicolonState == nullptr)
        return;
    (*semicolonState).isSplitterDragging = isDragging;
}

bool SemicolonState_isDumpMode(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawIsDumpMode(semicolonState) : false;
}

;;SETTER
fn SemicolonState_setDumpMode(SemicolonState *semicolonState, bool isDumpMode) {
    if (semicolonState == nullptr)
        return;
    (*semicolonState).isDumpMode = isDumpMode;
}

bool SemicolonState_isNerdIcons(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawIsNerdIcons(semicolonState) : false;
}

;;SETTER
fn SemicolonState_setNerdIcons(SemicolonState *semicolonState, bool isNerdIcons) {
    if (semicolonState == nullptr)
        return;
    (*semicolonState).isNerdIcons = isNerdIcons;
}

u32 SemicolonState_getThemeAccentColor(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawThemeAccent(semicolonState) : 0u;
}

;;SETTER
fn SemicolonState_setThemeAccentColor(SemicolonState *semicolonState, u32 accentColor) {
    if (semicolonState == nullptr)
        return;
    (*semicolonState).themeAccentColor = accentColor;
}

bool SemicolonState_isMarkdownFile(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawIsMarkdownFile(semicolonState) : false;
}

bool SemicolonState_isMarkdownPreview(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawIsMarkdownPreview(semicolonState) : false;
}

fn SemicolonState_setMarkdownPreview(SemicolonState *semicolonState, bool isPreview) {
    if (semicolonState == nullptr)
        return;
    SemicolonState_setRawMarkdownPreview(semicolonState, isPreview);
    bytes activeTab = SemicolonState_rawActiveTabIndex(semicolonState);
    if (activeTab < SemicolonState_rawTabCount(semicolonState))
        SemicolonEditorTab_setPreviewMode(SemicolonState_tabAt(semicolonState, activeTab), isPreview);
    SemicolonCache_save(semicolonState);
}

fn SemicolonState_toggleMarkdownPreview(SemicolonState *semicolonState) {
    if (semicolonState == nullptr)
        return;
    SemicolonState_setMarkdownPreview(semicolonState, !SemicolonState_rawIsMarkdownPreview(semicolonState));
}

bytes SemicolonState_getFileLineCount(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawFileLineCount(semicolonState) : 0u;
}

bytes SemicolonState_getTabCount(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawTabCount(semicolonState) : 0u;
}

bytes SemicolonState_getActiveTabIndex(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? SemicolonState_rawActiveTabIndex(semicolonState) : 0u;
}

;;GETTER
const utf8 *SemicolonState_getOpenFilePath(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? (*semicolonState).openFilePath : "";
}

;;GETTER
const utf8 *SemicolonState_getOpenFileName(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? (*semicolonState).openFileName : "";
}

;;GETTER
const utf8 *SemicolonState_getRailRootDirectory(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? (*semicolonState).railRootDirectory : "";
}

;;GETTER
const utf8 *SemicolonState_getRailLocationPath(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? (*semicolonState).railLocationPath : "";
}

fn SemicolonState_setRailLocationPath(SemicolonState *semicolonState, const utf8 *locationPath) {
    if (semicolonState == nullptr || locationPath == nullptr)
        return;
    (discard) snprintf(SemicolonState_railLocationMut(semicolonState), SEMICOLON_V2_MAX_PATH, "%s", locationPath);
}

;;GETTER
TerminalPanel *SemicolonState_getRootMainPanel(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? (*semicolonState).rootMainPanel : nullptr;
}

;;GETTER
TerminalTreeView *SemicolonState_getTreeView(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? (*semicolonState).treeView : nullptr;
}

;;GETTER
TerminalMarkdownView *SemicolonState_getMarkdownView(const SemicolonState *semicolonState) {
    return semicolonState != nullptr ? (*semicolonState).markdownView : nullptr;
}
