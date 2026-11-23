#include "vex.h"
#include "tui/v2/codecanvas.h"
#include "tui/v2/palette.h"
#include "nio/mem.h"
#include "oop/oop.h"
#include "format/terminal_style.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "nio/semicolon_memory.h"

;;FINAL
;;DECONSTRUCT
;;DEFINITION
/** Semicolon v2 code canvas and text editing pane.
 * Owns the line-number gutter, syntax pen mapping, markdown preview delegation,
 * action chips and cursor cell rendering. */
;;OVERVIEW
/** ========================================================================
 * CLASS: SemicolonCode (suite/projects/semicolon/src/tui/v2/codecanvas.c)
 * OWNS: file line buffers, line lengths, syntax instance and editor row pools.
 * BORROWS: SemicolonState, Determinant TerminalCanvas, SemicolonSyntax, TerminalMarkdownView.
 * CONVENTIONS: Descriptive cameled identifiers, zero -> operators, Memory_alloc.
 * ======================================================================== */

bool SemicolonCode_isMarkdownFile(const utf8 *fileName) {
    if (fileName == nullptr)
        return false;
    const utf8 *extensionPointer = strrchr(fileName, '.');
    return extensionPointer != nullptr && (strcasecmp(extensionPointer, ".md") == 0
                                           || strcasecmp(extensionPointer, ".markdown") == 0);
}

bytes SemicolonCode_lineNumberWidth(bytes lineCount) {
    bytes widthValue = SEMICOLON_V2_GUTTER_MIN_WIDTH;
    for (bytes largestNumber = lineCount; largestNumber >= 10u; largestNumber /= 10u)
        ++widthValue;
    return widthValue;
}

bytes SemicolonCode_visibleRows(bytes terminalHeight) {
    return terminalHeight > 2u ? terminalHeight - 2u : 0u;
}

