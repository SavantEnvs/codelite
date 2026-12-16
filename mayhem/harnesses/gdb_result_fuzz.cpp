// Fuzzes the bison/flex gdb result grammar (Plugins/gdbparser/gdb_result.{y,l}) through its public
// entry points: gdbParseListChildren (-var-list-children / locals output) and gdbParseRegisterNames
// (-data-list-register-names). The first byte picks the entry point. (gdb_parse_result is declared
// in gdb_parser_incl.h but defined nowhere upstream.)
#include "gdb_parser_incl.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 1) {
        return 0;
    }
    std::string in(reinterpret_cast<const char*>(data + 1), size - 1);
    if (data[0] & 1) {
        std::vector<std::string> names;
        gdbParseRegisterNames(in, names);
    } else {
        GdbChildrenInfo children;
        gdbParseListChildren(in, children);
    }
    return 0;
}
