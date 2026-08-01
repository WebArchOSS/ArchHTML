#include "archhtml/tokenizer.h"

#include <vector>

#include "micro_test.h"

using archhtml::HtmlToken;
using archhtml::HtmlTokenizer;
using archhtml::HtmlTokenType;

namespace {

std::vector<HtmlToken> tokenize(const std::string& src) {
    HtmlTokenizer tokenizer(src);
    return tokenizer.tokenize_all();
}

std::string attr_value(const HtmlToken& tag, const std::string& name) {
    for (const auto& a : tag.attributes) {
        if (a.name == name) return a.value;
    }
    return "<missing>";
}

void test_simple_document() {
    auto tokens = tokenize("<!DOCTYPE html><html><body><p>Hello, world!</p></body></html>");
    REQUIRE_EQ(tokens.size(), size_t(9));
    CHECK(tokens[0].type == HtmlTokenType::Doctype);
    CHECK_EQ(tokens[0].data, "html");
    CHECK(tokens[1].type == HtmlTokenType::StartTag);
    CHECK_EQ(tokens[1].data, "html");
    CHECK(tokens[2].type == HtmlTokenType::StartTag);
    CHECK_EQ(tokens[2].data, "body");
    CHECK(tokens[3].type == HtmlTokenType::StartTag);
    CHECK_EQ(tokens[3].data, "p");
    CHECK(tokens[4].type == HtmlTokenType::Character);
    CHECK_EQ(tokens[4].data, "Hello, world!");
    CHECK(tokens[5].type == HtmlTokenType::EndTag);
    CHECK_EQ(tokens[5].data, "p");
    CHECK(tokens[8].type == HtmlTokenType::EndOfFile);
}

void test_attributes_all_quote_forms() {
    auto tokens = tokenize("<div class=\"a b\" id='x' data-foo=bar>");
    REQUIRE_EQ(tokens.size() >= size_t(1), true);
    const auto& tag = tokens[0];
    REQUIRE_EQ(tag.attributes.size(), size_t(3));
    CHECK_EQ(attr_value(tag, "class"), "a b");
    CHECK_EQ(attr_value(tag, "id"), "x");
    CHECK_EQ(attr_value(tag, "data-foo"), "bar");
}

void test_boolean_attribute_has_empty_value() {
    auto tokens = tokenize("<input required disabled>");
    const auto& tag = tokens[0];
    REQUIRE_EQ(tag.attributes.size(), size_t(2));
    CHECK_EQ(attr_value(tag, "required"), "");
    CHECK_EQ(attr_value(tag, "disabled"), "");
}

void test_duplicate_attribute_first_wins() {
    auto tokens = tokenize("<a href=\"x\" href=\"y\">");
    const auto& tag = tokens[0];
    REQUIRE_EQ(tag.attributes.size(), size_t(1));
    CHECK_EQ(attr_value(tag, "href"), "x");
}

void test_attribute_names_are_lowercased() {
    auto tokens = tokenize("<DIV CLASS=\"x\">");
    CHECK_EQ(tokens[0].data, "div");
    CHECK_EQ(attr_value(tokens[0], "class"), "x");
}

void test_self_closing_tag() {
    auto tokens = tokenize("<br/>");
    REQUIRE_EQ(tokens.size() >= size_t(1), true);
    CHECK(tokens[0].type == HtmlTokenType::StartTag);
    CHECK(tokens[0].self_closing);
}

void test_comment() {
    auto tokens = tokenize("<!-- a comment -->");
    REQUIRE_EQ(tokens.size() >= size_t(1), true);
    CHECK(tokens[0].type == HtmlTokenType::Comment);
    CHECK_EQ(tokens[0].data, " a comment ");
}

void test_unterminated_comment_at_eof_is_tolerated() {
    auto tokens = tokenize("<!-- never closed");
    REQUIRE_EQ(tokens.size(), size_t(2));
    CHECK(tokens[0].type == HtmlTokenType::Comment);
    CHECK_EQ(tokens[0].data, " never closed");
}

void test_doctype_simple_form_is_not_force_quirks() {
    auto tokens = tokenize("<!DOCTYPE html>");
    CHECK(tokens[0].type == HtmlTokenType::Doctype);
    CHECK_EQ(tokens[0].data, "html");
    CHECK(!tokens[0].force_quirks);
}

void test_doctype_is_case_insensitive() {
    auto tokens = tokenize("<!doctype HTML>");
    CHECK(tokens[0].type == HtmlTokenType::Doctype);
    CHECK_EQ(tokens[0].data, "html");
}

void test_doctype_with_public_identifier_is_force_quirks() {
    auto tokens = tokenize("<!DOCTYPE html PUBLIC \"-//W3C//DTD HTML 4.01//EN\">");
    CHECK(tokens[0].type == HtmlTokenType::Doctype);
    CHECK(tokens[0].force_quirks);
}

void test_named_character_references() {
    auto tokens = tokenize("<p>a &amp; b &lt; c &gt; d &quot; e &nbsp; f</p>");
    REQUIRE_EQ(tokens.size() >= size_t(2), true);
    CHECK(tokens[1].type == HtmlTokenType::Character);
    CHECK_EQ(tokens[1].data, "a & b < c > d \" e \xc2\xa0 f");
}

void test_numeric_character_references_decimal_and_hex() {
    auto tokens = tokenize("<p>&#65;&#x42;&#67;</p>");
    CHECK_EQ(tokens[1].data, "ABC");
}

void test_ampersand_not_a_reference_is_literal() {
    auto tokens = tokenize("<p>Q&A and R&amp;D</p>");
    CHECK_EQ(tokens[1].data, "Q&A and R&D");
}

void test_unknown_named_reference_is_literal() {
    auto tokens = tokenize("<p>&notarealentity;</p>");
    CHECK_EQ(tokens[1].data, "&notarealentity;");
}

void test_raw_text_script_does_not_tokenize_tags_inside() {
    auto tokens = tokenize("<script>if (a < b) { x(); }</script>after");
    REQUIRE_EQ(tokens.size(), size_t(5));
    CHECK(tokens[0].type == HtmlTokenType::StartTag);
    CHECK_EQ(tokens[0].data, "script");
    CHECK(tokens[1].type == HtmlTokenType::Character);
    CHECK_EQ(tokens[1].data, "if (a < b) { x(); }");
    CHECK(tokens[2].type == HtmlTokenType::EndTag);
    CHECK_EQ(tokens[2].data, "script");
    CHECK(tokens[3].type == HtmlTokenType::Character);
    CHECK_EQ(tokens[3].data, "after");
}

void test_raw_text_with_false_positive_closing_sequence_inside() {
    // A "</" inside a string literal that is NOT actually </script> must
    // not end the raw text early (this was a real infinite-loop bug,
    // caught by testing, when the false match rewound to the exact same
    // failing position on every call).
    auto tokens = tokenize("<script>doStuff(\"</not a tag>\");</script>after");
    REQUIRE_EQ(tokens.size(), size_t(5));
    CHECK_EQ(tokens[1].data, "doStuff(\"</not a tag>\");");
    CHECK(tokens[2].type == HtmlTokenType::EndTag);
    CHECK_EQ(tokens[2].data, "script");
}

void test_raw_text_no_character_reference_decoding() {
    // script/style content is not decoded (this tokenizer also treats
    // textarea/title this way as a documented simplification, even
    // though real HTML decodes references there).
    auto tokens = tokenize("<script>a &amp; b</script>");
    CHECK_EQ(tokens[1].data, "a &amp; b");
}

void test_style_is_also_raw_text() {
    auto tokens = tokenize("<style>p::before { content: \"<x>\"; }</style>");
    REQUIRE_EQ(tokens.size(), size_t(4));
    CHECK_EQ(tokens[1].data, "p::before { content: \"<x>\"; }");
}

void test_bogus_comment_for_processing_instruction() {
    auto tokens = tokenize("<?xml version=\"1.0\"?><root/>");
    REQUIRE_EQ(tokens.size() >= size_t(2), true);
    CHECK(tokens[0].type == HtmlTokenType::Comment);
    CHECK(tokens[1].type == HtmlTokenType::StartTag);
    CHECK_EQ(tokens[1].data, "root");
}

void test_lone_less_than_is_literal_text() {
    auto tokens = tokenize("a < b and c > d");
    std::string all;
    for (const auto& t : tokens) {
        if (t.type == HtmlTokenType::Character) all += t.data;
    }
    CHECK_EQ(all, "a < b and c > d");
}

void test_empty_end_tag_is_ignored() {
    auto tokens = tokenize("</>ignored<p>real</p>");
    REQUIRE_EQ(tokens.size(), size_t(5));
    CHECK(tokens[0].type == HtmlTokenType::Character);
    CHECK_EQ(tokens[0].data, "ignored");
    CHECK(tokens[1].type == HtmlTokenType::StartTag);
}

void test_unterminated_tag_at_eof_is_tolerated() {
    auto tokens = tokenize("<p>text");
    REQUIRE_EQ(tokens.size(), size_t(3));
    CHECK(tokens[0].type == HtmlTokenType::StartTag);
    CHECK(tokens[1].type == HtmlTokenType::Character);
    CHECK(tokens[2].type == HtmlTokenType::EndOfFile);
}

void test_malformed_input_terminates_without_hanging() {
    // A handful of adversarial inputs that stress the raw-text and
    // bogus-comment recovery paths; the real bug this project hit was an
    // infinite loop, not a crash, so the meaningful assertion is just
    // that tokenize_all() returns at all (the test binary would hang, and
    // ctest would time it out, if this regressed).
    tokenize("<script>" + std::string(200, '<') + "</script>");
    tokenize("<!--" + std::string(200, '-'));
    tokenize(std::string(500, '<'));
    CHECK(true);  // reaching this line at all is the real assertion
}

}  // namespace

