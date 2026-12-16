// Fuzzes mdparser::Parser::parse (Plugin/mdparser.cpp): CodeLite's own Markdown tokenizer used for
// tooltips and language-server hover documentation.
#include "mdparser.hpp"

#include "fuzz_input.h"

#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    size_t total = 0;
    mdparser::Parser p;
    p.parse(FuzzInputToWx(data, size),
            [&total](const wxString& text, const mdparser::Style&, bool eol) { total += text.length() + eol; });
    volatile size_t sink = total;
    (void)sink;
    return 0;
}
