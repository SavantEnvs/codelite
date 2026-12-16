// Fuzzes GitDiffOutputParser::GetDiffMap (Plugins/git/GitDiffOutputParser.cpp): splits `git diff` /
// `git show` output into per-file diffs and the commit message for the git plugin's dialogs.
#include "GitDiffOutputParser.h"

#include "fuzz_input.h"

#include <cstddef>
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    wxStringMap_t m;
    wxArrayString msg;
    GitDiffOutputParser().GetDiffMap(FuzzInputToWx(data, size), m, &msg);
    return 0;
}
