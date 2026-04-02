#include <windows.h>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include "PieceTable.cpp"

class TextRenderer {
    public:
        struct LineInfo {
            int startPos;
            int yPos;
        };

        TextRenderer() {
            lines.push_back({0, 0});
            
            NONCLIENTMETRICS ncm;
            ncm.cbSize = sizeof(NONCLIENTMETRICS);
            SystemParametersInfo(SPI_GETNONCLIENTMETRICS, sizeof(NONCLIENTMETRICS), &ncm, 0);

            LOGFONT lfNormal = ncm.lfMessageFont;
            
            LOGFONT lfBold = lfNormal;
            lfBold.lfWeight = FW_BOLD;

            LOGFONT lfItalic = lfNormal;
            lfItalic.lfItalic = TRUE;

            LOGFONT lfBoldItalic = lfBold;
            lfBoldItalic.lfItalic = TRUE;

            hFontNormal = CreateFontIndirect(&lfNormal);
            hFontBold = CreateFontIndirect(&lfBold);
            hFontItalic = CreateFontIndirect(&lfItalic);
            hFontBoldItalic = CreateFontIndirect(&lfBoldItalic);
        }

        ~TextRenderer() {
            DeleteObject(hFontNormal);
            DeleteObject(hFontBold);
            DeleteObject(hFontItalic);
            DeleteObject(hFontBoldItalic);
        }

        void InvalidateCache(const PieceTable& table, int pos) {
            cachedText = table.get_text();
            if (lines.empty()) return;
            
            // 找到包含被修改字�?pos 的那一�?
            auto it = std::upper_bound(lines.begin(), lines.end(), pos,
                [](int p, const LineInfo& line) { return p < line.startPos; });
            
            if (it != lines.begin()) {
                --it;
            }
            // 失效策略：仅标记受影响行之后的索引为 dirty，保留此前稳定的布局历史
            lines.erase(it + 1, lines.end());
        }

        void EnsureLayout(HDC hdc, const PieceTable& table, int maxWidth) {
            int lineHeight = get_line_height(hdc);

            if (maxWidth != validLineWidth) {
                lines.clear();
                lines.push_back({0, 0});
                validLineWidth = maxWidth;
            }

            if (lines.empty()) {
                lines.push_back({0, 0});
            }

            int currentStart = lines.back().startPos;
            if (currentStart >= (int)cachedText.length()) {
                if (currentStart > 0 && currentStart == (int)cachedText.length() && cachedText.back() == '\n') {
                    // 末尾显式换行的状�?
                } else if (currentStart > (int)cachedText.length()) {
                    lines.clear();
                    lines.push_back({0, 0});
                    currentStart = 0;
                } else {
                    return;
                }
            }

            int curX = 0;
            int curPos = currentStart;
            int currentY = lines.back().yPos;

            // 增量式延迟测距：只从被销毁（dirty）之后的起始点开始测距与分行
            while (curPos < (int)cachedText.length()) {
                int wordStart = curPos;
                int wordEnd = wordStart;
                char c = cachedText[wordEnd];
                
                uint8_t currentStyle = table.get_style_at(wordStart);
                int styleBoundary = table.get_style_boundary(wordStart);

                if (c == ' ' || c == '\t' || c == '\n') {
                    wordEnd++;
                } else if (c == '.' || c == ',' || c == '!' || c == '?' || c == ';' || c == ':') {
                    wordEnd++;
                } else if (IsDBCSLeadByte(c)) {
                    wordEnd += 2;
                    if (wordEnd > (int)cachedText.length()) wordEnd = cachedText.length();
                } else {
                    while (wordEnd < (int)cachedText.length() && wordEnd < styleBoundary) {
                        char nextC = cachedText[wordEnd];
                        if (nextC == ' ' || nextC == '\t' || nextC == '\n' || 
                            nextC == '.' || nextC == ',' || nextC == '!' || 
                            nextC == '?' || nextC == ';' || nextC == ':') {
                            break;
                        }
                        if (IsDBCSLeadByte(nextC)) break;
                        wordEnd++;
                    }
                }
                
                if (wordEnd > styleBoundary) wordEnd = styleBoundary;

                std::string word = cachedText.substr(wordStart, wordEnd - wordStart);
                int w = measure_word(hdc, word, currentStyle);

                if (word == "\n") {
                    curX = 0;
                    curPos = wordEnd;
                    currentY += lineHeight;
                    lines.push_back({curPos, currentY});
                    continue;
                }

                if (curX + w > maxWidth) {
                    if (w > maxWidth || curX == 0) {
                        int start = 0;
                        while (start < (int)word.size()) {
                            int charLen = IsDBCSLeadByte(word[start]) ? 2 : 1;
                            if (start + charLen > (int)word.size()) charLen = 1;
                            
                            int end = start + charLen;
                            int last_fit = start;
                            int remaining_width = maxWidth - curX;

                            while (end <= (int)word.size()) {
                                SIZE sz;
                                HFONT hOld = SelectFontForStyle(hdc, currentStyle);
                                GetTextExtentPoint32A(hdc, word.c_str() + start, end - start, &sz);
                                SelectObject(hdc, hOld);
                                if (sz.cx > remaining_width) break;
                                last_fit = end;
                                
                                if (end < (int)word.size()) {
                                    int nextCharLen = IsDBCSLeadByte(word[end]) ? 2 : 1;
                                    if (end + nextCharLen > (int)word.size()) nextCharLen = 1;
                                    end += nextCharLen;
                                } else {
                                    break;
                                }
                            }

                            if (last_fit == start) {
                                if (curX > 0) {
                                    // Try on the next line
                                    curX = 0;
                                    currentY += lineHeight;
                                    lines.push_back({wordStart + start, currentY});
                                    continue;
                                } else {
                                    // Even on a new line it doesn't fit, force place it to avoid infinite loop
                                    last_fit = start + charLen;
                                }
                            }

                            SIZE sz;
                            HFONT hOld = SelectFontForStyle(hdc, currentStyle);
                            GetTextExtentPoint32A(hdc, word.c_str() + start, last_fit - start, &sz);
                            SelectObject(hdc, hOld);
                            curX += sz.cx;
                            start = last_fit;

                            if (start < (int)word.size()) {
                                curX = 0;
                                currentY += lineHeight;
                                lines.push_back({wordStart + start, currentY});
                            }
                        }
                    } else {
                        curX = w;
                        currentY += lineHeight;
                        lines.push_back({wordStart, currentY});
                    }
                } else {
                    curX += w;
                }

                curPos = wordEnd;
            }
        }