int main() {
    RUN_TEST(test_simple_document);
    RUN_TEST(test_attributes_all_quote_forms);
    RUN_TEST(test_boolean_attribute_has_empty_value);
    RUN_TEST(test_duplicate_attribute_first_wins);
    RUN_TEST(test_attribute_names_are_lowercased);
    RUN_TEST(test_self_closing_tag);
    RUN_TEST(test_comment);
    RUN_TEST(test_unterminated_comment_at_eof_is_tolerated);
    RUN_TEST(test_doctype_simple_form_is_not_force_quirks);
    RUN_TEST(test_doctype_is_case_insensitive);
    RUN_TEST(test_doctype_with_public_identifier_is_force_quirks);
    RUN_TEST(test_named_character_references);
    RUN_TEST(test_numeric_character_references_decimal_and_hex);
    RUN_TEST(test_ampersand_not_a_reference_is_literal);
    RUN_TEST(test_unknown_named_reference_is_literal);
    RUN_TEST(test_raw_text_script_does_not_tokenize_tags_inside);
    RUN_TEST(test_raw_text_with_false_positive_closing_sequence_inside);
    RUN_TEST(test_raw_text_no_character_reference_decoding);
    RUN_TEST(test_style_is_also_raw_text);
    RUN_TEST(test_bogus_comment_for_processing_instruction);
    RUN_TEST(test_lone_less_than_is_literal_text);
    RUN_TEST(test_empty_end_tag_is_ignored);
    RUN_TEST(test_unterminated_tag_at_eof_is_tolerated);
    RUN_TEST(test_malformed_input_terminates_without_hanging);

    int failures = archtest::failure_count();
    if (failures == 0) {
        std::fprintf(stderr, "All tests passed.\n");
        return 0;
    }
    std::fprintf(stderr, "%d check(s) failed.\n", failures);
    return 1;
}
