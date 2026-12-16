// Known-answer tests for the parsers the fuzz targets exercise. Built by mayhem/build.sh with normal
// flags (no sanitizers); run by mayhem/test.sh, which counts the PASS/FAIL lines.
#include "GitDiffOutputParser.h"
#include "clMarkdownParser.hpp"
#include "code_completion_api.h"
#include "gdb_parser_incl.h"
#include "gdbmi.hpp"
#include "mdparser.hpp"

#include <cstdio>
#include <string>
#include <vector>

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

struct Recorder : clMarkdownParser {
    wxString log;
    void OnEnterBlock(Block b, const BlockInfo& i) override { log << "<B" << (int)b << ":" << i.level << ">"; }
    void OnLeaveBlock(Block b, const BlockInfo&) override { log << "</B" << (int)b << ">"; }
    void OnEnterSpan(Span s, const SpanInfo& i) override { log << "<S" << (int)s << ":" << i.url << ">"; }
    void OnLeaveSpan(Span s, const SpanInfo&) override { log << "</S" << (int)s << ">"; }
    void OnText(TextType t, const wxString& text) override { log << "[" << (int)t << ":" << text << "]"; }
};

int main()
{
    {
        // heading, paragraph with emphasis + link, and an indented code block (the 9563718bb8 shape)
        Recorder r;
        bool ok = r.Parse("# Title\n\npara *em* [l](http://x/)\n\n    code &amp;\n");
        wxString want = "<B0:0><B6:1>[0:Title]</B6><B9:0>[0:para ]<S0:>[0:em]</S0>[0:"
                        " ]<S2:http://x/>[0:l]</S2></B9><B7:0>[3:code &amp;][3:\n]</B7></B0>";
        check("clMarkdownParser_blocks", ok && r.log == want, r.log);
    }
    {
        Recorder r;
        r.SetFlags(clMarkdownParser::kTables);
        r.Parse("|a|b|\n|-|-:|\n|1|2|\n");
        check("clMarkdownParser_table", r.log.Contains("<B10:0>") && r.log.Contains("[0:2]") && r.log.Contains("<B15:0>"),
              r.log);
    }
    {
        gdbmi::Parser p;
        gdbmi::ParsedResult res;
        // the result holds views into the buffer, so the buffer must outlive it
        wxString buf = "12^done,bkpt={number=\"1\",type=\"breakpoint\",file=\"main.c\",line=\"7\"}";
        p.parse(buf, &res);
        wxString got;
        got << (int)res.line_type << "|" << res.txid.to_string() << "|" << res.line_type_context.to_string() << "|"
            << res["bkpt"]["number"].value << "|" << res["bkpt"]["file"].value << "|" << res["bkpt"]["line"].value;
        check("gdbmi_result_record", got == "0|12|done|1|main.c|7", got);
    }
    {
        gdbmi::Parser p;
        gdbmi::ParsedResult res;
        wxString buf = "*stopped,reason=\"breakpoint-hit\",frame={func=\"main\",args=[{name=\"argc\",value=\"1\"}]}";
        p.parse(buf, &res);
        wxString got;
        got << (int)res.line_type << "|" << res.line_type_context.to_string() << "|" << res["reason"].value << "|"
            << res["frame"]["func"].value << "|" << res["frame"]["args"][0]["name"].value;
        check("gdbmi_async_record", got == "2|stopped|breakpoint-hit|main|argc", got);
    }
    {
        wxString got;
        mdparser::Parser p;
        p.parse("Hello **bold** `code`\nnext", [&got](const wxString& text, const mdparser::Style& s, bool eol) {
            got << "{" << text << ":" << (int)s.font_style << (eol ? ":eol" : "") << "}";
        });
        check("mdparser_styles", got.Contains("bold") && got.Contains("code") && got.Contains("Hello") && got.Contains("next"),
              got);
        printf("  mdparser output: %s\n", (const char*)got.ToUTF8());
    }
    {
        GdbChildrenInfo info;
        gdbParseListChildren("^done,numchild=\"2\",children=[child={name=\"var1.x\",exp=\"x\",numchild=\"0\",type=\"int\"},"
                             "child={name=\"var1.y\",exp=\"y\",numchild=\"0\",type=\"char *\"}],has_more=\"0\"",
                             info);
        wxString got;
        got << info.children.size();
        for (auto& c : info.children) {
            got << "|" << c["name"] << "," << c["exp"] << "," << c["type"];
        }
        // values keep their quotes; the caller strips them
        check("gdbparser_list_children", got == "2|\"var1.x\",\"x\",\"int\"|\"var1.y\",\"y\",\"char *\"", got);
    }
    {
        std::vector<std::string> names;
        gdbParseRegisterNames("^done,register-names=[\"rax\",\"rbx\",\"\",\"rip\"]", names);
        wxString got;
        for (auto& n : names) {
            got << n << ",";
        }
        // the grammar collects the list right-recursively, so it comes out reversed
        check("gdbparser_register_names", got == "\"rip\",\"\",\"rbx\",\"rax\",", got);
    }
    {
        wxStringMap_t m;
        wxArrayString msg;
        GitDiffOutputParser().GetDiffMap("commit abc\nAuthor: me\n\nmsg line\ndiff --git a/foo.c b/foo.c\n--- a/foo.c\n+++ "
                                         "b/foo.c\n@@ -1 +1 @@\n-a\n+b\ndiff --git a/dir/bar.h b/dir/bar.h\n+x\n",
                                         m, &msg);
        wxString got;
        got << m.size() << "|" << msg.size();
        for (auto& kv : m) {
            got << "|" << kv.first;
        }
        check("git_diff_map", got.StartsWith("2|4|") && got.Contains("|foo.c") && got.Contains("|dir/bar.h") &&
                                  m["foo.c"].Contains("+b\n") && m["dir/bar.h"].Contains("+x"),
              got);
    }
    {
        std::vector<std::string> ns;
        std::string scope = get_scope_name("namespace outer { class Foo : public Bar { void f() { int x; ", ns, {});
        check("cxx_scope_name", scope == "outer::Foo", scope);
    }
    {
        VariableList li;
        get_variables("const std::string* name = 0; int count[4];", li, {}, false);
        wxString got;
        for (const auto& v : li) {
            got << v.m_name << ":" << v.m_typeScope << ":" << v.m_type << ":" << v.m_starAmp << ":" << v.m_isConst << ";";
        }
        check("cxx_variables", got == "name:std:string:*:1;count::int::0;", got);
    }
    {
        FunctionList li;
        get_functions("virtual int Foo::bar(const char* s, int n = 3) const;", li, {});
        wxString got;
        for (const auto& f : li) {
            got << f.m_name << ":" << f.m_scope << ":" << f.m_returnValue.m_type << ":" << f.m_isVirtual << ":"
                << f.m_isConst << ":" << f.m_signature << ";";
        }
        check("cxx_functions", got == "bar:Foo:::int:1:1:(const char * s , int n = 3 ) ;", got);
    }
    {
        clTypedefList li;
        get_typedefs("typedef std::map<int, long> IntMap; typedef unsigned int uint;", li);
        wxString got;
        for (const auto& t : li) {
            got << t.m_name << "=" << t.m_realType.m_typeScope << "::" << t.m_realType.m_type << ";";
        }
        check("cxx_typedefs", got.Contains("IntMap=std::map") && got.Contains("uint="), got);
    }
    {
        ExpressionResult& r = parse_expression("this->m_foo.");
        wxString got;
        got << r.m_name << ":" << r.m_isThis << ":" << r.m_isFunc;
        ExpressionResult& r2 = parse_expression("std::vector<int>::iterator");
        got << "|" << r2.m_name << ":" << r2.m_scope << ":" << r2.m_isaType;
        check("cxx_expression", got == "m_foo:0:0|iterator::0", got);
        printf("  expression output: %s\n", (const char*)got.ToUTF8());
    }
    return failures ? 1 : 0;
}
