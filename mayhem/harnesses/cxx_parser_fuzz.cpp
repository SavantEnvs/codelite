// Fuzzes CxxParser (CxxParser/*.y, cpp.l, expr_lexer.l): the bison/flex C++ grammars CodeLite's
// code completion runs over the source files the user opens. The first byte picks the public entry
// point of code_completion_api.h; the rest is the C++ text.
#include "code_completion_api.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 1) {
        return 0;
    }
    const std::string in(reinterpret_cast<const char*>(data + 1), size - 1);
    const std::map<std::string, std::string> ignore;
    switch (data[0] % 6) {
    case 0: {
        std::vector<std::string> ns;
        get_scope_name(in, ns, ignore);
        break;
    }
    case 1: {
        VariableList li;
        get_variables(in, li, ignore, (data[0] & 0x80) != 0);
        break;
    }
    case 2: {
        FunctionList li;
        get_functions(in, li, ignore);
        break;
    }
    case 3: {
        clTypedefList li;
        get_typedefs(in, li);
        break;
    }
    case 4:
        parse_expression(in);
        break;
    default:
        is_primitive_type(in);
        break;
    }
    return 0;
}
