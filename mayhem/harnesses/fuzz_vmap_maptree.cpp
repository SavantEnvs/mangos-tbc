// Fuzz the vmap map loader mangosd uses for line of sight / height / area queries:
// VMapManager2::loadMap -> StaticMapTree::InitMap (.vmtree: BIH + global spawns) and
// LoadMapTile (.vmtile: ModelSpawn records), which load the referenced .vmo models,
// followed by the collision queries the server runs on a loaded map.
//
// Input layout: u16 LE length of the .vmtree part, u16 LE length of the .vmtile part,
// then the .vmtree bytes, the .vmtile bytes, and the rest is model.vmo (spawns name
// models; "model" resolves to it). All three files are rewritten for every input and
// a fresh VMapManager2 is used, so nothing carries over between inputs.
#include "vmap/VMapManager2.h"
#include "vmap/MapTree.h"
#include "fuzz_tmpfile.h"

using namespace VMAP;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 4)
        return -1;
    size_t treeLen = data[0] | (data[1] << 8);
    size_t tileLen = data[2] | (data[3] << 8);
    data += 4;
    size -= 4;
    if (treeLen > size)
        treeLen = size;
    if (tileLen > size - treeLen)
        tileLen = size - treeLen;

    FuzzWriteFile(VMapManager2::getMapFileName(0), data, treeLen);
    FuzzWriteFile(StaticMapTree::getTileFileName(0, 32, 32), data + treeLen, tileLen);
    FuzzWriteFile("model.vmo", data + treeLen + tileLen, size - treeLen - tileLen);

    VMapManager2 mgr;
    std::string dir = FuzzScratchDir();
    if (mgr.loadMap(dir.c_str(), 0, 32, 32) == VMAP_LOAD_RESULT_OK)
    {
        const float pts[][3] = { {0.f, 0.f, 0.f}, {5.f, 5.f, 50.f}, {-100.f, 20.f, 10.f}, {300.f, -300.f, 100.f} };
        for (const auto& p : pts)
        {
            mgr.isInLineOfSight(0, p[0], p[1], p[2] + 100.f, p[0] + 10.f, p[1] - 10.f, p[2] - 100.f, false);
            mgr.getHeight(0, p[0], p[1], p[2] + 50.f, 200.f);
            float z = p[2] + 50.f;
            uint32 flags = 0;
            int32 adt = 0, root = 0, group = 0;
            mgr.getAreaInfo(0, p[0], p[1], z, flags, adt, root, group);
            float level = 0.f, floor = 0.f;
            uint32 type = 0;
            mgr.GetLiquidLevel(0, p[0], p[1], p[2] + 50.f, 0xFF, level, floor, type);
        }
        mgr.unloadMap(0, 32, 32);
    }
    mgr.unloadMap(0);
    return 0;
}
