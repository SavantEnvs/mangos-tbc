// Known-answer checks of mangos shared code, built with the project's normal flags.
// Prints one "PASS <name>" / "FAIL <name>" line per check; mayhem/test.sh compares
// the output with the expected list, so a neutered binary fails the oracle.
#include "Common.h"
#include "Config/Config.h"
#include "Database/DBCFileLoader.h"
#include "Auth/BigNumber.h"
#include "Auth/base32.h"
#include "Util/Util.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <unistd.h>

static int g_fail = 0;
static void check(const char* name, bool ok)
{
    printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok)
        ++g_fail;
}

static std::string tmpfile_with(const std::string& name, const std::string& body)
{
    const char* tmp = getenv("TMPDIR");
    std::string tmpl = std::string(tmp && *tmp ? tmp : "/tmp") + "/mangos_selftest_XXXXXX";
    if (!mkdtemp(&tmpl[0]))
        abort();
    std::string p = tmpl + "/" + name;
    FILE* f = fopen(p.c_str(), "wb");
    fwrite(body.data(), 1, body.size(), f);
    fclose(f);
    return p;
}

static void put32(std::string& s, uint32 v)
{
    for (int i = 0; i < 4; ++i)
        s.push_back(char((v >> (8 * i)) & 0xff));
}

int main()
{
    {
        std::string p = tmpfile_with("t.conf", "[test]\nFoo = 42\nBar = \"hello world\"\nBaz = 1\nRate = 2.5\n");
        Config c;
        bool ok = c.SetSource(p, "MangosSelftest_");
        check("config_load", ok);
        check("config_int", c.GetIntDefault("Foo", 0) == 42);
        check("config_string", c.GetStringDefault("Bar", "") == "hello world");
        check("config_bool", c.GetBoolDefault("Baz", false));
        check("config_float", c.GetFloatDefault("Rate", 0.f) == 2.5f);
        check("config_default", c.GetIntDefault("Missing", 7) == 7);
    }
    {
        // WDBC with 2 records of format "nis": id, int, string offset.
        std::string strings("\0alpha\0beta\0", 12);
        std::string b = "WDBC";
        put32(b, 2); put32(b, 3); put32(b, 12); put32(b, (uint32)strings.size());
        put32(b, 5); put32(b, 100); put32(b, 1);
        put32(b, 9); put32(b, 200); put32(b, 7);
        b += strings;
        std::string p = tmpfile_with("t.dbc", b);
        DBCFileLoader l;
        bool ok = l.Load(p.c_str(), "nis");
        check("dbc_load", ok && l.GetNumRows() == 2 && l.GetCols() == 3);
        if (ok)
        {
            check("dbc_record", l.getRecord(1).getUInt(0) == 9 && l.getRecord(1).getUInt(1) == 200);
            check("dbc_string", strcmp(l.getRecord(0).getString(2), "alpha") == 0 &&
                                strcmp(l.getRecord(1).getString(2), "beta") == 0);
            uint32 n = 0;
            char** idx = nullptr;
            char* data = l.AutoProduceData("nis", n, idx);
            check("dbc_index", n == 10 && idx && idx[9] != nullptr && idx[3] == nullptr);
            char* pool = l.AutoProduceStrings("nis", data);
            check("dbc_strings", pool && strcmp(*(char**)(idx[5] + 8), "alpha") == 0);
            delete[] pool;
            delete[] (char*)idx;
            delete[] data;
        }
        std::string bad = b;
        bad[0] = 'X';
        std::string p2 = tmpfile_with("bad.dbc", bad);
        DBCFileLoader l2;
        check("dbc_reject_magic", !l2.Load(p2.c_str(), "nis"));
    }
    {
        BigNumber n;
        n.SetHexStr("FF");
        check("bignum_dec", std::string(n.AsDecStr()) == "255");
        BigNumber m;
        m.SetHexStr("123456789ABCDEF0");
        check("bignum_hex", std::string(m.AsHexStr()) == "123456789ABCDEF0");
    }
    {
        std::wstring w;
        check("utf8_to_wstr", Utf8toWStr("h\xc3\xa9llo", w) && w.size() == 5 && w[1] == 0xe9);
        std::string back;
        check("wstr_to_utf8", WStrToUtf8(w, back) && back == "h\xc3\xa9llo");
        check("utf8_length", utf8length(back) == 5);
    }
    {
        char out[16] = {0};
        int n = base32_decode("JBSWY3DP", out, sizeof(out));
        check("base32_decode", n == 5 && memcmp(out, "Hello", 5) == 0);
    }
    return g_fail ? 1 : 0;
}
