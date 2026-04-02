#include<string>
#include<vector>
#include<algorithm>
#include<cstdint>
using namespace std;

// ---------------- Piece Table Implementation ----------------
class PieceTable {
    public:
        enum class BufferKind { Original, Add };
    
        struct Piece {
            BufferKind buffer;
            int offset;
            int length;
            uint8_t style = 0; // Bit 0: Bold (0x01), Bit 1: Italic (0x02)
        };

        static const uint8_t STYLE_NORMAL = 0x00;
        static const uint8_t STYLE_BOLD = 0x01;
        static const uint8_t STYLE_ITALIC = 0x02;
    
        PieceTable(const std::string& original = "")
            : original_buffer(original) {
            if (!original.empty()) {
                pieces.push_back({ BufferKind::Original, 0, (int)original.size(), STYLE_NORMAL });
            }
        }
    
        void reset(const std::string& text) {
            original_buffer = text;
            add_buffer.clear();
            pieces.clear();
            if (!text.empty()) {
                pieces.push_back({ BufferKind::Original, 0, (int)text.size(), STYLE_NORMAL });
            }
        }

        void insert(int pos, const std::string& text) {
            if (text.empty()) return;
            int add_offset = (int)add_buffer.size();
            add_buffer += text;
    
            int cur = 0;
            for (size_t i = 0; i < pieces.size(); ++i) {
                if (cur + pieces[i].length >= pos) {
                    int local_pos = pos - cur;
                    Piece p = pieces[i];
                    if (local_pos == 0) {
                        pieces.insert(pieces.begin() + i,
                            { BufferKind::Add, add_offset, (int)text.size(), p.style });
                    } else if (local_pos == p.length) {
                        pieces.insert(pieces.begin() + i + 1,
                            { BufferKind::Add, add_offset, (int)text.size(), p.style });
                    } else {
                        Piece left{ p.buffer, p.offset, local_pos, p.style };
                        Piece mid{ BufferKind::Add, add_offset, (int)text.size(), p.style };
                        Piece right{ p.buffer, p.offset + local_pos, p.length - local_pos, p.style };
                        pieces.erase(pieces.begin() + i);
                        pieces.insert(pieces.begin() + i, left);
                        pieces.insert(pieces.begin() + i + 1, mid);
                        pieces.insert(pieces.begin() + i + 2, right);
                    }
                    return;
                }
                cur += pieces[i].length;
            }
            uint8_t inherit_style = pieces.empty() ? STYLE_NORMAL : pieces.back().style;
            pieces.push_back({ BufferKind::Add, add_offset, (int)text.size(), inherit_style });
        }
    
        void erase(int pos, int len) {
            if (len <= 0) return;
            int cur = 0;
            for (size_t i = 0; i < pieces.size() && len > 0; ) {
                Piece& p = pieces[i];
                if (cur + p.length > pos) {
                    int local_pos = pos - cur;
                    int erase_len = min(len, p.length - local_pos);
                    if (erase_len == p.length) {
                        pieces.erase(pieces.begin() + i);
                    } else if (local_pos == 0) {
                        p.offset += erase_len;
                        p.length -= erase_len;
                        cur += p.length;
                        ++i;
                    } else if (local_pos + erase_len == p.length) {
                        p.length = local_pos;
                        cur += p.length;
                        ++i;
                    } else {
                        Piece left{ p.buffer, p.offset, local_pos, p.style };
                        Piece right{ p.buffer, p.offset + local_pos + erase_len,
                                     p.length - local_pos - erase_len, p.style };
                        pieces.erase(pieces.begin() + i);
                        pieces.insert(pieces.begin() + i, left);
                        pieces.insert(pieces.begin() + i + 1, right);
                        cur += left.length + right.length;
                        i += 2;
                    }
                    len -= erase_len;
                } else {
                    cur += p.length;
                    ++i;
                }
            }
        }
        
