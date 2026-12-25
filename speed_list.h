// The game's list of auto-drive speeds, as it stands in its prompt: "Speed [1] 2 3", where the brackets are around the speed it drives at.
// This tells such a line from others, whatever markup it has in it, and puts a 4 on the end. Plain text, so it can be tested without the
// game.
#pragma once
#include <string>

namespace speed_list {

struct List {
    bool is = false;    // the line has the speeds 1, 2 and 3 in it, in that order, and no other number
    int speed = 0;      // the one in brackets; 0 when none is
    std::string text;
    std::string between;        // what stands between 2 and 3, without markup: a space
    size_t start = 0, digit = 0, end = 0;  // the 3 with its brackets and markup, and the 3 itself

    // The same line with a 4 behind the 3, which looks like the speeds that aren't in brackets.
    std::string withFour() const {
        const size_t at = speed == 3 ? end : digit + 1;
        return text.substr(0, at) + between + "4" + text.substr(at);
    }

    // From the line for Speed 3: the one for Speed 4, with the brackets around that.
    std::string atFour() const { return text.substr(0, start) + "3" + between + text.substr(start, digit - start) + "4" + text.substr(digit + 1); }
};

// Where the piece of markup that starts at `i` ends, as in "~white~" or "<b>"; `i` itself when none does.
inline size_t markupEnd(const std::string& s, size_t i) {
    const char last = s[i] == '~' ? '~' : s[i] == '<' ? '>' : 0;
    const size_t end = last ? s.find(last, i + 1) : std::string::npos;
    return end == std::string::npos || end - i > 60 ? i : end + 1;
}

inline List read(const std::string& text) {
    List l;
    l.text = text;
    int digits = 0;
    bool open = false;  // a bracket, and nothing but markup since
    for (size_t i = 0; i < text.size();) {
        if (const size_t end = markupEnd(text, i); end > i) {
            i = end;
            continue;
        }
        const char c = text[i];
        if (c >= '0' && c <= '9') {
            if (c != '1' + digits || digits == 3) return List();
            digits++;
            if (open && l.speed) return List();
            if (open) l.speed = digits;
            l.digit = i;
            if (digits == 2) l.start = i + 1;
        } else if (digits == 2 && c != '[' && c != ']') {
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) return List();  // words, as in "1, 2 or 3"
            l.between += c, l.start = i + 1;
        }
        open = c == '[';
        i++;
    }
    if (digits != 3 || l.between.empty() || l.between.size() > 4) return List();
    for (l.end = l.digit + 1; l.end < text.size();) {  // the bracket and the markup right behind the 3 belong to it
        const size_t end = text[l.end] == ']' ? l.end + 1 : markupEnd(text, l.end);
        if (end == l.end) break;
        l.end = end;
    }
    l.is = true;
    return l;
}

// The list as the plugin writes it by itself.
inline std::string usual(int speed) {
    std::string all = "Speed";
    for (int i = 1; i <= 4; i++) {
        const std::string digit(1, char('0' + i));
        all += i == speed ? " [" + digit + "]" : " " + digit;
    }
    return all;
}

}  // namespace speed_list
