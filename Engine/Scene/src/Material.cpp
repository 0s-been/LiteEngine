#include "Scene/Material.h"

namespace le::scene
{
    // 순서는 NormalMap enum과 같다
    static const char* kNormalMapNames[] = { "None", "Tiles", "Bricks", "Bumps" };
    static_assert(sizeof(kNormalMapNames) / sizeof(kNormalMapNames[0]) == static_cast<size_t>(NormalMap::Count),
                  "NormalMap을 추가하면 kNormalMapNames에도 이름을 추가해야 한다");

    const char* GetNormalMapName(NormalMap normalMap)
    {
        int index = static_cast<int>(normalMap);
        if (index < 0 || index >= static_cast<int>(NormalMap::Count))
        {
            return "Unknown";
        }
        return kNormalMapNames[index];
    }

    // 순서는 AlbedoMap enum과 같다
    static const char* kAlbedoMapNames[] = { "None", "Tiles", "Bricks", "Bumps" };
    static_assert(sizeof(kAlbedoMapNames) / sizeof(kAlbedoMapNames[0]) == static_cast<size_t>(AlbedoMap::Count),
                  "AlbedoMap을 추가하면 kAlbedoMapNames에도 이름을 추가해야 한다");

    const char* GetAlbedoMapName(AlbedoMap albedoMap)
    {
        int index = static_cast<int>(albedoMap);
        if (index < 0 || index >= static_cast<int>(AlbedoMap::Count))
        {
            return "Unknown";
        }
        return kAlbedoMapNames[index];
    }

    bool IsSameMaterial(const Material& a, const Material& b)
    {
        bool sameColor = a.baseColor.r == b.baseColor.r && a.baseColor.g == b.baseColor.g &&
                         a.baseColor.b == b.baseColor.b && a.baseColor.a == b.baseColor.a;
        bool sameSurface = a.metallic == b.metallic && a.roughness == b.roughness;
        bool sameTextures = a.normalMap == b.normalMap && a.albedoMap == b.albedoMap;
        return sameColor && sameSurface && sameTextures;
    }
}
