# ArchHTML

Project Arch's HTML tokenizer. Part of [Project Arch](https://github.com/WebArchOSS/Arch), imported there as a git submodule at `engine/parser`.

## What's here

- `include/archhtml/`, `src/tokenizer.cpp`: tags with every attribute value form, boolean attributes, duplicate-attribute handling, self-closing tags, comments, DOCTYPE (with a simplified quirks-mode flag), named and numeric character references, and RAWTEXT handling for `script`/`style`/`textarea`/`title`/`xmp`/`iframe`/`noembed`/`noframes`/`noscript`.
- `tools/tokenize_main.cpp` (`archhtml_tokenize`): a CLI for inspecting the token stream of a file or stdin.
- Tokenizer only: no tree construction (DOM building, implied tags, the adoption agency algorithm, foreign content) and no CSS parsing. Those are separate, larger pieces.

## Building and testing standalone

```
cmake -B build -S .
cmake --build build
ctest --test-dir build --output-on-failure
```

## Known simplifications

Named character references cover a small, common hardcoded set (~15 entries) rather than the full WHATWG table (~2000). DOCTYPE parsing flags anything beyond a bare `<!DOCTYPE html>` as `force_quirks` rather than implementing full quirks-mode detection. `textarea`/`title` are treated as RAWTEXT (no entity decoding) rather than their technically-correct RCDATA behavior.

A real infinite-loop bug was caught here during development: a `</` appearing inside `<script>` content that wasn't actually the closing tag (e.g. inside a JS string literal) used to rewind to the exact same failing position on every call. See `test_raw_text_with_false_positive_closing_sequence_inside` in `tests/`.

## License

GPL-3.0. See `LICENSE`.
