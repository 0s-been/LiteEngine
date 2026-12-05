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

    bool IsSameMaterial(const Material& a, const Material& b)
    {
        bool sameColor = a.baseColor.r == b.baseColor.r && a.baseColor.g == b.baseColor.g &&
                         a.baseColor.b == b.baseColor.b && a.baseColor.a == b.baseColor.a;
        bool sameSurface = a.metallic == b.metallic && a.roughness == b.roughness;
        bool sameNormalMap = a.normalMap == b.normalMap;
        return sameColor && sameSurface && sameNormalMap;
    }
}
