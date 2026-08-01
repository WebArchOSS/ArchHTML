#pragma once

#include <string>
#include <vector>

#include "archhtml/token.h"

namespace archhtml {

// Turns HTML source text into a stream of HtmlTokens. Modeled loosely on
// the WHATWG HTML tokenization state machine, but a deliberately reduced
// subset of it:
//
//   - No tree construction. This produces tokens only; building an actual
//     DOM (implied tags like injecting <tbody>, the adoption agency
//     algorithm for misnested formatting elements, foreign content mode
//     for embedded SVG/MathML) is a separate, larger piece that doesn't
//     exist yet.
//   - Named character references cover a small, common hardcoded set
//     (see decode_character_reference in the .cpp), not the full WHATWG
//     named character reference table (which has around 2000 entries).
//     Numeric references (&#NNN; and &#xHHH;) are fully supported.
//   - DOCTYPE parsing captures the name and flags anything other than
//     the standard "<!DOCTYPE html>" form as force_quirks, rather than
//     implementing the full quirks-mode detection algorithm (which also
//     inspects PUBLIC/SYSTEM identifiers against a large legacy table).
//   - "Bogus comment" recovery (e.g. for "<?xml ... ?>" or a stray "<!"
//     that isn't a real comment or DOCTYPE) is simplified: it's still
//     recovered as a Comment token rather than causing a parse failure,
//     but the recovery isn't guaranteed to match every corner of the
//     spec's parse-error state transitions.
//   - CDATA sections are only recognized inside foreign content in real
//     HTML (SVG/MathML); since foreign content isn't implemented, a
//     literal "<![CDATA[" in normal HTML is treated as a bogus comment,
//     matching how a real HTML tokenizer treats it outside foreign
//     content anyway.
//
// RAWTEXT handling (script/style/textarea/title/xmp/iframe/noembed/
// noframes/noscript) IS implemented: inside those elements, only the
// matching end tag is recognized, so e.g. `<script>if (a < b) {}</script>`
// tokenizes the `<` inside as ordinary character data, not a tag.
class HtmlTokenizer {
public:
    explicit HtmlTokenizer(std::string source);

    // Returns the next token and advances past it. Returns an EndOfFile
    // token forever once the input is exhausted.
    HtmlToken next();

    std::vector<HtmlToken> tokenize_all();

private:
    std::string source_;
    size_t pos_ = 0;
    int line_ = 1;
    int column_ = 1;

    // Non-empty while inside a RAWTEXT element (see the class comment);
    // holds the lowercased tag name to match against for the closing tag.
    std::string raw_text_end_tag_;

    bool at_end() const;
    char peek(size_t offset = 0) const;
    char advance();
    bool match_literal_ci(const char* text);  // case-insensitive, consumes on match

    HtmlToken read_character_data();       // Data state
    HtmlToken read_raw_text();             // inside a RAWTEXT element
    HtmlToken read_tag_open(int line, int col);   // after seeing '<'
    HtmlToken read_start_tag(int line, int col);
    HtmlToken read_end_tag(int line, int col);
    HtmlToken read_comment(int line, int col);      // after "<!--"
    HtmlToken read_bogus_comment(int line, int col);  // malformed markup declaration
    HtmlToken read_doctype(int line, int col);      // after "<!DOCTYPE" (case-insensitive)

    void read_attributes(HtmlToken& tag);  // consumes up to (not including) '>' or "/>"
    std::string read_text_with_references(bool in_attribute, char attribute_quote);

    static bool is_ascii_alpha(char c);
    static bool is_whitespace(char c);
    static std::string to_lower_copy(const std::string& s);
};

}  // namespace archhtml
