// Known-answer tests for CodeLite/StringUtils.cpp (compiled against wx core, like the fuzz target).
#include "CxxPreProcessor.h"
#include "CxxTokenizer.h"
#include "CxxVariableScanner.h"
#include "StringUtils.h"

#include <cstdio>
#include <string>
#include <unistd.h>
#include <wx/filename.h>

static int failures = 0;
static void check(const char* name, bool ok, const wxString& got)
{
    if (ok) {
        printf("PASS %s\n", name);
    } else {
        printf("FAIL %s (got: %s)\n", name, (const char*)got.ToUTF8());
        ++failures;
    }
}

int main()
{
    {
        wxArrayString a = StringUtils::BuildArgv("gcc -I\"/a b\" 'x y' -c", true);
        wxString got = StringUtils::wxImplode(a, "|");
        // quoted words stay one argument (quotes inside a word are kept)
        check("stringutils_build_argv", got == "gcc|-I\"/a b\"|'x y'|-c", got);
    }
    {
        std::string out;
        StringUtils::StripTerminalColouring(std::string("\x1b[1;31merror\x1b[0m: x"), out);
        check("stringutils_strip_colours", out == "error: x", out);
    }
    {
        wxString got = StringUtils::DecodeURI("file:///a%20b/c%2Bd");
        check("stringutils_decode_uri", got == "file:///a b/c+d", got);
    }
    {
        auto cmds = StringUtils::SplitShellCommand("make all && echo done");
        wxString got;
        for (auto& c : cmds) {
            for (auto& w : c) {
                got << w << ",";
            }
            got << ";";
        }
        check("stringutils_split_shell", got == "make,all,;echo,done,;", got);
    }
    {
        CxxVariableScanner scanner("int count = 0; std::vector<wxString> names; const char* p;", eCxxStandard::kCxx11,
                                   {}, false);
        wxString got;
        for (const auto& v : scanner.GetVariables(false)) {
            got << v->GetName() << ":" << v->GetTypeAsString() << ";";
        }
        check("cxx_variable_scanner", got == "count:int;names:std::vector<wxString>;p:const char;", got);
    }
    {
        CxxTokenizer t;
        t.Reset("int x = 42; // c");
        CxxLexerToken tok;
        int n = 0;
        while (t.NextToken(tok)) {
            ++n;
        }
        check("cxx_tokenizer", n == 5, wxString() << n);
    }
    {
        char dir[] = "/tmp/cl-selftest-XXXXXX";
        wxString got;
        if (mkdtemp(dir)) {
            std::string path = std::string(dir) + "/t.cpp";
            FILE* fp = fopen(path.c_str(), "w");
            fputs("#define A 1\n#define B(x) x*2\n#if A > 0 && defined(B)\n#define C 3\n#else\n#define D 4\n#endif\n"
                  "#undef A\n",
                  fp);
            fclose(fp);
            CxxPreProcessor pp;
            pp.Parse(wxFileName(path), kLexerOpt_CollectMacroValueNumbers);
            wxArrayString defs = pp.GetDefinitions();
            defs.Sort();
            got = StringUtils::wxImplode(defs, ";");
            unlink(path.c_str());
            rmdir(dir);
        }
        // the #if branch is taken (C, not D); macro values are collected as numbers
        check("cxx_preprocessor", got == "A=1;B=2;C=3", got);
    }
    return failures ? 1 : 0;
}
