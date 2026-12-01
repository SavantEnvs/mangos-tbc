/* Fuzz the bundled libmpq (dep/libmpq) as the map/vmap extractors use it: open an
 * MPQ archive, walk its hash/block tables and read (decrypt + decompress) every
 * file. The input is the archive. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include "libmpq/mpq.h"

static char g_path[4096];

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc; (void)argv;
    const char *tmp = getenv("TMPDIR");
    snprintf(g_path, sizeof(g_path), "%s/mangos_mpq_XXXXXX", (tmp && *tmp) ? tmp : "/tmp");
    int fd = mkstemp(g_path);
    if (fd < 0)
        abort();
    close(fd);
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    FILE *f = fopen(g_path, "wb");
    if (!f)
        abort();
    if (size && fwrite(data, 1, size, f) != size)
        abort();
    fclose(f);

    mpq_archive_s *archive = NULL;
    if (libmpq__archive_open(&archive, g_path, -1) != 0)
        return 0;
    uint32_t files = 0;
    libmpq__archive_files(archive, &files);
    for (uint32_t i = 0; i < files && i < 64; ++i)
    {
        libmpq__off_t unpacked = 0;
        if (libmpq__file_unpacked_size(archive, i, &unpacked) != 0)
            continue;
        if (unpacked <= 0 || unpacked > (1 << 20))
            continue; /* bound the output buffer the harness allocates */
        uint8_t *buf = (uint8_t *)malloc((size_t)unpacked);
        libmpq__off_t transferred = 0;
        libmpq__file_read(archive, i, buf, unpacked, &transferred);
        free(buf);
    }
    libmpq__archive_close(archive);
    return 0;
}
