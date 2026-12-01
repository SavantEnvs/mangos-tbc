// Fuzz the vmap model loader (src/game/vmap/WorldModel.cpp): WorldModel::readFile
// parses a .vmo file (GroupModel, WmoLiquid, BIH trees), then the collision queries
// mangosd runs on a loaded model walk the parsed trees.
#include "vmap/WorldModel.h"
#include "vmap/MapTree.h"
#include "fuzz_tmpfile.h"

using namespace VMAP;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    std::string path = FuzzWriteFile("input.vmo", data, size);
    WorldModel model;
    if (!model.readFile(path))
        return 0;

    G3D::Vector3 down(0.f, 0.f, -1.f);
    const G3D::Vector3 points[] = { G3D::Vector3(0.f, 0.f, 0.f), G3D::Vector3(1.f, 1.f, 10.f),
                                    G3D::Vector3(-50.f, 20.f, 100.f) };
    for (const G3D::Vector3& p : points)
    {
        float dist = 1000.f;
        G3D::Ray ray = G3D::Ray::fromOriginAndDirection(p, down);
        model.IntersectRay(ray, dist, false);
        AreaInfo info;
        dist = 1000.f;
        model.IntersectPoint(p, down, dist, info);
        GroupLocationInfo ginfo;
        dist = 1000.f;
        model.GetLocationInfo(p, down, dist, ginfo);
    }
    return 0;
}
