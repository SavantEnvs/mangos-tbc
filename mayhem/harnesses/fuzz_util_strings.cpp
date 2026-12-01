// Fuzz the shared helpers realmd/mangosd apply to client-supplied strings
// (src/shared/Util/Util.cpp, Auth/base32.cpp, Auth/BigNumber.cpp): UTF-8 <-> wide
// conversion, length/truncation, splitting, time-string parsing, IP checks,
// base32 (authenticator token keys) and hex big numbers (SRP6 v/s values).
// The first byte picks the helper; the rest is the string.
#include "Common.h"
#include "Util/Util.h"
#include "Auth/base32.h"
#include "Auth/BigNumber.h"
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 1)
        return -1;
    uint8_t sel = data[0];
    std::string s(reinterpret_cast<const char*>(data + 1), size - 1);
    switch (sel % 6)
    {
        case 0:
        {
            std::wstring w;
            if (Utf8toWStr(s, w))
            {
                std::string back;
                WStrToUtf8(w, back);
            }
            std::wstring w2;
            Utf8toWStr(s, w2, sel >> 3);
            break;
        }
        case 1:
        {
            std::string t = s;
            size_t len = utf8length(t);
            std::string u = s;
            utf8truncate(u, len / 2);
            break;
        }
        case 2:
        {
            Tokens tok = StrSplit(s, ",");
            (void)tok.size();
            (void)TimeStringToSecs(s);
            break;
        }
        case 3:
            (void)IsIPAddress(s.c_str());
            break;
        case 4:
        {
            char out[128];
            (void)base32_decode(s.c_str(), out, sizeof(out));
            break;
        }
        case 5:
        {
            BigNumber n;
            n.SetHexStr(s.c_str());
            (void)n.AsHexStr();
            (void)n.AsDecStr();
            break;
        }
    }
    return 0;
}
