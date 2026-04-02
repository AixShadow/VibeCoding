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
        }

        void InvalidateCache(const PieceTable& table, int pos) {
            cachedText = table.get_text();
            if (lines.empty()) return;
            
            // 鎵惧埌鍖呭惈琚慨鏀瑰瓧绗?pos 鐨勯偅涓€琛?            auto it = std::upper_bound(lines.begin(), lines.end(), pos,
                [](int p, const LineInfo& line) { return p < line.startPos; });
            
            if (it != lines.begin()) {
                --it;
            }
            // 澶辨晥绛栫暐锛氫粎鏍囪鍙楀奖鍝嶈涔嬪悗鐨勭储寮曚负 dirty锛屼繚鐣欐鍓嶇ǔ瀹氱殑甯冨眬鍘嗗彶
            lines.erase(it + 1, lines.end());
        }

        void EnsureLayout(HDC hdc, int maxWidth) {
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
                    // 鏈熬鏄惧紡鎹㈣鐨勭姸鎬?                } else if (currentStart > (int)cachedText.length()) {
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

            // 澧為噺寮忓欢杩熸祴璺濓細鍙粠琚攢姣侊紙dirty锛変箣鍚庣殑璧峰鐐瑰紑濮嬫祴璺濅笌鍒嗚
            while (curPos < (int)cachedText.length()) {
                int wordStart = curPos;
                int wordEnd = wordStart;
                char c = cachedText[wordEnd];
                
                if (c == ' ' || c == '\t' || c == '\n') {
                    wordEnd++;
                } else if (c == '.' || c == ',' || c == '!' || c == '?' || c == ';' || c == ':') {
                    wordEnd++;
                } else {
                    while (wordEnd < (int)cachedText.length()) {
                        char nextC = cachedText[wordEnd];
                        if (nextC == ' ' || nextC == '\t' || nextC == '\n' || 
                            nextC == '.' || nextC == ',' || nextC == '!' || 
                            nextC == '?' || nextC == ';' || nextC == ':') {
                            break;
                        }
                        wordEnd++;
                    }
                }

                std::string word = cachedText.substr(wordStart, wordEnd - wordStart);
                int w = measure_word(hdc, word);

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
                            int lastFit = start;
                            int remainingWidth = maxWidth - curX;

                            while (end <= (int)word.size()) {
                                SIZE sz;
                                GetTextExtentPoint32A(hdc, word.c_str() + start, end - start, &sz);
                                if (sz.cx > remainingWidth) break;
                                lastFit = end;
                                
                                if (end < (int)word.size()) {
                                    int nextCharLen = IsDBCSLeadByte(word[end]) ? 2 : 1;
                                    if (end + nextCharLen > (int)word.size()) nextCharLen = 1;
                                    end += nextCharLen;
                                } else {
                                    break;
                                }
                            }

                            if (lastFit == start) {
                                if (curX > 0) {
                                    // Try on the next line
                                    curX = 0;
                                    currentY += lineHeight;
                                    lines.push_back({wordStart + start, currentY});
                                    continue;
                                } else {
                                    // Even on a new line it doesn't fit, force place it to avoid infinite loop
                                    lastFit = start + charLen;
                                }
                            }

                            SIZE sz;
                            GetTextExtentPoint32A(hdc, word.c_str() + start, lastFit - start, &sz);
                            curX += sz.cx;
                            start = lastFit;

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
            EnsureLayout(hdc, maxWidth);
            
            RECT clipBox;
            GetClipBox(hdc, &clipBox);

            // 绌洪棿妫€绱紭鍖栵細鍒╃敤浜屽垎鏌ユ壘蹇€熷畾浣嶅綋鍓嶈鍙ｉ琛屽搴旂殑 Piece 鑺傜偣
            auto itStart = std::lower_bound(lines.begin(), lines.end(), clipBox.top - y, 
                [](const LineInfo& line, int targetY) { return line.yPos < targetY; });
            
            if (itStart != lines.begin()) --itStart; // 鍚戝墠鍖呭涓€琛屼互闃查《灞傛埅鏂?
            auto itEnd = std::lower_bound(lines.begin(), lines.end(), clipBox.bottom - y, 
                [](const LineInfo& line, int targetY) { return line.yPos <= targetY; });
            if (itEnd != lines.end()) ++itEnd;

            COLORREF oldBk = GetBkColor(hdc);
            COLORREF oldTxt = GetTextColor(hdc);
            COLORREF selBk = GetSysColor(COLOR_HIGHLIGHT);
            COLORREF selTxt = GetSysColor(COLOR_HIGHLIGHTTEXT);
            int oldMode = GetBkMode(hdc);

            // 瑙嗗彛鍓锛氫粎瀵瑰綋鍓嶈鍙ｉ珮搴﹁寖鍥村唴鐨?Piece 娈垫墽琛?DrawText (浠ヨ涓哄崟浣嶅悎骞惰緭鍑烘洿鐤鹃€?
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

                // 妫€鏌ラ€夊尯浜ら泦
                int s = -1, e = -1;
                if (selStart != -1 && selEnd != -1 && selStart < selEnd) {
                    s = std::max(startPos, selStart);
                    e = std::min(startPos + drawLen, selEnd);
                }

                if (s != -1 && s < e) {
                    // 1. 閫夊尯鍓?(姝ｅ父鏄剧ず)
                    if (startPos < s) {
                        int len = s - startPos;
                        TextOutA(hdc, currentX, currentY, cachedText.c_str() + startPos, len);
                        SIZE sz;
                        GetTextExtentPoint32A(hdc, cachedText.c_str() + startPos, len, &sz);
                        currentX += sz.cx;
                    }

                    // 2. 閫夊尯涓?(楂樹寒鏄剧ず)
                    {
                        int len = e - s;
                        SetBkColor(hdc, selBk);
                        SetTextColor(hdc, selTxt);
                        SetBkMode(hdc, OPAQUE);
                        TextOutA(hdc, currentX, currentY, cachedText.c_str() + s, len);
                        SetBkMode(hdc, oldMode); // 鎭㈠閫忔槑妯″紡
                        SetBkColor(hdc, oldBk);
                        SetTextColor(hdc, oldTxt);
                        
                        SIZE sz;
                        GetTextExtentPoint32A(hdc, cachedText.c_str() + s, len, &sz);
                        currentX += sz.cx;
                    }

                    // 3. 閫夊尯鍚?(姝ｅ父鏄剧ず)
                    if (e < startPos + drawLen) {
                        int len = (startPos + drawLen) - e;
                        TextOutA(hdc, currentX, currentY, cachedText.c_str() + e, len);
                    }
                } else {
                    // 鏃犻€変腑鍐呭锛岀洿鎺ョ粯鍒舵暣琛?                    if (drawLen > 0) {
                        TextOutA(hdc, currentX, currentY, cachedText.c_str() + startPos, drawLen);
                    }
                    // 涓轰簡澶勭悊鎹㈣绗﹂珮浜紝闇€瑕佽绠?currentX
                    if (hasNewline && selStart <= (startPos + drawLen) && selEnd > (startPos + drawLen)) {
                         SIZE sz;
                         GetTextExtentPoint32A(hdc, cachedText.c_str() + startPos, drawLen, &sz);
                         currentX += sz.cx;
                    }
                }

                // 缁樺埗鎹㈣绗﹂€変腑鏁堟灉(鍏夋爣瀹藉害鐨勮壊鍧?
                if (hasNewline && selStart <= (startPos + drawLen) && selEnd > (startPos + drawLen)) {
                    SIZE sz;
                    GetTextExtentPoint32A(hdc, " ", 1, &sz);
                    RECT r = {currentX, currentY, currentX + sz.cx, currentY + get_line_height(hdc)};
                    HBRUSH hBrush = CreateSolidBrush(selBk);
                    FillRect(hdc, &r, hBrush);
                    DeleteObject(hBrush);
                }
            }
        }

        int GetLineHeight(HDC hdc) {
            return get_line_height(hdc);
        }

        int GetTotalHeight(HDC hdc, const PieceTable& table, int maxWidth) {
            EnsureLayout(hdc, maxWidth);
            int lineHeight = get_line_height(hdc);
            return lines.back().yPos + lineHeight;
        }
        

        POINT GetCursorCoordinate(HDC hdc, const PieceTable& table, int x, int y, int maxWidth, int cursorPos) {
            EnsureLayout(hdc, maxWidth);

            auto it = std::upper_bound(lines.begin(), lines.end(), cursorPos, 
                [](int p, const LineInfo& line) { return p < line.startPos; });
            
            if (it != lines.begin()) --it;

            int startPos = it->startPos;
            int drawLen = cursorPos - startPos;
            
            SIZE sz = {0, 0};
            if (drawLen > 0 && drawLen <= (int)cachedText.length() - startPos) {
                GetTextExtentPoint32A(hdc, cachedText.c_str() + startPos, drawLen, &sz);
            }

            return {x + sz.cx, y + it->yPos};
        }

        int GetPosFromCoordinate(HDC hdc, const PieceTable& table, int x, int y, int maxWidth, int targetX, int targetY) {
            EnsureLayout(hdc, maxWidth);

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

            for (int i = 0; i < searchLen; ) {
                int charLen = IsDBCSLeadByte(cachedText[startPos + i]) ? 2 : 1;
                if (charLen == 2 && i + 1 >= searchLen) charLen = 1;

                SIZE sz;
                GetTextExtentPoint32A(hdc, cachedText.c_str() + startPos, i + charLen, &sz);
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
    
        int measure_word(HDC hdc, const std::string& word) {
            auto it = cache.find(word);
            if (it != cache.end()) return it->second;
            SIZE sz;
            GetTextExtentPoint32A(hdc, word.c_str(), (int)word.size(), &sz);
            cache[word] = sz.cx;
            return sz.cx;
        }
    
        int get_line_height(HDC hdc) {
            TEXTMETRIC tm;
            GetTextMetrics(hdc, &tm);
            return tm.tmHeight + tm.tmExternalLeading;
        }
    };
