// Fuzzes CxxPreProcessor::Parse (CodeLite/Cxx/CxxPreProcessor*.cpp): the preprocessor pass code
// completion runs over a source file — #define/#undef collection, #if/#elif expression evaluation
// (CxxPreProcessorExpression) and #include resolution, on top of the flex CxxScanner.
// Parse takes a file name, so each input is written to <private temp dir>/input.cpp; no include
// paths are configured, so an #include only resolves relative to that directory (read-only).
// Byte 0 picks the lexer options.
#include "CxxPreProcessor.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include <wx/filename.h>

static std::string g_path;

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
    const char* tmp = getenv("TMPDIR");
    std::string tmpl = std::string(tmp && *tmp ? tmp : "/tmp") + "/cxxpp-XXXXXX";
    if (!mkdtemp(&tmpl[0])) {
        perror("mkdtemp");
        abort();
    }
    g_path = tmpl + "/input.cpp";
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 1) {
        return 0;
    }
    FILE* fp = fopen(g_path.c_str(), "wb");
    if (!fp) {
        abort();
    }
    fwrite(data + 1, 1, size - 1, fp);
    fclose(fp);

    size_t options = 0;
    if (data[0] & 1) options |= kLexerOpt_CollectMacroValueNumbers;
    if (data[0] & 2) options |= kLexerOpt_DontCollectMacrosDefinedInThisFile;
    if (data[0] & 4) options |= kLexerOpt_ReturnComments;

    CxxPreProcessor pp;
    pp.Parse(wxFileName(g_path), options);
    pp.GetDefinitions();
    return 0;
}