        void Draw(HDC hdc, const PieceTable& table, int x, int y, int maxWidth, int selStart = -1, int selEnd = -1) {
            EnsureLayout(hdc, table, maxWidth);
            
            RECT clipBox;
            GetClipBox(hdc, &clipBox);

            // 空间检索优化：利用二分查找快速定位当前视口首行对应的 Piece 节点
            auto itStart = std::lower_bound(lines.begin(), lines.end(), clipBox.top - y, 
                [](const LineInfo& line, int targetY) { return line.yPos < targetY; });
            
            if (itStart != lines.begin()) --itStart; // 向前包容一行以防顶层截�?

            auto itEnd = std::lower_bound(lines.begin(), lines.end(), clipBox.bottom - y, 
                [](const LineInfo& line, int targetY) { return line.yPos <= targetY; });
            if (itEnd != lines.end()) ++itEnd;

            COLORREF oldBk = GetBkColor(hdc);
            COLORREF oldTxt = GetTextColor(hdc);
            COLORREF selBk = GetSysColor(COLOR_HIGHLIGHT);
            COLORREF selTxt = GetSysColor(COLOR_HIGHLIGHTTEXT);
            int oldMode = GetBkMode(hdc);
            SetBkMode(hdc, TRANSPARENT);

            // 视口剪裁：仅对当前视口高度范围内�?Piece 段执�?DrawText (以行为单位合并输出更疾�?
            for (auto it = itStart; it != itEnd && it != lines.end(); ++it) {
                int startPos = it->startPos;
                int endPos = (it + 1 != lines.end()) ? (it + 1)->startPos : (int)cachedText.length();
                
                int drawLen = endPos - startPos;
                bool hasNewline = false;
                if (drawLen > 0 && cachedText[startPos + drawLen - 1] == '\n') {
                    drawLen--;
                    hasNewline = true;
                }
                
                int currentX = x;
                int currentY = y + it->yPos;

                // 检查选区交集
                int s = -1, e = -1;
                if (selStart != -1 && selEnd != -1 && selStart < selEnd) {
                    s = std::max(startPos, selStart);
                    e = std::min(startPos + drawLen, selEnd);
                }

                int pieceStart = startPos;
                while (pieceStart < startPos + drawLen) {
                    uint8_t style = table.get_style_at(pieceStart);
                    int styleEnd = table.get_style_boundary(pieceStart);
                    int pieceEnd = min(startPos + drawLen, styleEnd);
                    int pieceLen = pieceEnd - pieceStart;
                    
                    HFONT hOld = SelectFontForStyle(hdc, style);

                    int pStart = pieceStart;
                    int pEnd = pieceEnd;
                    
                    int intersectS = max(pStart, s);
                    int intersectE = min(pEnd, e);

                    if (intersectS < intersectE && s != -1) {
                        if (pStart < intersectS) {
                            int len = intersectS - pStart;
                            SetTextColor(hdc, oldTxt);
                            SetBkColor(hdc, oldBk);
                            SetBkMode(hdc, TRANSPARENT);
                            TextOutA(hdc, currentX, currentY, cachedText.c_str() + pStart, len);
                            SIZE sz;
                            GetTextExtentPoint32A(hdc, cachedText.c_str() + pStart, len, &sz);
                            currentX += sz.cx;
                        }

                        {
                            int len = intersectE - intersectS;
                            SetTextColor(hdc, selTxt);
                            SetBkColor(hdc, selBk);
                            SetBkMode(hdc, OPAQUE);
                            TextOutA(hdc, currentX, currentY, cachedText.c_str() + intersectS, len);
                            SIZE sz;
                            GetTextExtentPoint32A(hdc, cachedText.c_str() + intersectS, len, &sz);
                            currentX += sz.cx;
                            SetBkMode(hdc, TRANSPARENT);
                        }

                        if (intersectE < pEnd) {
                            int len = pEnd - intersectE;
                            SetTextColor(hdc, oldTxt);
                            SetBkColor(hdc, oldBk);
                            SetBkMode(hdc, TRANSPARENT);
                            TextOutA(hdc, currentX, currentY, cachedText.c_str() + intersectE, len);
                            SIZE sz;
                            GetTextExtentPoint32A(hdc, cachedText.c_str() + intersectE, len, &sz);
                            currentX += sz.cx;
                        }
                    } else {
                        SetTextColor(hdc, oldTxt);
                        SetBkColor(hdc, oldBk);
                        SetBkMode(hdc, TRANSPARENT);
                        TextOutA(hdc, currentX, currentY, cachedText.c_str() + pStart, pieceLen);
                        SIZE sz;
                        GetTextExtentPoint32A(hdc, cachedText.c_str() + pStart, pieceLen, &sz);
                        currentX += sz.cx;
                    }

                    SelectObject(hdc, hOld);
                    pieceStart = pieceEnd;
                }

                // 绘制换行符选中效果(光标宽度的色�?
                if (hasNewline && selStart <= (startPos + drawLen) && selEnd > (startPos + drawLen)) {
                    HFONT hOld = SelectFontForStyle(hdc, PieceTable::STYLE_NORMAL);
                    SIZE sz;
                    GetTextExtentPoint32A(hdc, " ", 1, &sz);
                    SelectObject(hdc, hOld);
                    RECT r = {currentX, currentY, currentX + sz.cx, currentY + get_line_height(hdc)};
                    HBRUSH hBrush = CreateSolidBrush(selBk);
                    FillRect(hdc, &r, hBrush);
                    DeleteObject(hBrush);
                }
            }
            SetBkMode(hdc, oldMode);
            SetTextColor(hdc, oldTxt);
            SetBkColor(hdc, oldBk);
        }

