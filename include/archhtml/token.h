#pragma once

#include <string>
#include <vector>

namespace archhtml {

// This is a tokenizer only: it turns HTML source text into a token
// stream. Tree construction (turning that stream into an actual DOM,
// handling implied tags, the adoption agency algorithm, foreign content
// for embedded SVG/MathML, and so on) is a separate, larger piece that
// doesn't exist yet. See tokenizer.h's class comment for the full list of
// what this reduced tokenizer does and doesn't cover.
enum class HtmlTokenType {
    Doctype,
    StartTag,
    EndTag,
    Comment,
    Character,  // a run of coalesced character data, not one token per char
    EndOfFile,
};

struct HtmlAttribute {
    std::string name;
    std::string value;
};

struct HtmlToken {
    HtmlTokenType type = HtmlTokenType::EndOfFile;

    // Tag name for StartTag/EndTag; comment text for Comment; doctype
    // name for Doctype; the actual text for Character.
    std::string data;

    std::vector<HtmlAttribute> attributes;  // StartTag only
    bool self_closing = false;              // StartTag only, from a trailing "/>"

    // Doctype only. A real HTML parser puts the document into "quirks
    // mode" when the DOCTYPE isn't exactly "<!DOCTYPE html>" (or a small
    // set of other recognized legacy forms this tokenizer doesn't
    // distinguish); this just flags "wasn't the standard html5 form"
    // rather than implementing the full quirks-mode detection algorithm.
    bool force_quirks = false;

    int line = 1;
    int column = 1;
};

}  // namespace archhtml
