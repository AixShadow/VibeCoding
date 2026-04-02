#include <windows.h>
#include <string>
#include <vector>
#include <sstream>
#include <fstream>
#include <commdlg.h>
#include "TextRender.cpp"

// ---------------- Helper Functions ----------------
int GetPrevCharPos(const PieceTable& table, int pos) {
    if (pos <= 0) return 0;
    int searchPos = pos;
    std::string prefix;
    while (searchPos > 0) {
        int chunkStart = std::max(0, searchPos - 256);
        int chunkLen = searchPos - chunkStart;
        std::string chunk = table.get_text_range(chunkStart, chunkLen);
        prefix = chunk + prefix;
        
        bool found = false;
        for (int i = (int)chunk.length() - 1; i >= 0; i--) {
            if ((unsigned char)chunk[i] < 0x40) {
                found = true;
                break;
            }
        }
        if (found) break;
        searchPos = chunkStart;
    }
    
    int safeIdx = 0;
    for (int i = (int)prefix.length() - 1; i >= 0; i--) {
        if ((unsigned char)prefix[i] < 0x40) {
            safeIdx = i;
            break;
        }
    }
    
    int curr_pos = safeIdx;
    int prev_pos = safeIdx;
    while (curr_pos < (int)prefix.length()) {
        prev_pos = curr_pos;
        if (IsDBCSLeadByte(prefix[curr_pos])) {
            curr_pos += 2;
        } else {
            curr_pos += 1;
        }
    }
    
    if (curr_pos == (int)prefix.length()) {
        return pos - (curr_pos - prev_pos);
    }
    return pos - 1;
}

int GetNextCharPos(const PieceTable& table, int pos) {
    if (pos >= table.length()) return table.length();
    int charLen = IsDBCSLeadByte(table.char_at(pos)) ? 2 : 1;
    return std::min(table.length(), pos + charLen);
}

// 菜单?ID 定义
#define ID_FILE_NEW     1001
#define ID_FILE_OPEN    1002
#define ID_FILE_SAVE    1003
#define ID_FILE_SAVEAS  1004
#define ID_FILE_EXIT    1005

static std::string currentFilePath = "";
void UpdateScrollInfo(HWND hwnd, const PieceTable& table, TextRenderer& renderer, int& scrollY);

void DoFileOpen(HWND hwnd, PieceTable& table, TextRenderer& renderer, int& cursorPos, int& selectionAnchor, int& scrollY) {
    char fileName[MAX_PATH] = "";
    OPENFILENAMEA ofn = {0};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = "Text Files (*.txt)\0*.txt\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileName;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;

    if (GetOpenFileNameA(&ofn)) {
        std::ifstream ifs(ofn.lpstrFile, std::ios::binary);
        if (ifs) {
            std::string content((std::istreambuf_iterator<char>(ifs)), (std::istreambuf_iterator<char>()));
            table.reset(content);
            renderer.InvalidateCache(table, 0);
            
            currentFilePath = ofn.lpstrFile;
            cursorPos = 0;
            selectionAnchor = 0;
            scrollY = 0;

            UpdateScrollInfo(hwnd, table, renderer, scrollY);
            InvalidateRect(hwnd, nullptr, TRUE);
            
            std::string title = "VibeCoding - " + currentFilePath;
            SetWindowTextA(hwnd, title.c_str());
        }
    }
}

void DoFileSave(HWND hwnd, PieceTable& table, bool saveAs) {
    char fileName[MAX_PATH] = "";
    if (!saveAs && !currentFilePath.empty()) {
        strcpy_s(fileName, currentFilePath.c_str());
    } else {
        OPENFILENAMEA ofn = {0};
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hwnd;
        ofn.lpstrFilter = "Text Files (*.txt)\0*.txt\0All Files (*.*)\0*.*\0";
        ofn.lpstrFile = fileName;
        ofn.nMaxFile = MAX_PATH;
        ofn.Flags = OFN_OVERWRITEPROMPT;
        ofn.lpstrDefExt = "txt";

        if (!GetSaveFileNameA(&ofn)) return;
    }

    std::ofstream ofs(fileName, std::ios::binary);
    if (ofs) {
        std::string text = table.get_text();
        ofs.write(text.c_str(), text.size());
        currentFilePath = fileName;
        
        std::string title = "VibeCoding - " + currentFilePath;
        SetWindowTextA(hwnd, title.c_str());
    }
}

