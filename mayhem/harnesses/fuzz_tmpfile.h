// Shared helper: write the fuzz input to a per-process scratch file under $TMPDIR,
// because the loaders under test take a path and read it with fopen/fread.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <string>
#include <unistd.h>

static std::string FuzzScratchDir()
{
    static std::string dir;
    if (dir.empty())
    {
        const char* tmp = getenv("TMPDIR");
        std::string tmpl = std::string(tmp && *tmp ? tmp : "/tmp") + "/mangos_fuzz_XXXXXX";
        if (!mkdtemp(&tmpl[0]))
            abort();
        dir = tmpl + "/";
    }
    return dir;
}

static std::string FuzzWriteFile(const std::string& name, const uint8_t* data, size_t size)
{
    std::string path = FuzzScratchDir() + name;
    FILE* f = fopen(path.c_str(), "wb");
    if (!f)
        abort();
    if (size && fwrite(data, 1, size, f) != size)
        abort();
    fclose(f);
    return path;
}
