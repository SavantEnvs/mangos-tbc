// Fuzz the client .dbc file loader (src/shared/Database/DBCFileLoader.cpp) the way
// DBCStore::Load drives it: Load(path, fmt), then AutoProduceData + AutoProduceStrings
// and record reads. The first input byte picks one of the server's real DBC formats
// (src/game/Server/DBCfmt.h); the rest is the file.
#include "Database/DBCFileLoader.h"
#include "fuzz_tmpfile.h"

static const char* const kFormats[] = {
    "iiinixxxxxissssssssssssssssxiiiiixx",       // AreaTable
    "niffffffff",                                // AreaTrigger
    "ni",                                        // BankBagSlotPrices
    "niiiiiiiiiiiixxssssssssssssssssxx",         // BattlemasterList
    "diiiiixxxi",                                // CharSections
    "nixssssssssssssssssxsxx",                   // ChatChannels-like (strings + skipped)
    "nfffffffffi",                               // floats
    "nbbbbixxxxx",                               // bytes
    "nlllisssssssssssssssssx",                   // longs + strings
};

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 1)
        return -1;
    const char* fmt = kFormats[data[0] % (sizeof(kFormats) / sizeof(kFormats[0]))];
    std::string path = FuzzWriteFile("input.dbc", data + 1, size - 1);

    DBCFileLoader loader;
    if (!loader.Load(path.c_str(), fmt))
        return 0;

    uint32 records = 0;
    char** indexTable = nullptr;
    char* table = loader.AutoProduceData(fmt, records, indexTable);
    char* strings = table ? loader.AutoProduceStrings(fmt, table) : nullptr;

    uint32 rows = loader.GetNumRows();
    uint32 cols = loader.GetCols();
    for (uint32 r = 0; r < rows && r < 64; ++r)
    {
        DBCFileLoader::Record rec = loader.getRecord(r);
        for (uint32 c = 0; c < cols && c < 64; ++c)
            (void)rec.getUInt(c);
    }

    delete[] strings;
    delete[] reinterpret_cast<char*>(indexTable);
    delete[] table;
    return 0;
}