void UpdateScrollInfo(HWND hwnd, const PieceTable& table, TextRenderer& renderer, int& scrollY) {
    HDC hdc = GetDC(hwnd);
    RECT rect;
    GetClientRect(hwnd, &rect);
    int maxWidth = rect.right - 20;
    if (maxWidth < 1) maxWidth = 1;

    int totalHeight = renderer.GetTotalHeight(hdc, table, maxWidth) + 20; // 附加些许底边距防止紧?
    ReleaseDC(hwnd, hdc);

    SCROLLINFO si = {};
    si.cbSize = sizeof(SCROLLINFO);
    si.fMask = SIF_RANGE | SIF_PAGE;
    si.nMin = 0;
    si.nMax = totalHeight;
    si.nPage = rect.bottom;
    SetScrollInfo(hwnd, SB_VERT, &si, TRUE);

    int maxScrollPos = si.nMax - si.nPage + 1;
    if (maxScrollPos < 0) maxScrollPos = 0;
    if (scrollY > maxScrollPos) scrollY = maxScrollPos;
    if (scrollY < 0) scrollY = 0;

    si.fMask = SIF_POS;
    si.nPos = scrollY;
    SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
}

void EnsureCursorVisible(HWND hwnd, const PieceTable& table, TextRenderer& renderer, int cursorPos, int& scrollY) {
    HDC hdc = GetDC(hwnd);
    RECT rect;
    GetClientRect(hwnd, &rect);
    int maxWidth = rect.right - 20;
    if (maxWidth < 1) maxWidth = 1;
    
    // 探测相对源点的绝对Y坐标
    POINT pt = renderer.GetCursorCoordinate(hdc, table, 10, 10, maxWidth, cursorPos);
    int lineHeight = renderer.GetLineHeight(hdc);
    ReleaseDC(hwnd, hdc);

    bool needsScroll = false;
    int oldScroll = scrollY;
    
    if (pt.y < scrollY) {
        scrollY = pt.y - 10;
        if (scrollY < 0) scrollY = 0;
        needsScroll = true;
    } else if (pt.y + lineHeight > scrollY + rect.bottom) {
        scrollY = pt.y + lineHeight - rect.bottom + 10;
        needsScroll = true;
    }

    if (needsScroll) {
        SCROLLINFO si = {};
        si.cbSize = sizeof(SCROLLINFO);
        si.fMask = SIF_ALL;
        GetScrollInfo(hwnd, SB_VERT, &si);
        
        int maxScrollPos = si.nMax - si.nPage + 1;
        if (maxScrollPos < 0) maxScrollPos = 0;
        if (scrollY > maxScrollPos) scrollY = maxScrollPos;
        
        si.fMask = SIF_POS;
        si.nPos = scrollY;
        SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
        
        int dy = oldScroll - scrollY;
        ScrollWindowEx(hwnd, 0, dy, nullptr, nullptr, nullptr, nullptr, SW_INVALIDATE | SW_ERASE);
    }
}

void UpdateCaretPosition(HWND hwnd, const PieceTable& table, TextRenderer& renderer, int cursorPos, int scrollY) {
    HDC hdc = GetDC(hwnd);
    RECT rect;
    GetClientRect(hwnd, &rect);
    int maxWidth = rect.right - 20;
    if (maxWidth < 1) maxWidth = 1;
    
    POINT pt = renderer.GetCursorCoordinate(hdc, table, 10, 10 - scrollY, maxWidth, cursorPos);
    SetCaretPos(pt.x, pt.y);
    ReleaseDC(hwnd, hdc);
}

