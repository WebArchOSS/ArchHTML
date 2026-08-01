#include "archhtml/tokenizer.h"

#include <cctype>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>

namespace archhtml {

namespace {

bool is_hex_digit(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

// Encodes a Unicode code point as UTF-8. Does not combine surrogate pairs
// written as two separate numeric references; each is encoded on its own.
void append_utf8(std::string& out, unsigned long code_point) {
    if (code_point <= 0x7F) {
        out += static_cast<char>(code_point);
    } else if (code_point <= 0x7FF) {
        out += static_cast<char>(0xC0 | (code_point >> 6));
        out += static_cast<char>(0x80 | (code_point & 0x3F));
    } else if (code_point <= 0xFFFF) {
        out += static_cast<char>(0xE0 | (code_point >> 12));
        out += static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (code_point & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (code_point >> 18));
        out += static_cast<char>(0x80 | ((code_point >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((code_point >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (code_point & 0x3F));
    }
}

// A small, common subset of the WHATWG named character reference table
// (which has around 2000 entries in full). Every entry here requires the
// terminating ';', unlike the real spec, which also recognizes a set of
// legacy forms without one (e.g. "&amp" with no semicolon) for backward
// compatibility with very old HTML. Em dash and en dash are deliberately
// left out of this table (numeric references like "&#8212;" still work
// for them); everything else here is unaffected by that.
const std::unordered_map<std::string, std::string>& named_character_references() {
    static const std::unordered_map<std::string, std::string> table = {
        {"amp", "&"},        {"lt", "<"},          {"gt", ">"},
        {"quot", "\""},      {"apos", "'"},        {"nbsp", "\xc2\xa0"},
        {"copy", "\xc2\xa9"}, {"reg", "\xc2\xae"},  {"trade", "\xe2\x84\xa2"},
        {"deg", "\xc2\xb0"}, {"times", "\xc3\x97"}, {"divide", "\xc3\xb7"},
        {"euro", "\xe2\x82\xac"}, {"pound", "\xc2\xa3"}, {"yen", "\xc2\xa5"},
        {"cent", "\xc2\xa2"}, {"hellip", "\xe2\x80\xa6"},
    };
    return table;
}

const std::unordered_set<std::string>& raw_text_elements() {
    static const std::unordered_set<std::string> elements = {
        "script", "style", "textarea", "title", "xmp",
        "iframe", "noembed", "noframes", "noscript",
    };
    return elements;
}

}  // namespace

HtmlTokenizer::HtmlTokenizer(std::string source) : source_(std::move(source)) {}

bool HtmlTokenizer::at_end() const { return pos_ >= source_.size(); }

char HtmlTokenizer::peek(size_t offset) const {
    size_t idx = pos_ + offset;
    return idx < source_.size() ? source_[idx] : '\0';
}

char HtmlTokenizer::advance() {
    char c = source_[pos_++];
    if (c == '\n') {
        line_++;
        column_ = 1;
    } else {
        column_++;
    }
    return c;
}

bool HtmlTokenizer::match_literal_ci(const char* text) {
    size_t len = 0;
    while (text[len] != '\0') len++;
    if (pos_ + len > source_.size()) return false;
    for (size_t i = 0; i < len; i++) {
        if (std::tolower(static_cast<unsigned char>(source_[pos_ + i])) !=
            std::tolower(static_cast<unsigned char>(text[i]))) {
            return false;
        }
    }
    for (size_t i = 0; i < len; i++) advance();
    return true;
}

bool HtmlTokenizer::is_ascii_alpha(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool HtmlTokenizer::is_whitespace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

std::string HtmlTokenizer::to_lower_copy(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

HtmlToken HtmlTokenizer::next() {
    if (!raw_text_end_tag_.empty()) return read_raw_text();

    int line = line_, col = column_;
    if (at_end()) {
        HtmlToken tok;
        tok.type = HtmlTokenType::EndOfFile;
        tok.line = line;
        tok.column = col;
        return tok;
    }
    if (peek() == '<') return read_tag_open(line, col);
    return read_character_data();
}

std::vector<HtmlToken> HtmlTokenizer::tokenize_all() {
    std::vector<HtmlToken> tokens;
    for (;;) {
        HtmlToken tok = next();
        bool done = tok.type == HtmlTokenType::EndOfFile;
        tokens.push_back(std::move(tok));
        if (done) break;
    }
    return tokens;
}

HtmlToken HtmlTokenizer::read_character_data() {
    int line = line_, col = column_;
    std::string text = read_text_with_references(/*in_attribute=*/false, '\0');
    HtmlToken tok;
    tok.type = HtmlTokenType::Character;
    tok.data = text;
    tok.line = line;
    tok.column = col;
    return tok;
}

HtmlToken HtmlTokenizer::read_raw_text() {
    int line = line_, col = column_;

    if (at_end()) {
        raw_text_end_tag_.clear();  // don't get stuck if never properly closed
        HtmlToken tok;
        tok.type = HtmlTokenType::EndOfFile;
        tok.line = line;
        tok.column = col;
        return tok;
    }

    std::string text;
    for (;;) {
        if (at_end()) break;

        if (peek() == '<' && peek(1) == '/') {
            size_t save_pos = pos_;
            int save_line = line_, save_col = column_;
            advance();
            advance();  // tentatively consume "</"

            std::string name;
            while (!at_end() && (is_ascii_alpha(peek()) || std::isdigit(static_cast<unsigned char>(peek())) ||
                                  peek() == '-')) {
                name += advance();
            }
            std::string lower = to_lower_copy(name);
            char after = at_end() ? '\0' : peek();
            bool boundary_ok = (after == '>' || is_whitespace(after) || after == '/' || after == '\0');

            if (lower == raw_text_end_tag_ && boundary_ok) {
                if (!text.empty()) {
                    // Text was already pending: rewind entirely to
                    // before "</" and return that text as its own token
                    // first. The end tag itself is picked up on the next
                    // call, when `text` starts empty again.
                    pos_ = save_pos;
                    line_ = save_line;
                    column_ = save_col;
                    break;
                }
                while (!at_end() && peek() != '>') advance();
                if (!at_end()) advance();
                HtmlToken tok;
                tok.type = HtmlTokenType::EndTag;
                tok.data = lower;
                tok.line = line;
                tok.column = col;
                raw_text_end_tag_.clear();
                return tok;
            }

            // Not the matching end tag (e.g. a "</" that turned out to be
            // inside a JS string literal, not really closing <script>):
            // commit what was already consumed as literal text and keep
            // scanning forward from here. Rewinding instead would just
            // re-test this same failing position forever.
            text += "</";
            text += name;
            continue;
        }

        text += advance();
    }

    HtmlToken tok;
    tok.type = HtmlTokenType::Character;
    tok.data = text;
    tok.line = line;
    tok.column = col;
    return tok;
}

HtmlToken HtmlTokenizer::read_tag_open(int line, int col) {
    advance();  // consume '<'
    if (at_end()) {
        HtmlToken tok;
        tok.type = HtmlTokenType::Character;
        tok.data = "<";
        tok.line = line;
        tok.column = col;
        return tok;
    }

    char c = peek();
    if (c == '!') {
        advance();
        if (peek() == '-' && peek(1) == '-') {
            advance();
            advance();
            return read_comment(line, col);
        }
        if (match_literal_ci("DOCTYPE")) return read_doctype(line, col);
        return read_bogus_comment(line, col);
    }
    if (c == '/') {
        advance();
        if (is_ascii_alpha(peek())) return read_end_tag(line, col);
        if (peek() == '>') {
            advance();  // "</>": parse error, ignored entirely per spec
            return next();
        }
        return read_bogus_comment(line, col);
    }
    if (is_ascii_alpha(c)) return read_start_tag(line, col);
    if (c == '?') return read_bogus_comment(line, col);

    // Invalid first character of a tag name: '<' is literal text, and the
    // current character is reconsumed as ordinary data (pos_ was never
    // advanced past it).
    HtmlToken tok;
    tok.type = HtmlTokenType::Character;
    tok.data = "<";
    tok.line = line;
    tok.column = col;
    return tok;
}

HtmlToken HtmlTokenizer::read_end_tag(int line, int col) {
    HtmlToken tok;
    tok.type = HtmlTokenType::EndTag;
    tok.line = line;
    tok.column = col;

    std::string name;
    while (!at_end() &&
           (is_ascii_alpha(peek()) || std::isdigit(static_cast<unsigned char>(peek())) || peek() == '-')) {
        name += advance();
    }
    tok.data = to_lower_copy(name);

    // Anything else before '>' on an end tag (attribute-like syntax) is a
    // parse error in the real spec; tolerated here by discarding it
    // rather than producing bogus attribute data.
    while (!at_end() && peek() != '>') advance();
    if (!at_end()) advance();
    return tok;
}

HtmlToken HtmlTokenizer::read_start_tag(int line, int col) {
    HtmlToken tok;
    tok.type = HtmlTokenType::StartTag;
    tok.line = line;
    tok.column = col;

    std::string name;
    while (!at_end() &&
           (is_ascii_alpha(peek()) || std::isdigit(static_cast<unsigned char>(peek())) || peek() == '-')) {
        name += advance();
    }
    tok.data = to_lower_copy(name);

    read_attributes(tok);

    if (peek() == '/' && peek(1) == '>') {
        tok.self_closing = true;
        advance();
        advance();
    } else if (!at_end() && peek() == '>') {
        advance();
    }
    // else: unterminated tag at EOF, tolerated; nothing left to consume.

    if (!tok.self_closing && raw_text_elements().count(tok.data)) {
        raw_text_end_tag_ = tok.data;
    }
    return tok;
}

void HtmlTokenizer::read_attributes(HtmlToken& tag) {
    for (;;) {
        while (!at_end() && is_whitespace(peek())) advance();
        if (at_end() || peek() == '/' || peek() == '>') return;

        std::string name;
        while (!at_end() && !is_whitespace(peek()) && peek() != '=' && peek() != '/' && peek() != '>') {
            name += advance();
        }
        if (name.empty()) {
            // A stray character (e.g. bare '=') at attribute-name
            // position: consume it so this loop always makes progress.
            advance();
            continue;
        }
        std::string lower_name = to_lower_copy(name);

        while (!at_end() && is_whitespace(peek())) advance();

        std::string value;
        if (!at_end() && peek() == '=') {
            advance();
            while (!at_end() && is_whitespace(peek())) advance();
            if (!at_end() && (peek() == '"' || peek() == '\'')) {
                char quote = advance();
                value = read_text_with_references(/*in_attribute=*/true, quote);
                if (!at_end() && peek() == quote) advance();
            } else {
                value = read_text_with_references(/*in_attribute=*/true, '\0');
            }
        }

        bool duplicate = false;
        for (const auto& existing : tag.attributes) {
            if (existing.name == lower_name) {
                duplicate = true;
                break;
            }
        }
        // Per spec, the FIRST occurrence of a duplicate attribute wins;
        // later ones are parsed (to stay in sync with the input) but
        // dropped.
        if (!duplicate) tag.attributes.push_back({lower_name, value});
    }
}

std::string HtmlTokenizer::read_text_with_references(bool in_attribute, char attribute_quote) {
    std::string out;
    for (;;) {
        if (at_end()) break;
        char c = peek();
        if (!in_attribute && c == '<') break;
        if (in_attribute && attribute_quote != '\0' && c == attribute_quote) break;
        if (in_attribute && attribute_quote == '\0' && (is_whitespace(c) || c == '>')) break;

        if (c != '&') {
            out += advance();
            continue;
        }

        advance();  // consume '&'
        if (at_end()) {
            out += '&';
            break;
        }

        if (peek() == '#') {
            size_t save_pos = pos_;
            int save_line = line_, save_col = column_;
            advance();
            bool is_hex = (!at_end() && (peek() == 'x' || peek() == 'X'));
            if (is_hex) advance();
            std::string digits;
            while (!at_end() && (is_hex ? is_hex_digit(peek())
                                         : std::isdigit(static_cast<unsigned char>(peek())))) {
                digits += advance();
            }
            if (digits.empty()) {
                pos_ = save_pos;
                line_ = save_line;
                column_ = save_col;
                out += '&';
                continue;
            }
            if (!at_end() && peek() == ';') advance();
            append_utf8(out, std::strtoul(digits.c_str(), nullptr, is_hex ? 16 : 10));
            continue;
        }

        // Named reference: only the semicolon-terminated forms in the
        // (small, hardcoded) table above are recognized.
        std::string candidate;
        size_t scan = pos_;
        while (scan < source_.size() && candidate.size() < 32 &&
               std::isalnum(static_cast<unsigned char>(source_[scan]))) {
            candidate += source_[scan];
            scan++;
        }
        auto it = (scan < source_.size() && source_[scan] == ';')
                      ? named_character_references().find(candidate)
                      : named_character_references().end();
        if (it == named_character_references().end()) {
            out += '&';
            continue;
        }
        for (size_t i = 0; i <= candidate.size(); i++) advance();  // name + ';'
        out += it->second;
    }
    return out;
}

HtmlToken HtmlTokenizer::read_comment(int line, int col) {
    HtmlToken tok;
    tok.type = HtmlTokenType::Comment;
    tok.line = line;
    tok.column = col;

    std::string data;
    while (!at_end()) {
        if (peek() == '-' && peek(1) == '-' && peek(2) == '>') {
            advance();
            advance();
            advance();
            tok.data = data;
            return tok;
        }
        data += advance();
    }
    tok.data = data;  // unterminated at EOF: tolerated
    return tok;
}

HtmlToken HtmlTokenizer::read_bogus_comment(int line, int col) {
    HtmlToken tok;
    tok.type = HtmlTokenType::Comment;
    tok.line = line;
    tok.column = col;

    std::string data;
    while (!at_end() && peek() != '>') data += advance();
    if (!at_end()) advance();
    tok.data = data;
    return tok;
}

HtmlToken HtmlTokenizer::read_doctype(int line, int col) {
    HtmlToken tok;
    tok.type = HtmlTokenType::Doctype;
    tok.line = line;
    tok.column = col;

    while (!at_end() && is_whitespace(peek())) advance();

    std::string name;
    while (!at_end() && !is_whitespace(peek()) && peek() != '>') name += advance();
    tok.data = to_lower_copy(name);

    while (!at_end() && is_whitespace(peek())) advance();

    if (!at_end() && peek() != '>') {
        // Anything beyond a bare name (PUBLIC/SYSTEM identifiers, etc.)
        // isn't the plain "<!DOCTYPE html>" form.
        tok.force_quirks = true;
    }
    while (!at_end() && peek() != '>') advance();
    if (!at_end()) advance();
    return tok;
}

}  // namespace archhtml
