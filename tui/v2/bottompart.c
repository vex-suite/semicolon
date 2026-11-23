#include "vex.h"
#include "tui/v2/bottompart.h"
#include "tui/v2/palette.h"
#include "ui/text/terminal_breadcrumb.h"
#include "format/terminal_style.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

;;DEFINITION
/** Semicolon v2 status footer and breadcrumb bar.
 * Consumes Determinant's TerminalBreadcrumb for bounded path hierarchy display
 * and renders modal badges alongside system chips. */
;;OVERVIEW
/** ========================================================================
 * CLASS: SemicolonFooter (suite/projects/semicolon/src/tui/v2/bottompart.c)
 * OWNS: footer label text objects and status chip updates.
 * BORROWS: SemicolonState, Determinant TerminalPanel, TerminalText, TerminalBreadcrumb.
 * CONVENTIONS: Descriptive cameled identifiers, zero -> operators, Memory_alloc.
 * ======================================================================== */

fn SemicolonFooter_updateBreadcrumb(SemicolonState *semicolonState, const utf8 *filePath) {
    if (semicolonState == nullptr || filePath == nullptr)
        return;

    TerminalBreadcrumb breadcrumbHelper = TerminalBreadcrumb_4(
        SemicolonState_getRailRootDirectory(semicolonState), filePath, " › ", 44u);
    utf8 *breadcrumbBuf = SemicolonState_breadcrumbBufferMut(semicolonState);
    (discard) TerminalBreadcrumb_format(&breadcrumbHelper, breadcrumbBuf, 512u);

    TerminalText *crumbText = SemicolonState_breadcrumbText(semicolonState);
    if (crumbText != nullptr) {
        (discard) TerminalText_setText(crumbText, breadcrumbBuf, strlen(breadcrumbBuf));
    }
}

fn SemicolonFooter_updateClock(SemicolonState *semicolonState) {
    if (semicolonState == nullptr)
        return;
    timestamp rawClockTime = time(nullptr);
    struct tm *localCalendarTime = localtime(&rawClockTime);
    utf8 *timeBuf = SemicolonState_timeChipBufferMut(semicolonState);
    if (localCalendarTime != nullptr) {
        struct tm cal = *localCalendarTime;
        (discard) snprintf(timeBuf, 32u, "%02d:%02d:%02d",
                        cal.tm_hour, cal.tm_min, cal.tm_sec);
    } else {
        (discard) snprintf(timeBuf, 32u, "--:--:--");
    }
    TerminalText *timeText = SemicolonState_timeChipText(semicolonState);
    if (timeText != nullptr) {
        (discard) TerminalText_setText(timeText, timeBuf, strlen(timeBuf));
    }
}

fn SemicolonFooter_updateCursor(SemicolonState *semicolonState, bytes lineNumber, bytes columnNumber) {
    if (semicolonState == nullptr)
        return;
    utf8 *lineBuf = SemicolonState_lineChipBufferMut(semicolonState);
    (discard) snprintf(lineBuf, 32u, "ln:%zu:%zu", lineNumber, columnNumber);
    TerminalText *lineText = SemicolonState_lineChipText(semicolonState);
    if (lineText != nullptr) {
        (discard) TerminalText_setText(lineText, lineBuf, strlen(lineBuf));
    }
}