// ---------------- UndoManager ----------------
enum class ActionType {
    None,
    InsertChar,
    Backspace,
    Paste,
    Cut,
    DeleteSelection,
    Enter,
    ToggleBold,
    ToggleItalic
};

class UndoManager {
public:
    struct Snapshot {
        std::vector<PieceTable::Piece> pieces;
        int cursorPos;
        int selectionAnchor;
        ActionType action;
    };

    void SaveSnapshot(const PieceTable& table, int cursorPos, int selectionAnchor, ActionType action) {
        if (action == ActionType::InsertChar && lastAction == ActionType::InsertChar && !undoStack.empty()) {
            if (std::abs(cursorPos - lastCursorPos) <= 4) {
                lastCursorPos = cursorPos;
                return;
            }
        }
        if (action == ActionType::Backspace && lastAction == ActionType::Backspace && !undoStack.empty()) {
            if (std::abs(cursorPos - lastCursorPos) <= 4) {
                lastCursorPos = cursorPos;
                return;
            }
        }

        undoStack.push_back({table.get_pieces(), cursorPos, selectionAnchor, action});
        if (undoStack.size() > 100) {
            undoStack.erase(undoStack.begin());
        }
        redoStack.clear();
        lastAction = action;
        lastCursorPos = cursorPos;
    }
    
    bool Undo(PieceTable& table, int& cursorPos, int& selectionAnchor) {
        if (undoStack.empty()) return false;
        
        redoStack.push_back({table.get_pieces(), cursorPos, selectionAnchor, ActionType::None});
        
        auto snapshot = undoStack.back();
        undoStack.pop_back();
        
        table.set_pieces(snapshot.pieces);
        cursorPos = snapshot.cursorPos;
        selectionAnchor = snapshot.selectionAnchor;
        
        lastAction = ActionType::None;
        return true;
    }
    
    bool Redo(PieceTable& table, int& cursorPos, int& selectionAnchor) {
        if (redoStack.empty()) return false;
        
        undoStack.push_back({table.get_pieces(), cursorPos, selectionAnchor, ActionType::None});
        
        auto snapshot = redoStack.back();
        redoStack.pop_back();
        
        table.set_pieces(snapshot.pieces);
        cursorPos = snapshot.cursorPos;
        selectionAnchor = snapshot.selectionAnchor;
        
        lastAction = ActionType::None;
        return true;
    }

private:
    std::vector<Snapshot> undoStack;
    std::vector<Snapshot> redoStack;
    ActionType lastAction = ActionType::None;
    int lastCursorPos = 0;
};

