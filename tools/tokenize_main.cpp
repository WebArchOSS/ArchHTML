// Reads HTML from a file argument, or stdin if none is given, and prints
// one line per token. Meant for manually poking at the tokenizer while
// it's being developed, not as a user-facing tool.

#include <fstream>
#include <iostream>
#include <sstream>

#include "archhtml/tokenizer.h"

namespace {

std::string read_all(std::istream& in) {
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

const char* type_name(archhtml::HtmlTokenType type) {
    using T = archhtml::HtmlTokenType;
    switch (type) {
        case T::Doctype: return "Doctype";
        case T::StartTag: return "StartTag";
        case T::EndTag: return "EndTag";
        case T::Comment: return "Comment";
        case T::Character: return "Character";
        case T::EndOfFile: return "EndOfFile";
    }
    return "Unknown";
}

}  // namespace

int main(int argc, char** argv) {
    std::string source;
    if (argc > 1) {
        std::ifstream file(argv[1]);
        if (!file) {
            std::cerr << "could not open " << argv[1] << "\n";
            return 1;
        }
        source = read_all(file);
    } else {
        source = read_all(std::cin);
    }

    archhtml::HtmlTokenizer tokenizer(std::move(source));
    for (;;) {
        archhtml::HtmlToken tok = tokenizer.next();
        std::cout << tok.line << ":" << tok.column << "\t" << type_name(tok.type);
        if (!tok.data.empty()) std::cout << "\t\"" << tok.data << "\"";
        if (tok.type == archhtml::HtmlTokenType::StartTag) {
            for (const auto& attr : tok.attributes) {
                std::cout << " [" << attr.name << "=\"" << attr.value << "\"]";
            }
            if (tok.self_closing) std::cout << " (self-closing)";
        }
        if (tok.type == archhtml::HtmlTokenType::Doctype && tok.force_quirks) {
            std::cout << " (force_quirks)";
        }
        std::cout << "\n";
        if (tok.type == archhtml::HtmlTokenType::EndOfFile) break;
    }
    return 0;
}
