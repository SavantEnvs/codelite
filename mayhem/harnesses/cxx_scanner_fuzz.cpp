// Fuzzes CodeLite's flex C++ scanner (CodeLite/Cxx/CxxScanner.l via CxxLexerAPI) and the code that
// consumes its tokens: CxxTokenizer and CxxVariableScanner (locals / function-argument extraction
// for code completion over the file being edited). Byte 0 picks the C++ standard and whether the
// buffer is a function signature; the rest is the source text.
#include "CxxTokenizer.h"
#include "CxxVariableScanner.h"

#include "fuzz_input.h"

#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 1) {
        return 0;
    }
    const uint8_t mode = data[0];
    const wxString buffer = FuzzInputToWx(data + 1, size - 1);

    CxxTokenizer tokenizer;
    tokenizer.Reset(buffer);
    CxxLexerToken token;
    while (tokenizer.NextToken(token)) {
    }

    const eCxxStandard standard = (mode & 1) ? eCxxStandard::kCxx11 : eCxxStandard::kCxx03;
    wxStringTable_t macros;
    CxxVariableScanner scanner(buffer, standard, macros, (mode & 2) != 0);
    if (mode & 2) {
        scanner.ParseFunctionArguments();
    } else {
        scanner.GetVariables(true);
    }
    return 0;
}
