#pragma once
#include <algorithm>
#include <string>
#include <string_view>

namespace lmap {

// A text being written, several lines, with its caret (an index into the text). Never stops inside a surrogate pair.
class TextBox {
public:
    static constexpr size_t kMax = 3000;  // above the longest text of the guides

    void set(std::wstring text) {
        m_text.clear();
        m_caret = 0;
        insert(text);
    }
    const std::wstring& text() const { return m_text; }
    size_t caret() const { return m_caret; }

    // Pasted or typed: lines end with \n, no other control character; what is over the limit is left out
    void insert(std::wstring_view s) {
        std::wstring in;
        for (size_t i = 0; i < s.size(); ++i) {
            wchar_t c = s[i];
            if (c == L'\r') {
                if (i + 1 < s.size() && s[i + 1] == L'\n') continue;
                c = L'\n';
            }
            if (c == L'\t') c = L' ';
            if ((c < 32 && c != L'\n') || c == 127) continue;
            in.push_back(c);
        }
        size_t room = kMax - std::min(kMax, m_text.size());
        if (in.size() == 1 && high(in[0]) && room < 2) return;  // typed: its second half would not fit
        if (in.size() > room) {
            if (room > 0 && high(in[room - 1])) --room;
            in.resize(room);
        }
        m_text.insert(m_caret, in);
        m_caret += in.size();
    }
    void left() { if (m_caret > 0) m_caret -= inPair(m_caret - 1) ? 2 : 1; }
    void right() { if (m_caret < m_text.size()) m_caret += inPair(m_caret + 1) ? 2 : 1; }
    void home() { while (m_caret > 0 && m_text[m_caret - 1] != L'\n') --m_caret; }
    void end() { while (m_caret < m_text.size() && m_text[m_caret] != L'\n') ++m_caret; }
    void backspace() {
        const size_t to = m_caret;
        left();
        m_text.erase(m_caret, to - m_caret);
    }
    void del() {
        const size_t from = m_caret;
        right();
        m_text.erase(from, m_caret - from);
        m_caret = from;
    }
    void caretAt(size_t at) {
        m_caret = std::min(at, m_text.size());
        if (inPair(m_caret)) --m_caret;
    }
    // To the line written above or below (where the lines as shown are not known)
    void up() {
        const size_t was = m_caret;
        home();
        const size_t column = was - m_caret;
        if (m_caret == 0) return;
        --m_caret;
        home();
        along(column);
    }
    void down() {
        const size_t was = m_caret;
        home();
        const size_t column = was - m_caret;
        end();
        if (m_caret == m_text.size()) return;
        ++m_caret;
        along(column);
    }

private:
    static bool high(wchar_t c) { return c >= 0xD800 && c <= 0xDBFF; }
    static bool low(wchar_t c) { return c >= 0xDC00 && c <= 0xDFFF; }
    // at: between the two halves of a pair
    bool inPair(size_t at) const { return at > 0 && at < m_text.size() && high(m_text[at - 1]) && low(m_text[at]); }
    void along(size_t column) {
        size_t to = m_caret;
        while (to < m_text.size() && m_text[to] != L'\n' && column-- > 0) ++to;
        caretAt(to);
    }
    std::wstring m_text;
    size_t m_caret = 0;
};

}  // namespace lmap