        int GetLineHeight(HDC hdc) {
            return get_line_height(hdc);
        }

        int GetTotalHeight(HDC hdc, const PieceTable& table, int maxWidth) {
            EnsureLayout(hdc, table, maxWidth);
            int lineHeight = get_line_height(hdc);
            return lines.back().yPos + lineHeight;
        }
        

        POINT GetCursorCoordinate(HDC hdc, const PieceTable& table, int x, int y, int maxWidth, int cursorPos) {
            EnsureLayout(hdc, table, maxWidth);

            auto it = std::upper_bound(lines.begin(), lines.end(), cursorPos, 
                [](int p, const LineInfo& line) { return p < line.startPos; });
            
            if (it != lines.begin()) --it;

            int startPos = it->startPos;
            int drawLen = cursorPos - startPos;
            
            int cx = 0;
            int pieceStart = startPos;
            while (pieceStart < cursorPos) {
                uint8_t style = table.get_style_at(pieceStart);
                int styleEnd = table.get_style_boundary(pieceStart);
                int pieceEnd = min(cursorPos, styleEnd);
                int pieceLen = pieceEnd - pieceStart;
                
                HFONT hOld = SelectFontForStyle(hdc, style);
                SIZE sz = {0, 0};
                if (pieceLen > 0) {
                    GetTextExtentPoint32A(hdc, cachedText.c_str() + pieceStart, pieceLen, &sz);
                }
                SelectObject(hdc, hOld);
                cx += sz.cx;
                pieceStart = pieceEnd;
            }

            return {x + cx, y + it->yPos};
        }