static fn SemicolonCode_freeFileLines(SemicolonState *semicolonState) {
    if (semicolonState == nullptr)
        return;
    utf8 **fileLines = SemicolonState_fileLinesMut(semicolonState);
    bytes lineCount = SemicolonState_rawFileLineCount(semicolonState);
    if (fileLines != nullptr) {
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
    SemicolonState_setFileLineCount(semicolonState, 0u);
    SemicolonState_setFileLineCapacity(semicolonState, 0u);
}

static bool SemicolonCode_addLine(SemicolonState *semicolonState, const utf8 *lineText, bytes lineLength) {
    bytes lineCount = SemicolonState_rawFileLineCount(semicolonState);
    bytes lineCapacity = SemicolonState_fileLineCapacity(semicolonState);
    utf8 **fileLines = SemicolonState_fileLinesMut(semicolonState);
    bytes *fileLineLengths = SemicolonState_fileLineLengthsMut(semicolonState);

    if (lineCount == lineCapacity) {
        bytes nextCapacity = lineCapacity == 0u ? 256u : lineCapacity * 2u;
        utf8 **grownLines = (utf8**) MemoryArena_alloc(Semicolon_arena(), TYPE_BYTE_ARRAY, nextCapacity * sizeof(utf8*));
        bytes *grownLengths = (bytes*) MemoryArena_alloc(Semicolon_arena(), TYPE_BYTE_ARRAY, nextCapacity * sizeof(bytes));
        if (grownLines == nullptr || grownLengths == nullptr) {
            if (grownLines != nullptr)
                Memory_free(grownLines);
            if (grownLengths != nullptr)
                Memory_free(grownLengths);
            return false;
        }
        if (lineCount > 0u) {
            memcpy(grownLines, fileLines, lineCount * sizeof(utf8*));
            memcpy(grownLengths, fileLineLengths, lineCount * sizeof(bytes));
            Memory_free(fileLines);
            Memory_free(fileLineLengths);
        }
        SemicolonState_setFileLines(semicolonState, grownLines);
        SemicolonState_setFileLineLengths(semicolonState, grownLengths);
        SemicolonState_setFileLineCapacity(semicolonState, nextCapacity);
        fileLines = grownLines;
        fileLineLengths = grownLengths;
    }

    utf8 *allocatedLine = (utf8*) MemoryArena_alloc(Semicolon_arena(), TYPE_BYTE_ARRAY, lineLength + 1u);
    if (allocatedLine == nullptr)
        return false;
    memcpy(allocatedLine, lineText, lineLength);
    allocatedLine[lineLength] = '\0';

    fileLines[lineCount] = allocatedLine;
    fileLineLengths[lineCount] = lineLength;
    SemicolonState_setFileLineCount(semicolonState, lineCount + 1u);
    return true;
}

bool SemicolonCode_loadFile(SemicolonState *semicolonState, const utf8 *filePath) {
    if (semicolonState == nullptr || filePath == nullptr || *filePath == '\0')
        return false;

    struct stat fileStat;
    if (stat(filePath, &fileStat) != 0 || !S_ISREG(fileStat.st_mode))
        return false;

    FILE *filePointer = fopen(filePath, "rb");
    if (filePointer == nullptr)
        return false;

    SemicolonCode_freeFileLines(semicolonState);

    const utf8 *slashPointer = strrchr(filePath, '/');
    const utf8 *baseName = slashPointer != nullptr ? slashPointer + 1u : filePath;
    (discard) snprintf(SemicolonState_openFileNameMut(semicolonState), 256u, "%s", baseName);
    (discard) snprintf(SemicolonState_openFilePathMut(semicolonState), SEMICOLON_V2_MAX_PATH, "%s", filePath);

    utf8 readBuffer[4096];
    utf8 *accumulatedBytes = nullptr;
    bytes totalBytes = 0u;
    bytes readChunk = 0u;
    while ((readChunk = fread(readBuffer, 1u, sizeof readBuffer, filePointer)) > 0u) {
        utf8 *grownBytes = (utf8*) MemoryArena_alloc(Semicolon_arena(), TYPE_BYTE_ARRAY, totalBytes + readChunk + 1u);
        if (grownBytes == nullptr) {
            (discard) fclose(filePointer);
            if (accumulatedBytes != nullptr)
                Memory_free(accumulatedBytes);
            return false;
        }
        if (totalBytes > 0u) {
            memcpy(grownBytes, accumulatedBytes, totalBytes);
            Memory_free(accumulatedBytes);
        }
        memcpy(grownBytes + totalBytes, readBuffer, readChunk);
        totalBytes += readChunk;
        grownBytes[totalBytes] = '\0';
        accumulatedBytes = grownBytes;
    }
    (discard) fclose(filePointer);

    if (totalBytes > 0u && accumulatedBytes != nullptr) {
        bytes lineStartIndex = 0u;
        for (bytes byteIndex = 0u; byteIndex <= totalBytes; ++byteIndex) {
            if (byteIndex != totalBytes && accumulatedBytes[byteIndex] != '\n')
                continue;
            bytes lineEndIndex = byteIndex;
            if (byteIndex < totalBytes && lineEndIndex > lineStartIndex && accumulatedBytes[lineEndIndex - 1u] == '\r')
                --lineEndIndex;
            if (!SemicolonCode_addLine(semicolonState, accumulatedBytes + lineStartIndex, lineEndIndex - lineStartIndex)) {
                Memory_free(accumulatedBytes);
                SemicolonCode_freeFileLines(semicolonState);
                return false;
            }
            lineStartIndex = byteIndex + 1u;
        }
        Memory_free(accumulatedBytes);
    }

    if (SemicolonState_rawFileLineCount(semicolonState) == 0u) {
        if (!SemicolonCode_addLine(semicolonState, "", 0u))
            return false;
    }

    bytes lineCount = SemicolonState_rawFileLineCount(semicolonState);
    SemicolonState_setLineNumberWidth(semicolonState, SemicolonCode_lineNumberWidth(lineCount));
    bool isMd = SemicolonCode_isMarkdownFile(SemicolonState_openFileNameMut(semicolonState));
    SemicolonState_setIsMarkdownFile(semicolonState, isMd);
    SemicolonState_setRawMarkdownPreview(semicolonState, isMd);

    SemicolonSyntax *oldSyntax = SemicolonState_syntaxHighlighter(semicolonState);
    if (oldSyntax != nullptr) {
        SemicolonSyntax_free(oldSyntax);
        SemicolonState_setSyntaxHighlighter(semicolonState, nullptr);
    }

    utf8 **fileLines = SemicolonState_fileLinesMut(semicolonState);
    bytes *fileLineLengths = SemicolonState_fileLineLengthsMut(semicolonState);

    if (SemicolonSyntax_acceptsPath(filePath)) {
        SemicolonSyntax *newSyntax = SemicolonSyntax();
        SemicolonState_setSyntaxHighlighter(semicolonState, newSyntax);
        if (newSyntax != nullptr) {
            SemicolonState_setSyntaxCurrent(semicolonState, SemicolonSyntax_setLines(
                newSyntax, (const utf8 *const *) fileLines, fileLineLengths, lineCount));
        }
    }

    TerminalMarkdownView *oldMd = SemicolonState_getMarkdownView(semicolonState);
    if (oldMd != nullptr) {
        TerminalMarkdownView_free(oldMd);
        SemicolonState_setMarkdownView(semicolonState, nullptr);
    }

    if (isMd) {
        TerminalMarkdownView *newMd = TerminalMarkdownView();
        SemicolonState_setMarkdownView(semicolonState, newMd);
        if (newMd != nullptr) {
            (discard) TerminalMarkdownView_setSource(newMd, (const utf8 *const *) fileLines, lineCount);
            (discard) TerminalMarkdownView_setScroll(newMd, SemicolonState_editorScrollTop(semicolonState));
            (discard) TerminalMarkdownView_setScrollX(newMd, SemicolonState_editorScrollLeft(semicolonState));
        }
        (discard) SemicolonCode_setMarkdownMode(semicolonState, SemicolonState_rawIsMarkdownPreview(semicolonState));
    }

    return true;
}

fn SemicolonCode_syncVisibleRows(SemicolonState *semicolonState, bytes firstLineIndex,
                                   bytes leftColumnIndex, bytes visibleRowCount) {
    if (semicolonState == nullptr)
        return;

    bytes codeRowCount = SemicolonState_codeRowCount(semicolonState);
    bool isMdPreview = SemicolonState_rawIsMarkdownFile(semicolonState)
                       && SemicolonState_rawIsMarkdownPreview(semicolonState);
    bytes fileLineCount = SemicolonState_rawFileLineCount(semicolonState);
    bytes lineNumberWidth = SemicolonState_lineNumberWidth(semicolonState);
    utf8 **fileLines = SemicolonState_fileLinesMut(semicolonState);
    bytes *fileLineLengths = SemicolonState_fileLineLengthsMut(semicolonState);

    for (bytes rowIndex = 0u; rowIndex < codeRowCount; ++rowIndex) {
        TerminalText *gutterTextView = SemicolonState_gutterRowTextAt(semicolonState, rowIndex);
        TerminalText *codeTextView = SemicolonState_codeRowTextAt(semicolonState, rowIndex);
        if (gutterTextView == nullptr || codeTextView == nullptr)
            continue;

        if (isMdPreview) {
            (discard) TerminalText_setText(gutterTextView, "", 0u);
            (discard) TerminalText_setText(codeTextView, "", 0u);
            continue;
        }

        bytes currentLineIndex = firstLineIndex + rowIndex;
        if (rowIndex >= visibleRowCount || currentLineIndex >= fileLineCount) {
            (discard) TerminalText_setText(gutterTextView, "", 0u);
            (discard) TerminalText_setText(codeTextView, "", 0u);
            continue;
        }

        utf8 *gutterBuf = SemicolonState_gutterRowBufferAt(semicolonState, rowIndex);
        i32 writtenGutter = snprintf(gutterBuf, 32u, "  %*zu.",
                                     (i32) lineNumberWidth, currentLineIndex + 1u);
        if (writtenGutter < 0)
            writtenGutter = 0;

        (discard) TerminalText_setText(gutterTextView, gutterBuf, (bytes) writtenGutter);

        const utf8 *lineBytes = fileLines[currentLineIndex];
        bytes lineLength = fileLineLengths[currentLineIndex];
        bytes skipBytes = SemicolonUtil_bytesForCells(lineBytes, lineLength, leftColumnIndex);
        (discard) TerminalText_setText(codeTextView, lineBytes + skipBytes, lineLength - skipBytes);
    }
}

fn SemicolonCode_paintSyntax(SemicolonState *semicolonState, TerminalCanvas *terminalCanvas,
                               bytes firstLineIndex, bytes leftColumnIndex) {
    if (semicolonState == nullptr || terminalCanvas == nullptr
        || !SemicolonState_isSyntaxCurrent(semicolonState))
        return;
    SemicolonSyntax *syntax = SemicolonState_syntaxHighlighter(semicolonState);
    if (syntax == nullptr || (SemicolonState_rawIsMarkdownFile(semicolonState)
                              && SemicolonState_rawIsMarkdownPreview(semicolonState)))
        return;

    bytes firstRowY = 1u;
    bytes railOffset = SemicolonState_rawRailVisible(semicolonState)
                       ? SemicolonState_rawRailWidth(semicolonState) + 1u : 0u;
    bytes codeLeftX = railOffset + (SemicolonState_lineNumberWidth(semicolonState) + 3u) + 2u;
    bytes canvasWidth = TerminalCanvas_getWidth(terminalCanvas);
    bytes canvasHeight = TerminalCanvas_getHeight(terminalCanvas);
    if (codeLeftX >= canvasWidth || firstRowY >= canvasHeight)
        return;

    bytes visibleRowCount = SemicolonCode_visibleRows(canvasHeight);
    bytes codeRowCount = SemicolonState_codeRowCount(semicolonState);
    if (visibleRowCount > codeRowCount)
        visibleRowCount = codeRowCount;

    bytes fileLineCount = SemicolonState_rawFileLineCount(semicolonState);
    utf8 **fileLines = SemicolonState_fileLinesMut(semicolonState);
    bytes *fileLineLengths = SemicolonState_fileLineLengthsMut(semicolonState);
    u32 *fgPlane = TerminalCanvas_fgMut(terminalCanvas);
    u16 *stylesPlane = TerminalCanvas_stylesMut(terminalCanvas);
    bytes canvasX = TerminalCanvas_x(terminalCanvas);
    bytes canvasY = TerminalCanvas_y(terminalCanvas);
    bytes gridWidth = TerminalCanvas_gridWidth(terminalCanvas);

    for (bytes rowIndex = 0u; rowIndex < visibleRowCount && firstLineIndex + rowIndex < fileLineCount; ++rowIndex) {
        bytes currentLineIndex = firstLineIndex + rowIndex;
        const utf8 *lineText = fileLines[currentLineIndex];
        bytes lineLength = fileLineLengths[currentLineIndex];
        bytes byteOffset = SemicolonUtil_bytesForCells(lineText, lineLength, leftColumnIndex);
        bytes currentPixelX = codeLeftX;

        while (byteOffset < lineLength && currentPixelX < canvasWidth) {
            TerminalCanvasDecodedScalar decoded = TerminalCanvas_utf8Decode(lineText + byteOffset, lineLength - byteOffset);
            bytes cellWidth = decoded.bytes == 0u ? 1u : TerminalCanvas_widthOf(decoded.codepoint);
            TerminalPen syntaxPen = SemicolonSyntax_penAt(syntax, currentLineIndex, byteOffset);

            for (bytes cellIndex = 0u; cellIndex < cellWidth && currentPixelX + cellIndex < canvasWidth; ++cellIndex) {
                bytes gridIndex = (canvasY + firstRowY + rowIndex) * gridWidth
                                 + canvasX + currentPixelX + cellIndex;
                if (fgPlane != nullptr)
                    fgPlane[gridIndex] = syntaxPen.fg;
                if (stylesPlane != nullptr)
                    stylesPlane[gridIndex] = syntaxPen.style;
            }
            currentPixelX += cellWidth;
            byteOffset += decoded.bytes == 0u ? 1u : decoded.bytes;
        }
    }

    TerminalPanel *actionSubPanel = SemicolonState_actionSubPanel(semicolonState);
    if (actionSubPanel != nullptr && canvasWidth > codeLeftX && canvasHeight > firstRowY + 1u) {
        TerminalCanvas actionCanvas = TerminalCanvas_sub(terminalCanvas, codeLeftX, firstRowY,
                                                         canvasWidth - codeLeftX, canvasHeight - firstRowY - 1u);
        TerminalPanel_paint(actionSubPanel, &actionCanvas);
    }
}

fn SemicolonCode_paintMarkdownPreview(SemicolonState *semicolonState, TerminalCanvas *terminalCanvas) {
    if (semicolonState == nullptr || terminalCanvas == nullptr
        || !SemicolonState_rawIsMarkdownFile(semicolonState)
        || !SemicolonState_rawIsMarkdownPreview(semicolonState))
        return;
    TerminalMarkdownView *markdownView = SemicolonState_getMarkdownView(semicolonState);
    if (markdownView == nullptr)
        return;

    bytes canvasWidth = TerminalCanvas_getWidth(terminalCanvas);
    bytes canvasHeight = TerminalCanvas_getHeight(terminalCanvas);
    bytes contentX = (SemicolonState_rawRailVisible(semicolonState)
                      ? SemicolonState_rawRailWidth(semicolonState) : 0u) + 3u;
    bytes contentY = 1u + 3u;
    if (contentX >= canvasWidth || contentY >= canvasHeight || canvasHeight - contentY < 2u)
        return;

    bytes contentWidth = canvasWidth - contentX;
    bytes contentHeight = canvasHeight - contentY - 1u;
    TerminalCanvas contentCanvas = TerminalCanvas_sub(terminalCanvas, contentX, contentY, contentWidth, contentHeight);

    if (!TerminalMarkdownView_setViewport(markdownView, contentWidth))
        return;
    (discard) TerminalMarkdownView_setVisibleRows(markdownView, contentHeight);
    TerminalCanvas_fill(&contentCanvas, ' ', TerminalPen());
    TerminalMarkdownView_render(markdownView, &contentCanvas);
}

fn SemicolonCode_paintCursor(SemicolonState *semicolonState, TerminalCanvas *terminalCanvas,
                               bytes firstLineIndex, bytes leftColumnIndex) {
    if (semicolonState == nullptr || terminalCanvas == nullptr
        || !SemicolonState_isCursorVisible(semicolonState)
        || (SemicolonState_rawIsMarkdownFile(semicolonState)
            && SemicolonState_rawIsMarkdownPreview(semicolonState)))
        return;
    bytes cursorLineIndex = SemicolonState_cursorLineIndex(semicolonState);
    if (cursorLineIndex < firstLineIndex)
        return;

    bytes relativeLineY = cursorLineIndex - firstLineIndex;
    if (relativeLineY >= SemicolonCode_visibleRows(TerminalCanvas_getHeight(terminalCanvas)))
        return;

    const utf8 *lineBytes = SemicolonState_fileLinesMut(semicolonState)[cursorLineIndex];
    bytes cursorCells = SemicolonUtil_cellsOf(lineBytes, SemicolonState_cursorByteOffset(semicolonState));
    if (cursorCells < leftColumnIndex)
        return;

    bytes railOffset = SemicolonState_rawRailVisible(semicolonState)
                       ? SemicolonState_rawRailWidth(semicolonState) + 1u : 0u;
    bytes codeLeftX = railOffset + (SemicolonState_lineNumberWidth(semicolonState) + 3u) + 2u;
    bytes cursorPixelX = codeLeftX + (cursorCells - leftColumnIndex);
    bytes cursorPixelY = 1u + relativeLineY;

    if (cursorPixelX < TerminalCanvas_getWidth(terminalCanvas) && cursorPixelY < TerminalCanvas_getHeight(terminalCanvas)) {
        bytes gridIndex = (TerminalCanvas_y(terminalCanvas) + cursorPixelY) * TerminalCanvas_gridWidth(terminalCanvas)
                         + TerminalCanvas_x(terminalCanvas) + cursorPixelX;
        u16 *stylesPlane = TerminalCanvas_stylesMut(terminalCanvas);
        if (stylesPlane != nullptr)
            stylesPlane[gridIndex] |= TERMINAL_STYLE_REVERSE;
    }
}

TerminalPanel *createCodePanel(SemicolonState *semicolonState) {
    TerminalPanel *editorPanel = TerminalPanel();
    TerminalPanel *gutterPanel = TerminalPanel();
    TerminalPanel *rowsPanel = TerminalPanel();
    TerminalPanel *actionsPanel = TerminalPanel();
    TerminalPanel *codeAreaPanel = TerminalPanel();
    if (editorPanel == nullptr || gutterPanel == nullptr || rowsPanel == nullptr
        || actionsPanel == nullptr || codeAreaPanel == nullptr) {
        if (editorPanel != nullptr)
            TerminalPanel_free(editorPanel);
        if (gutterPanel != nullptr)
            TerminalPanel_free(gutterPanel);
        if (rowsPanel != nullptr)
            TerminalPanel_free(rowsPanel);
        if (actionsPanel != nullptr)
            TerminalPanel_free(actionsPanel);
        if (codeAreaPanel != nullptr)
            TerminalPanel_free(codeAreaPanel);
        return nullptr;
    }

    if (!TerminalPanel_setLayout(editorPanel, TERMINAL_PANEL_FLEX)
        || !TerminalPanel_setLayout(gutterPanel, TERMINAL_PANEL_FLEX)
        || !TerminalPanel_setLayout(rowsPanel, TERMINAL_PANEL_FLEX)
        || !TerminalPanel_setLayout(actionsPanel, TERMINAL_PANEL_FLEX)
        || !TerminalPanel_setLayout(codeAreaPanel, TERMINAL_PANEL_LAYERED)) {
        TerminalPanel_free(editorPanel);
        TerminalPanel_free(gutterPanel);
        TerminalPanel_free(rowsPanel);
        TerminalPanel_free(actionsPanel);
        TerminalPanel_free(codeAreaPanel);
        return nullptr;
    }

    for (bytes rowIndex = 0u; rowIndex < SEMICOLON_V2_MAX_ROWS; ++rowIndex) {
        TerminalText *numberTextView = TerminalText("");
        TerminalText *lineTextView = TerminalText("");
        if (numberTextView == nullptr || lineTextView == nullptr
            || !TerminalPanel_addText(gutterPanel, numberTextView,
                                      TerminalAnchor_2(TERMINAL_ANCHOR_BAND_TOP, 1u)).generation
            || !TerminalPanel_addText(rowsPanel, lineTextView,
                                      TerminalAnchor_2(TERMINAL_ANCHOR_BAND_TOP, 1u)).generation) {
            if (numberTextView != nullptr)
                TerminalText_free(numberTextView);
            if (lineTextView != nullptr)
                TerminalText_free(lineTextView);
            TerminalPanel_free(editorPanel);
            TerminalPanel_free(gutterPanel);
            TerminalPanel_free(rowsPanel);
            TerminalPanel_free(actionsPanel);
            TerminalPanel_free(codeAreaPanel);
            return nullptr;
        }
        (discard) TerminalText_setForegroundColor(numberTextView, SEMICOLON_V2_GUTTER);
        (discard) TerminalText_setForegroundColor(lineTextView, SEMICOLON_V2_TEXT);
        SemicolonState_setGutterRowTextAt(semicolonState, rowIndex, numberTextView);
        SemicolonState_setCodeRowTextAt(semicolonState, rowIndex, lineTextView);
    }
    SemicolonState_setCodeRowCount(semicolonState, SEMICOLON_V2_MAX_ROWS);

    TerminalPanel *hintRowPanel = TerminalPanel();
    TerminalPanel *modeRowPanel = TerminalPanel();
    if (hintRowPanel == nullptr || modeRowPanel == nullptr
        || !TerminalPanel_setLayout(hintRowPanel, TERMINAL_PANEL_FLEX)
        || !TerminalPanel_setLayout(modeRowPanel, TERMINAL_PANEL_FLEX)) {
        if (hintRowPanel != nullptr)
            TerminalPanel_free(hintRowPanel);
        if (modeRowPanel != nullptr)
            TerminalPanel_free(modeRowPanel);
        TerminalPanel_free(editorPanel);
        TerminalPanel_free(gutterPanel);
        TerminalPanel_free(rowsPanel);
        TerminalPanel_free(actionsPanel);
        TerminalPanel_free(codeAreaPanel);
        return nullptr;
    }

    const utf8 *hintLabel = SemicolonState_rawIsNerdIcons(semicolonState) ? "\uf071 off" : "! off";
    TerminalText *hintChip = TerminalText(hintLabel);
    (discard) TerminalText_setBrackets(hintChip, '[', ']');
    (discard) TerminalText_setForegroundColor(hintChip, SEMICOLON_V2_MUTED);
    SemicolonState_setHintChipText(semicolonState, hintChip);
    (discard) TerminalPanel_addText(hintRowPanel, hintChip, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_RIGHT, 9u));

    bool isMd = SemicolonState_rawIsMarkdownFile(semicolonState);
    TerminalText *previewChip = TerminalText(isMd ? " Preview" : "");
    TerminalText *codeChip = TerminalText(isMd ? " Code" : "");
    if (isMd) {
        (discard) TerminalText_setBrackets(previewChip, '[', ']');
        (discard) TerminalText_setBrackets(codeChip, '[', ']');
    }
    (discard) TerminalText_setForegroundColor(previewChip, SEMICOLON_V2_MUTED);
    (discard) TerminalText_setForegroundColor(codeChip, SEMICOLON_V2_MUTED);
    SemicolonState_setPreviewModeChipText(semicolonState, previewChip);
    SemicolonState_setCodeModeChipText(semicolonState, codeChip);

    (discard) TerminalPanel_addText(modeRowPanel, previewChip, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_RIGHT, 11u));
    (discard) TerminalPanel_addText(modeRowPanel, codeChip, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_RIGHT, 9u));

    (discard) TerminalPanel_addPanel(actionsPanel, hintRowPanel, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_TOP, 1u));
    (discard) TerminalPanel_addPanel(actionsPanel, modeRowPanel, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_TOP, 1u));

    (discard) TerminalPanel_addPanel(codeAreaPanel, rowsPanel, TerminalAnchor_0());
    (discard) TerminalPanel_addPanel(codeAreaPanel, actionsPanel, TerminalAnchor_0());

    TerminalText *gapTextView = TerminalText("  ");
    (discard) TerminalText_setForegroundColor(gapTextView, SEMICOLON_V2_TEXT);

    bytes gutterWidth = SemicolonState_lineNumberWidth(semicolonState) + 3u;
    SemicolonState_setGutterChildId(semicolonState, TerminalPanel_addPanel(
        editorPanel, gutterPanel, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, gutterWidth)));
    (discard) TerminalPanel_addText(editorPanel, gapTextView, TerminalAnchor_2(TERMINAL_ANCHOR_BAND_LEFT, 2u));
    (discard) TerminalPanel_addPanel(editorPanel, codeAreaPanel, TerminalAnchor_0());

    SemicolonState_setGutterSubPanel(semicolonState, gutterPanel);
    SemicolonState_setActionSubPanel(semicolonState, actionsPanel);
    SemicolonState_setEditorSubPanel(semicolonState, editorPanel);
    SemicolonState_setCodePanel(semicolonState, editorPanel);
    if (isMd)
        (discard) SemicolonCode_setMarkdownMode(semicolonState, SemicolonState_rawIsMarkdownPreview(semicolonState));
    return editorPanel;
}