TerminalPanel *createFooterPanel(SemicolonState *semicolonState) {
    TerminalPanel *footerPanel = TerminalPanel();
    if (footerPanel == nullptr)
        return nullptr;
    if (!TerminalPanel_setLayout(footerPanel, TERMINAL_PANEL_FLEX)) {
        TerminalPanel_free(footerPanel);
        return nullptr;
    }

    TerminalText *codeBadge = TerminalText("();");
    TerminalText *agentsBadge = TerminalText(">w<");
    TerminalText *spacerOne = TerminalText(" ");
    if (codeBadge == nullptr || agentsBadge == nullptr || spacerOne == nullptr) {
        if (codeBadge != nullptr)
            TerminalText_free(codeBadge);
        if (agentsBadge != nullptr)
            TerminalText_free(agentsBadge);
        if (spacerOne != nullptr)
            TerminalText_free(spacerOne);
        TerminalPanel_free(footerPanel);
        return nullptr;
    }

    (discard) TerminalText_setBrackets(codeBadge, '[', ']');
    (discard) TerminalText_setForegroundColor(codeBadge, SEMICOLON_V2_ACCENT);
    (discard) TerminalText_setBackgroundColor(codeBadge, SEMICOLON_V2_SELECTION);

    (discard) TerminalText_setBrackets(agentsBadge, '[', ']');
    (discard) TerminalText_setForegroundColor(agentsBadge, SEMICOLON_V2_MUTED);

    (discard) TerminalText_setForegroundColor(spacerOne, SEMICOLON_V2_TEXT);

    SemicolonState_setCodeModeBadgeText(semicolonState, codeBadge);
    SemicolonState_setAgentsModeBadgeText(semicolonState, agentsBadge);

    (discard) TerminalPanel_addText(footerPanel, codeBadge, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, 5u));
    (discard) TerminalPanel_addText(footerPanel, agentsBadge, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, 5u));
    (discard) TerminalPanel_addText(footerPanel, spacerOne, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, 1u));

    const utf8 *openPath = SemicolonState_getOpenFilePath(semicolonState);
    const utf8 *openName = SemicolonState_getOpenFileName(semicolonState);
    const utf8 *openPathPointer = openPath[0] != '\0' ? openPath : openName;
    const utf8 *rootDir = SemicolonState_getRailRootDirectory(semicolonState);
    TerminalBreadcrumb initialBreadcrumb = TerminalBreadcrumb_4(
        rootDir, openPathPointer, " › ", 44u);
    utf8 *breadcrumbBuf = SemicolonState_breadcrumbBufferMut(semicolonState);
    (discard) TerminalBreadcrumb_format(&initialBreadcrumb, breadcrumbBuf, 512u);

    TerminalText *crumbText = TerminalText(breadcrumbBuf);
    if (crumbText != nullptr) {
        (discard) TerminalText_setBrackets(crumbText, '[', ']');
        (discard) TerminalText_setForegroundColor(crumbText, SEMICOLON_V2_TEXT);
        SemicolonState_setBreadcrumbText(semicolonState, crumbText);
        (discard) TerminalPanel_addText(footerPanel, crumbText, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, 44u));
    }

    TerminalText *encodingChip = TerminalText("utf-8");
    TerminalText *spacerRightOne = TerminalText(" ");
    utf8 *timeBuf = SemicolonState_timeChipBufferMut(semicolonState);
    (discard) snprintf(timeBuf, 32u, "--:--:--");
    TerminalText *timeChip = TerminalText(timeBuf);
    TerminalText *spacerRightTwo = TerminalText(" ");
    utf8 *lineBuf = SemicolonState_lineChipBufferMut(semicolonState);
    (discard) snprintf(lineBuf, 32u, "ln:1:1");
    TerminalText *lineChip = TerminalText(lineBuf);
    TerminalText *spacerRightThree = TerminalText(" ");

    const utf8 *slashPointer = strrchr(rootDir, '/');
    const utf8 *rootBaseName = slashPointer != nullptr ? slashPointer + 1u : rootDir;
    if (*rootBaseName == '\0')
        rootBaseName = "root";
    utf8 *projectBuf = SemicolonState_projectChipBufferMut(semicolonState);
    (discard) snprintf(projectBuf, 64u, "%s", rootBaseName);
    TerminalText *projectChip = TerminalText(projectBuf);

    if (encodingChip != nullptr) {
        (discard) TerminalText_setBrackets(encodingChip, '[', ']');
        (discard) TerminalText_setForegroundColor(encodingChip, SEMICOLON_V2_MUTED);
        SemicolonState_setEncodingChipText(semicolonState, encodingChip);
        (discard) TerminalPanel_addText(footerPanel, encodingChip, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_RIGHT, 7u));
    }
    if (spacerRightOne != nullptr)
        (discard) TerminalPanel_addText(footerPanel, spacerRightOne, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_RIGHT, 1u));

    if (timeChip != nullptr) {
        (discard) TerminalText_setBrackets(timeChip, '[', ']');
        (discard) TerminalText_setForegroundColor(timeChip, SEMICOLON_V2_MUTED);
        SemicolonState_setTimeChipText(semicolonState, timeChip);
        (discard) TerminalPanel_addText(footerPanel, timeChip, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_RIGHT, 10u));
    }
    if (spacerRightTwo != nullptr)
        (discard) TerminalPanel_addText(footerPanel, spacerRightTwo, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_RIGHT, 1u));

    if (lineChip != nullptr) {
        (discard) TerminalText_setBrackets(lineChip, '[', ']');
        (discard) TerminalText_setForegroundColor(lineChip, SEMICOLON_V2_MUTED);
        SemicolonState_setLineChipText(semicolonState, lineChip);
        (discard) TerminalPanel_addText(footerPanel, lineChip, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_RIGHT, 12u));
    }
    if (spacerRightThree != nullptr)
        (discard) TerminalPanel_addText(footerPanel, spacerRightThree, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_RIGHT, 1u));

    if (projectChip != nullptr) {
        (discard) TerminalText_setBrackets(projectChip, '[', ']');
        (discard) TerminalText_setForegroundColor(projectChip, SEMICOLON_V2_MUTED);
        SemicolonState_setProjectChipText(semicolonState, projectChip);
        (discard) TerminalPanel_addText(footerPanel, projectChip, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_RIGHT, 16u));
    }

    SemicolonFooter_updateClock(semicolonState);
    SemicolonState_setFooterPanel(semicolonState, footerPanel);
    return footerPanel;
}