// ---------------- Unit Tests ----------------
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    static PieceTable table;
    static TextRenderer renderer;
    static int cursorPos = 0;
    static int selectionAnchor = 0; // 选区起始点，?cursorPos 构成选区范围
    static int scrollY = 0;
    static UndoManager undoManager;
    
    switch (msg) {
    case WM_CREATE:
        table.insert(0, "This is a simple test of the TextRenderer class."
                        "It should automatically wrap words when they exceed the maximum width."
                        "HereIsAVeryLongWordThatShouldBeSplitAcrossLinesAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA."
                        "Also test spaces and\nexplicit newlines.");
        renderer.InvalidateCache(table, 0);
        cursorPos = table.length();
        selectionAnchor = cursorPos;
        return 0;
    case WM_SETFOCUS: {
        HDC hdc = GetDC(hwnd);
        int lineHeight = renderer.GetLineHeight(hdc);
        ReleaseDC(hwnd, hdc);
        CreateCaret(hwnd, nullptr, 2, lineHeight);
        UpdateCaretPosition(hwnd, table, renderer, cursorPos, scrollY);
        ShowCaret(hwnd);
        return 0;
    }
    case WM_KILLFOCUS: {
        HideCaret(hwnd);
        DestroyCaret();
        return 0;
    }
    case WM_SIZE: {
        UpdateScrollInfo(hwnd, table, renderer, scrollY);
        UpdateCaretPosition(hwnd, table, renderer, cursorPos, scrollY);
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }
    case WM_KEYDOWN: {
        // 快捷键处?
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            if (wParam == 'S') { // Ctrl+S：保存
                DoFileSave(hwnd, table, false);
                return 0;
            } else if (wParam == 'A') { // Ctrl+A：全选
                cursorPos = table.length();
                selectionAnchor = 0;
                UpdateCaretPosition(hwnd, table, renderer, cursorPos, scrollY);
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;            } else if (wParam == 'Z') { // Ctrl+Z：撤销
                if (undoManager.Undo(table, cursorPos, selectionAnchor)) {
                    renderer.InvalidateCache(table, 0);
                    UpdateScrollInfo(hwnd, table, renderer, scrollY);
                    EnsureCursorVisible(hwnd, table, renderer, cursorPos, scrollY);
                    UpdateCaretPosition(hwnd, table, renderer, cursorPos, scrollY);
                    InvalidateRect(hwnd, nullptr, TRUE);
                }
                return 0;
            } else if (wParam == 'Y') { // Ctrl+Y：重做
                if (undoManager.Redo(table, cursorPos, selectionAnchor)) {
                    renderer.InvalidateCache(table, 0);
                    UpdateScrollInfo(hwnd, table, renderer, scrollY);
                    EnsureCursorVisible(hwnd, table, renderer, cursorPos, scrollY);
                    UpdateCaretPosition(hwnd, table, renderer, cursorPos, scrollY);
                    InvalidateRect(hwnd, nullptr, TRUE);
                }
                return 0;            } else if (wParam == 'B') { // Ctrl+B：粗体
                if (selectionAnchor != cursorPos) {
                    undoManager.SaveSnapshot(table, cursorPos, selectionAnchor, ActionType::ToggleBold);
                    int start = std::min(selectionAnchor, cursorPos);
                    int len = std::abs(selectionAnchor - cursorPos);
                    table.toggle_style(start, len, PieceTable::STYLE_BOLD);
                    renderer.InvalidateCache(table, start);
                    InvalidateRect(hwnd, nullptr, TRUE);
                }
                return 0;
            } else if (wParam == 'I') { // Ctrl+I：斜体
                if (selectionAnchor != cursorPos) {
                    undoManager.SaveSnapshot(table, cursorPos, selectionAnchor, ActionType::ToggleItalic);
                    int start = std::min(selectionAnchor, cursorPos);
                    int len = std::abs(selectionAnchor - cursorPos);
                    table.toggle_style(start, len, PieceTable::STYLE_ITALIC);
                    renderer.InvalidateCache(table, start);
                    InvalidateRect(hwnd, nullptr, TRUE);
                }
                return 0;
            } else if (wParam == 'C' || wParam == 'X' || wParam == 'V') {
                 // 让 WM_CHAR 处理 Ctrl+C/X/V
                 break;
            }
        }

        int maxPos = table.length();
        bool moved = false;
        if (wParam == VK_LEFT) {
            if (cursorPos > 0) {
                cursorPos = GetPrevCharPos(table, cursorPos);
                moved = true;
            }
        } else if (wParam == VK_RIGHT) {
            if (cursorPos < maxPos) {
                cursorPos = GetNextCharPos(table, cursorPos);
                moved = true;
            }
        } else if (wParam == VK_UP || wParam == VK_DOWN) {
            HDC hdc = GetDC(hwnd);
            RECT rect;
            GetClientRect(hwnd, &rect);
            int maxWidth = rect.right - 20;
            if (maxWidth < 1) maxWidth = 1;
            POINT pt = renderer.GetCursorCoordinate(hdc, table, 10, 10 - scrollY, maxWidth, cursorPos);
            int lineHeight = renderer.GetLineHeight(hdc);
            
            if (wParam == VK_UP) pt.y -= lineHeight;
            else pt.y += lineHeight;
            
            cursorPos = renderer.GetPosFromCoordinate(hdc, table, 10, 10 - scrollY, maxWidth, pt.x, pt.y);
            ReleaseDC(hwnd, hdc);
            moved = true;
        } else if (wParam == VK_HOME) {
            cursorPos = 0;
            moved = true;
        } else if (wParam == VK_END) {
            cursorPos = maxPos;
            moved = true;
        }
        
        if (moved) {
            // 简单的导航逻辑：移动光标时重置选区 (如需 Shift 选择需在此添加判断)
            if (GetKeyState(VK_SHIFT) >= 0) {
                selectionAnchor = cursorPos;
            }
            EnsureCursorVisible(hwnd, table, renderer, cursorPos, scrollY);
            UpdateCaretPosition(hwnd, table, renderer, cursorPos, scrollY);
            InvalidateRect(hwnd, nullptr, TRUE); // 重绘以更新选区显示
        }
        return 0;
    }
    case WM_CHAR: {
        if (wParam == 26 || wParam == 25) return 0; // Ignore Ctrl+Z and Ctrl+Y

        // 1. 优先处理快捷键指?(Ctrl+C, Ctrl+V, Ctrl+X)
        if (wParam == 0x03 || wParam == 0x18) { // Ctrl+C (3) ?Ctrl+X (24)
            if (selectionAnchor != cursorPos) {
                int start = std::min(selectionAnchor, cursorPos);
                int len = std::abs(selectionAnchor - cursorPos);
                std::string selectedText = table.get_text_range(start, len);

                if (OpenClipboard(hwnd)) {
                    EmptyClipboard();
                    int wideLen = MultiByteToWideChar(CP_ACP, 0, selectedText.c_str(), -1, NULL, 0);
                    HGLOBAL hGlob = GlobalAlloc(GMEM_MOVEABLE, wideLen * sizeof(wchar_t));
                    if (hGlob) {
                        wchar_t* pBuf = (wchar_t*)GlobalLock(hGlob);
                        MultiByteToWideChar(CP_ACP, 0, selectedText.c_str(), -1, pBuf, wideLen);
                        GlobalUnlock(hGlob);
                        SetClipboardData(CF_UNICODETEXT, hGlob);
                    }
                    CloseClipboard();
                }

                if (wParam == 0x18) { // 如果是剪切，执行删除
                    if (len > 0) {
                        undoManager.SaveSnapshot(table, cursorPos, selectionAnchor, ActionType::Cut);
                        table.erase(start, len);
                        renderer.InvalidateCache(table, start);
                        cursorPos = start;
                        selectionAnchor = cursorPos;
                        UpdateScrollInfo(hwnd, table, renderer, scrollY);
                        EnsureCursorVisible(hwnd, table, renderer, cursorPos, scrollY);
                        UpdateCaretPosition(hwnd, table, renderer, cursorPos, scrollY);
                        InvalidateRect(hwnd, nullptr, TRUE);
                    }
                }
            }
            return 0;
        }

        if (wParam == 0x16) { // Ctrl+V (22)
            if (OpenClipboard(hwnd)) {
                HANDLE hData = GetClipboardData(CF_UNICODETEXT);
                if (hData) {
                    wchar_t* pText = (wchar_t*)GlobalLock(hData);
                    if (pText) {
                        int ansiLen = WideCharToMultiByte(CP_ACP, 0, pText, -1, NULL, 0, NULL, NULL);
                        std::string clipText(ansiLen, '\0');
                        WideCharToMultiByte(CP_ACP, 0, pText, -1, &clipText[0], ansiLen, NULL, NULL);
                        if (!clipText.empty() && clipText.back() == '\0') {
                            clipText.pop_back();
                        }
                        GlobalUnlock(hData);

                        // 剔除记事本复制带来的 \r，仅保留 \n
                        clipText.erase(std::remove(clipText.begin(), clipText.end(), '\r'), clipText.end());

                        if (!clipText.empty() || selectionAnchor != cursorPos) {
                            undoManager.SaveSnapshot(table, cursorPos, selectionAnchor, ActionType::Paste);
                            
                            // 如果有选区，先删除选区
                            if (selectionAnchor != cursorPos) {
                                int start = std::min(selectionAnchor, cursorPos);
                                int len = std::abs(selectionAnchor - cursorPos);
                                table.erase(start, len);
                                renderer.InvalidateCache(table, start);
                                cursorPos = start;
                            }

                            // 插入剪贴板内?
                            table.insert(cursorPos, clipText);
                            renderer.InvalidateCache(table, cursorPos);
                            cursorPos += clipText.length();
                            selectionAnchor = cursorPos;

                            UpdateScrollInfo(hwnd, table, renderer, scrollY);
                            EnsureCursorVisible(hwnd, table, renderer, cursorPos, scrollY);
                            UpdateCaretPosition(hwnd, table, renderer, cursorPos, scrollY);
                            InvalidateRect(hwnd, nullptr, TRUE);
                        }
                    }
                }
                CloseClipboard();
            }
            return 0;
        }

        // 2. 处理退格键 (VK_BACK)
        if (wParam == VK_BACK) {
            if (selectionAnchor != cursorPos || cursorPos > 0) {
                undoManager.SaveSnapshot(table, cursorPos, selectionAnchor, ActionType::Backspace);
                if (selectionAnchor != cursorPos) {
                    int start = std::min(selectionAnchor, cursorPos);
                    int len = std::abs(selectionAnchor - cursorPos);
                    table.erase(start, len);
                    renderer.InvalidateCache(table, start);
                    cursorPos = start;
                    selectionAnchor = cursorPos;
                } else if (cursorPos > 0) {
                    int new_pos = GetPrevCharPos(table, cursorPos);
                    int delete_len = cursorPos - new_pos;

                    table.erase(cursorPos - delete_len, delete_len);
                    renderer.InvalidateCache(table, cursorPos - delete_len);
                    cursorPos -= delete_len;
                    selectionAnchor = cursorPos;
                }
                UpdateScrollInfo(hwnd, table, renderer, scrollY);
                EnsureCursorVisible(hwnd, table, renderer, cursorPos, scrollY);
                UpdateCaretPosition(hwnd, table, renderer, cursorPos, scrollY);
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            return 0;
        }

        // 3. 处理常规字符输入
        if (wParam >= 32 || wParam == VK_RETURN) { // 32是空格，包含回车
            ActionType action = ActionType::InsertChar;
            if (wParam == VK_RETURN) action = ActionType::Enter;
            if (selectionAnchor != cursorPos) action = ActionType::DeleteSelection;
            undoManager.SaveSnapshot(table, cursorPos, selectionAnchor, action);

            // 如果有选区，输入新字符前先删除旧选区
            if (selectionAnchor != cursorPos) {
                int start = std::min(selectionAnchor, cursorPos);
                int len = std::abs(selectionAnchor - cursorPos);
                table.erase(start, len);
                renderer.InvalidateCache(table, start);
                cursorPos = start;
            }

            if (wParam == VK_RETURN) {
                table.insert(cursorPos, "\n");
                renderer.InvalidateCache(table, cursorPos);
                cursorPos++;
            } else {
                char c = (char)wParam;
                std::string s(1, c);
                table.insert(cursorPos, s);
                renderer.InvalidateCache(table, cursorPos);
                cursorPos++;
            }
            selectionAnchor = cursorPos;
            UpdateScrollInfo(hwnd, table, renderer, scrollY);
            EnsureCursorVisible(hwnd, table, renderer, cursorPos, scrollY);
            UpdateCaretPosition(hwnd, table, renderer, cursorPos, scrollY);
            InvalidateRect(hwnd, nullptr, TRUE);
        }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = LOWORD(lParam);
        int y = HIWORD(lParam);
        HDC hdc = GetDC(hwnd);
        RECT rect;
        GetClientRect(hwnd, &rect);
        int maxWidth = rect.right - 20;
        if (maxWidth < 1) maxWidth = 1;

        // 点击时更新光标位置并重置选区起点
        cursorPos = renderer.GetPosFromCoordinate(hdc, table, 10, 10 - scrollY, maxWidth, x, y);
        // 如果按住 Shift，则保留 anchor 扩展选区，否则重?
        if (GetKeyState(VK_SHIFT) >= 0) {
            selectionAnchor = cursorPos;
        }
        
        ReleaseDC(hwnd, hdc);
        
        SetCapture(hwnd); // 捕获鼠标以便拖拽到窗口外
        UpdateCaretPosition(hwnd, table, renderer, cursorPos, scrollY);
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (wParam & MK_LBUTTON) { // 鼠标左键拖拽?
            int x = (short)LOWORD(lParam); // 转为 short 以处理负坐标
            int y = (short)HIWORD(lParam);
            HDC hdc = GetDC(hwnd);
            RECT rect;
            GetClientRect(hwnd, &rect);
            int maxWidth = rect.right - 20;
            if (maxWidth < 1) maxWidth = 1;

            // 拖拽时只更新 cursorPos，selectionAnchor 保持不变，从而形成选区
            cursorPos = renderer.GetPosFromCoordinate(hdc, table, 10, 10 - scrollY, maxWidth, x, y);
            ReleaseDC(hwnd, hdc);

            EnsureCursorVisible(hwnd, table, renderer, cursorPos, scrollY); // 支持拖拽自动滚动
            UpdateCaretPosition(hwnd, table, renderer, cursorPos, scrollY);
            InvalidateRect(hwnd, nullptr, TRUE);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        ReleaseCapture();
        return 0;
    }
    case WM_VSCROLL: {
        SCROLLINFO si = {};
        si.cbSize = sizeof(SCROLLINFO);
        si.fMask = SIF_ALL;
        GetScrollInfo(hwnd, SB_VERT, &si);
        
        int yPos = si.nPos;
        int oldYPos = yPos;
        
        switch (LOWORD(wParam)) {
            case SB_TOP: yPos = si.nMin; break;
            case SB_BOTTOM: yPos = si.nMax; break;
            case SB_LINEUP: yPos -= 20; break;
            case SB_LINEDOWN: yPos += 20; break;
            case SB_PAGEUP: yPos -= si.nPage; break;
            case SB_PAGEDOWN: yPos += si.nPage; break;
            case SB_THUMBTRACK:
            case SB_THUMBPOSITION: 
                yPos = si.nTrackPos; 
                break;
        }
        
        // 计算公式：MaxScrollPos = TotalLines - VisibleLines (以像素近�?
        int maxScrollPos = si.nMax - si.nPage + 1;
        if (maxScrollPos < 0) maxScrollPos = 0;
        if (yPos > maxScrollPos) yPos = maxScrollPos;
        if (yPos < 0) yPos = 0;
        
        if (yPos != oldYPos) {
            int dy = oldYPos - yPos;
            scrollY = yPos;
            
            si.fMask = SIF_POS;
            si.nPos = scrollY;
            SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
            
            ScrollWindowEx(hwnd, 0, dy, nullptr, nullptr, nullptr, nullptr, SW_INVALIDATE | SW_ERASE);
            UpdateCaretPosition(hwnd, table, renderer, cursorPos, scrollY);
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int zDelta = GET_WHEEL_DELTA_WPARAM(wParam);
        int scrollLines = 3;
        SystemParametersInfo(SPI_GETWHEELSCROLLLINES, 0, &scrollLines, 0);
        
        HDC hdc = GetDC(hwnd);
        int step = renderer.GetLineHeight(hdc) * scrollLines;
        ReleaseDC(hwnd, hdc);

        SCROLLINFO si = {};
        si.cbSize = sizeof(SCROLLINFO);
        si.fMask = SIF_ALL;
        GetScrollInfo(hwnd, SB_VERT, &si);
        
        int yPos = si.nPos - (zDelta / WHEEL_DELTA) * step;
        
        int maxScrollPos = si.nMax - si.nPage + 1;
        if (maxScrollPos < 0) maxScrollPos = 0;
        if (yPos > maxScrollPos) yPos = maxScrollPos;
        if (yPos < 0) yPos = 0;
        
        if (yPos != si.nPos) {
            int dy = si.nPos - yPos;
            scrollY = yPos;
            
            si.fMask = SIF_POS;
            si.nPos = scrollY;
            SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
            
            ScrollWindowEx(hwnd, 0, dy, nullptr, nullptr, nullptr, nullptr, SW_INVALIDATE | SW_ERASE);
            UpdateCaretPosition(hwnd, table, renderer, cursorPos, scrollY);
        }
        return 0;
    }
    case WM_ERASEBKGND:
        return 1; // 告诉系统我们已处理背景，防止闪烁
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rect;
        GetClientRect(hwnd, &rect);

        // 双缓冲：创建兼容 DC 和位?
        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP memBitmap = CreateCompatibleBitmap(hdc, rect.right, rect.bottom);
        HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);

        // 填充背景
        FillRect(memDC, &rect, (HBRUSH)(COLOR_WINDOW + 1));

        int maxWidth = rect.right - 20;
        if (maxWidth < 1) maxWidth = 1;
        SetBkMode(memDC, TRANSPARENT);
        
        int sStart = -1, sEnd = -1;
        if (selectionAnchor != cursorPos) {
            sStart = std::min(selectionAnchor, cursorPos);
            sEnd = std::max(selectionAnchor, cursorPos);
        }
        renderer.Draw(memDC, table, 10, 10 - scrollY, maxWidth, sStart, sEnd);

        // 将内存内容拷贝到屏幕
        BitBlt(hdc, 0, 0, rect.right, rect.bottom, memDC, 0, 0, SRCCOPY);

        SelectObject(memDC, oldBitmap);
        DeleteObject(memBitmap);
        DeleteDC(memDC);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_COMMAND: {
        switch (LOWORD(wParam)) {
        case ID_FILE_NEW:
            table.reset("");
            renderer.InvalidateCache(table, 0);
            cursorPos = 0;
            selectionAnchor = 0;
            scrollY = 0;
            currentFilePath = "";
            SetWindowTextA(hwnd, "VibeCoding - Untitled");
            UpdateScrollInfo(hwnd, table, renderer, scrollY);
            InvalidateRect(hwnd, nullptr, TRUE);
            break;
        case ID_FILE_OPEN:   DoFileOpen(hwnd, table, renderer, cursorPos, selectionAnchor, scrollY); break;
        case ID_FILE_SAVE:   DoFileSave(hwnd, table, false); break;
        case ID_FILE_SAVEAS: DoFileSave(hwnd, table, true); break;
        case ID_FILE_EXIT:   DestroyWindow(hwnd); break;
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    const char CLASS_NAME[] = "TextRendererWinClass";
    WNDCLASS wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);

    RegisterClass(&wc);

    // 创建菜单
    HMENU hMenu = CreateMenu();
    HMENU hFileMenu = CreateMenu();
    AppendMenuA(hFileMenu, MF_STRING, ID_FILE_NEW, "New");
    AppendMenuA(hFileMenu, MF_STRING, ID_FILE_OPEN, "Open...");
    AppendMenuA(hFileMenu, MF_STRING, ID_FILE_SAVE, "Save");
    AppendMenuA(hFileMenu, MF_STRING, ID_FILE_SAVEAS, "Save As...");
    AppendMenuA(hFileMenu, MF_SEPARATOR, 0, NULL);
    AppendMenuA(hFileMenu, MF_STRING, ID_FILE_EXIT, "Exit");
    AppendMenuA(hMenu, MF_POPUP, (UINT_PTR)hFileMenu, "File");

    HWND hwnd = CreateWindowEx(
        0, CLASS_NAME, "TextRenderer Demo",
        WS_OVERLAPPEDWINDOW | WS_VSCROLL, CW_USEDEFAULT, CW_USEDEFAULT,
        800, 600, nullptr, hMenu, hInstance, nullptr);

    ShowWindow(hwnd, nCmdShow);

    MSG msg = {};
    while (GetMessage(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return 0;
}