bool SemicolonCode_setMarkdownMode(SemicolonState *semicolonState, bool isPreviewMode) {
    if (semicolonState == nullptr || !SemicolonState_rawIsMarkdownFile(semicolonState))
        return false;
    SemicolonState_setRawMarkdownPreview(semicolonState, isPreviewMode);
    TerminalMarkdownView *markdownView = SemicolonState_getMarkdownView(semicolonState);
    if (isPreviewMode && markdownView != nullptr) {
        (discard) TerminalMarkdownView_setScroll(markdownView, SemicolonState_editorScrollTop(semicolonState));
        (discard) TerminalMarkdownView_setScrollX(markdownView, SemicolonState_editorScrollLeft(semicolonState));
    }
    TerminalText *codeModeChip = SemicolonState_codeModeChipText(semicolonState);
    if (codeModeChip != nullptr) {
        (discard) TerminalText_setForegroundColor(
            codeModeChip, isPreviewMode ? SEMICOLON_V2_MUTED : SEMICOLON_V2_ACCENT);
        (discard) TerminalText_setBackgroundColor(
            codeModeChip, isPreviewMode ? TERMINAL_COLOR_DEFAULT : SEMICOLON_V2_SELECTION);
    }
    TerminalText *previewModeChip = SemicolonState_previewModeChipText(semicolonState);
    if (previewModeChip != nullptr) {
        (discard) TerminalText_setForegroundColor(
            previewModeChip, isPreviewMode ? SEMICOLON_V2_ACCENT : SEMICOLON_V2_MUTED);
        (discard) TerminalText_setBackgroundColor(
            previewModeChip, isPreviewMode ? SEMICOLON_V2_SELECTION : TERMINAL_COLOR_DEFAULT);
    }
    return true;
}

bool SemicolonCode_handleActionClick(SemicolonState *semicolonState, bytes clickX, bytes clickY) {
    if (semicolonState == nullptr)
        return false;
    bytes totalWidth = SemicolonState_rawTerminalWidth(semicolonState);
    if (totalWidth == 0u)
        return false;
    if (clickY == 1u) {
        if (totalWidth >= 9u && clickX >= totalWidth - 9u && clickX < totalWidth) {
            return true;
        }
    }
    if (clickY == 2u && SemicolonState_rawIsMarkdownFile(semicolonState)) {
        bytes previewStart = totalWidth >= 11u ? totalWidth - 11u : 0u;
        bytes codeStart = totalWidth >= 20u ? totalWidth - 20u : 0u;
        if (clickX >= codeStart && clickX < previewStart) {
            return SemicolonCode_setMarkdownMode(semicolonState, false);
        }
        if (clickX >= previewStart && clickX < totalWidth) {
            return SemicolonCode_setMarkdownMode(semicolonState, true);
        }
    }
    return false;
}
