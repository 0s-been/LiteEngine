#include "Scene/Light.h"

namespace le::scene
{
    const char* GetLightTypeName(LightType type)
    {
        if (type == LightType::Spot)
        {
            return "Spot";
        }
        return "Point";
    }

    bool IsSameLight(const Light& a, const Light& b)
    {
        bool sameColor = a.color.r == b.color.r && a.color.g == b.color.g && a.color.b == b.color.b;
        bool sameValues = a.type == b.type && a.intensity == b.intensity && a.range == b.range;
        bool sameSpot = a.spotInnerDegrees == b.spotInnerDegrees && a.spotOuterDegrees == b.spotOuterDegrees;
        return sameColor && sameValues && sameSpot;
    }
}