        void toggle_style(int pos, int len, uint8_t style_mask) {
            if (len <= 0) return;
            int cur = 0;
            for (size_t i = 0; i < pieces.size() && len > 0; ) {
                Piece p = pieces[i];
                if (cur + p.length > pos) {
                    int local_pos = pos - cur;
                    int apply_len = min(len, p.length - local_pos);
                    uint8_t new_style = p.style ^ style_mask;

                    if (apply_len == p.length) {
                        pieces[i].style = new_style;
                        cur += p.length;
                        ++i;
                    } else if (local_pos == 0) {
                        Piece left{ p.buffer, p.offset, apply_len, new_style };
                        Piece right{ p.buffer, p.offset + apply_len, p.length - apply_len, p.style };
                        pieces.erase(pieces.begin() + i);
                        pieces.insert(pieces.begin() + i, left);
                        pieces.insert(pieces.begin() + i + 1, right);
                        cur += left.length;
                        ++i;
                    } else if (local_pos + apply_len == p.length) {
                        Piece left{ p.buffer, p.offset, local_pos, p.style };
                        Piece right{ p.buffer, p.offset + local_pos, apply_len, new_style };
                        pieces.erase(pieces.begin() + i);
                        pieces.insert(pieces.begin() + i, left);
                        pieces.insert(pieces.begin() + i + 1, right);
                        cur += left.length + right.length;
                        i += 2;
                    } else {
                        Piece left{ p.buffer, p.offset, local_pos, p.style };
                        Piece mid{ p.buffer, p.offset + local_pos, apply_len, new_style };
                        Piece right{ p.buffer, p.offset + local_pos + apply_len, p.length - local_pos - apply_len, p.style };
                        pieces.erase(pieces.begin() + i);
                        pieces.insert(pieces.begin() + i, left);
                        pieces.insert(pieces.begin() + i + 1, mid);
                        pieces.insert(pieces.begin() + i + 2, right);
                        cur += left.length + mid.length;
                        i += 2;
                    }
                    len -= apply_len;
                    pos += apply_len;
                } else {
                    cur += p.length;
                    ++i;
                }
            }
        }

        uint8_t get_style_at(int pos) const {
            int cur = 0;
            for (const auto& p : pieces) {
                if (cur + p.length > pos) return p.style;
                cur += p.length;
            }
            return STYLE_NORMAL;
        }

        int get_style_boundary(int pos) const {
            int cur = 0;
            for (size_t i = 0; i < pieces.size(); ++i) {
                if (cur + pieces[i].length > pos) {
                    int boundary = cur + pieces[i].length;
                    uint8_t style = pieces[i].style;
                    for (size_t j = i + 1; j < pieces.size(); ++j) {
                        if (pieces[j].style == style) {
                            boundary += pieces[j].length;
                        } else {
                            break;
                        }
                    }
                    return boundary;
                }
                cur += pieces[i].length;
            }
            return length();
        }
    
        std::string get_text() const {
            std::string result;
            for (const auto& p : pieces) {
                const std::string& buf = (p.buffer == BufferKind::Original ? original_buffer : add_buffer);
                result.append(buf.substr(p.offset, p.length));
            }
            return result;
        }
    
        std::string get_text_range(int pos, int len) const {
            if (len <= 0) return "";
            std::string result;
            int cur = 0;
            int remaining = len;
            for (const auto& p : pieces) {
                if (remaining <= 0) break;
                int piece_end = cur + p.length;
                if (piece_end > pos) {
                    // 当前 piece 中需要提取的起始位置和长度
                    int offset_in_piece = std::max(0, pos - cur);
                    int take = std::min(p.length - offset_in_piece, remaining);
                    
                    const std::string& buf = (p.buffer == BufferKind::Original ? original_buffer : add_buffer);
                    result.append(buf.substr(p.offset + offset_in_piece, take));
                    
                    remaining -= take;
                    pos += take;
                }
                cur = piece_end;
            }
            return result;
        }

        int length() const {
            int total = 0;
            for (const auto& p : pieces) total += p.length;
            return total;
        }

        char char_at(int pos) const {
            int cur = 0;
            for (const auto& p : pieces) {
                if (cur + p.length > pos) {
                    const std::string& buf = (p.buffer == BufferKind::Original ? original_buffer : add_buffer);
                    return buf[p.offset + (pos - cur)];
                }
                cur += p.length;
            }
            return '\0';
        }
    
    private:
        std::string original_buffer;
        std::string add_buffer;
        std::vector<Piece> pieces;
        
    public:
        const std::vector<Piece>& get_pieces() const { return pieces; }
        void set_pieces(const std::vector<Piece>& new_pieces) { pieces = new_pieces; }
    };