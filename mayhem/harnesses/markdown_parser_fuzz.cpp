// Fuzzes clMarkdownParser::Parse (CodeLite/clMarkdownParser.cpp, on top of submodules/md4c):
// the Markdown file/hover-text parser. The first byte picks the md4c dialect flags
// (clMarkdownParser::Flags, all 9 bits), the rest is the document. The callbacks touch every
// field the parser hands out so ASan sees reads of the strings it built.
#include "clMarkdownParser.hpp"

#include "fuzz_input.h"

#include <cstddef>
#include <cstdint>

namespace
{
struct Sink : clMarkdownParser {
    size_t total = 0;
    void OnEnterBlock(Block, const BlockInfo& info) override { total += info.lang.length() + info.info.length() + info.level; }
    void OnLeaveBlock(Block, const BlockInfo&) override { ++total; }
    void OnEnterSpan(Span, const SpanInfo& info) override { total += info.url.length() + info.title.length(); }
    void OnLeaveSpan(Span, const SpanInfo&) override { ++total; }
    void OnText(TextType, const wxString& text) override { total += text.length(); }
};
} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 1) {
        return 0;
    }
    unsigned flags = data[0] | ((data[0] & 1u) << 8); // 9 flag bits from one byte
    Sink p;
    p.SetFlags(flags);
    p.Parse(FuzzInputToWx(data + 1, size - 1));
    return 0;
}
