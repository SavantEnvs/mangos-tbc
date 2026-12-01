// Fuzz the server configuration parser (src/shared/Config/Config.cpp) used for
// mangosd.conf / realmd.conf: SetSource parses the file, then the typed getters
// the daemons call convert values.
#include "Config/Config.h"
#include "fuzz_tmpfile.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    std::string path = FuzzWriteFile("input.conf", data, size);
    Config config;
    if (!config.SetSource(path, "MangosFuzz_"))
        return 0;
    // Each key is read with the getter the daemons use for it (realmd/mangosd Main.cpp, World.cpp).
    (void)config.GetStringDefault("LoginDatabaseInfo", "");
    (void)config.GetStringDefault("BindIP", "0.0.0.0");
    (void)config.GetStringDefault("DataDir", "./");
    (void)config.GetIntDefault("RealmServerPort", 3724);
    (void)config.GetIntDefault("ConfVersion", 0);
    (void)config.GetIntDefault("WrongPass.MaxCount", 0);
    (void)config.GetBoolDefault("WrongPass.BanType", false);
    (void)config.GetBoolDefault("Console.Enable", true);
    (void)config.GetFloatDefault("Rate.Health", 1.0f);
    return 0;
}