        int GetPosFromCoordinate(HDC hdc, const PieceTable& table, int x, int y, int maxWidth, int targetX, int targetY) {
            EnsureLayout(hdc, table, maxWidth);

            int relY = targetY - y;
            if (relY < 0) return 0;

            auto it = std::upper_bound(lines.begin(), lines.end(), relY, 
                [](int target, const LineInfo& line) { return target < line.yPos; });
            
            if (it != lines.begin()) --it;

            int startPos = it->startPos;
            int endPos = (it + 1 != lines.end()) ? (it + 1)->startPos : (int)cachedText.length();
            
            int searchLen = endPos - startPos;
            if (searchLen > 0 && cachedText[startPos + searchLen - 1] == '\n') {
                searchLen--;
            }

            if (targetX <= x) return startPos;

            int currentX = x;
            for (int i = 0; i < searchLen; ) {
                int charLen = IsDBCSLeadByte(cachedText[startPos + i]) ? 2 : 1;
                if (charLen == 2 && i + 1 >= searchLen) charLen = 1;

                uint8_t style = table.get_style_at(startPos + i);
                HFONT hOld = SelectFontForStyle(hdc, style);
                SIZE sz;
                GetTextExtentPoint32A(hdc, cachedText.c_str() + startPos, i + charLen, &sz);
                SelectObject(hdc, hOld);
                
                if (x + sz.cx > targetX) {
                    return startPos + i;
                }
                i += charLen;
            }

            return startPos + searchLen;
        }
    
    private:
        std::vector<LineInfo> lines;
        int validLineWidth = -1;
        std::unordered_map<std::string, int> cache;
        std::string cachedText;

        HFONT hFontNormal;
        HFONT hFontBold;
        HFONT hFontItalic;
        HFONT hFontBoldItalic;
        
        HFONT SelectFontForStyle(HDC hdc, uint8_t style) {
            if ((style & PieceTable::STYLE_BOLD) && (style & PieceTable::STYLE_ITALIC)) {
                return (HFONT)SelectObject(hdc, hFontBoldItalic);
            } else if (style & PieceTable::STYLE_BOLD) {
                return (HFONT)SelectObject(hdc, hFontBold);
            } else if (style & PieceTable::STYLE_ITALIC) {
                return (HFONT)SelectObject(hdc, hFontItalic);
            } else {
                return (HFONT)SelectObject(hdc, hFontNormal);
            }
        }
    
        int measure_word(HDC hdc, const std::string& word, uint8_t style) {
            std::string key = word + "_" + std::to_string(style);
            auto it = cache.find(key);
            if (it != cache.end()) return it->second;
            
            HFONT hOld = SelectFontForStyle(hdc, style);
            SIZE sz;
            GetTextExtentPoint32A(hdc, word.c_str(), (int)word.size(), &sz);
            SelectObject(hdc, hOld);
            
            cache[key] = sz.cx;
            return sz.cx;
        }
    
        int get_line_height(HDC hdc) {
            HFONT hOld = (HFONT)SelectObject(hdc, hFontNormal);
            TEXTMETRIC tm;
            GetTextMetrics(hdc, &tm);
            SelectObject(hdc, hOld);
            return tm.tmHeight + tm.tmExternalLeading;
        }
};
