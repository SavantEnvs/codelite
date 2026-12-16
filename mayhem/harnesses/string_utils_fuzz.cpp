// Fuzzes CodeLite/StringUtils.cpp on text that comes from outside: shell command lines from project
// and build settings (BuildArgv / SplitShellCommand / BuildCommandArrayFromString), terminal and
// compiler output with ANSI/OSC escapes (StripTerminalColouring / StripTerminalOSC), URIs that
// language servers send (DecodeURI) and Markdown from hover text (DisableMarkdownStyling).
#include "StringUtils.h"

#include "fuzz_input.h"

#include <cstddef>
#include <cstdint>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    const std::string raw(reinterpret_cast<const char*>(data), size);
    const wxString s = FuzzInputToWx(data, size);

    int argc = 0;
    char** argv = StringUtils::BuildArgv(s, argc);
    StringUtils::FreeArgv(argv, argc);
    StringUtils::BuildArgv(s, true);
    StringUtils::BuildArgv(s, false);
    StringUtils::SplitShellCommand(s);
    StringUtils::BuildCommandArrayFromString(s);

    std::string stripped;
    StringUtils::StripTerminalColouring(raw, stripped);
    wxString wstripped;
    StringUtils::StripTerminalColouring(s, wstripped);
    StringUtils::StripTerminalOSC(s);

    StringUtils::DecodeURI(s);
    StringUtils::EncodeURI(s);
    wxString md = s;
    StringUtils::DisableMarkdownStyling(md);
    return 0;
}
