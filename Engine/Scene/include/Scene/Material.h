#pragma once

namespace le::scene
{
    struct Color
    {
        float r = 0.8f;
        float g = 0.8f;
        float b = 0.8f;
        float a = 1.0f;
    };

    // 어떤 노멀맵을 붙일지. None이면 노멀맵 없이 정점 노멀을 그대로 쓴다.
    // [설계] Scene은 파일과 텍스처를 모른다. 번호와 UI에 보여 줄 이름만 들고 있고,
    //        "이 번호는 어떤 이미지 파일인가"는 Renderer가 정한다. (Core / Scene은 그래픽스를 모른다는 규칙)
    enum class NormalMap
    {
        None,
        Tiles,   // 사각 타일 (줄눈이 들어가 있다)
        Bricks,  // 엇갈린 벽돌
        Bumps,   // 둥근 돌기
        Count
    };

    // UI에 보여 줄 이름 ("None", "Tiles", ...)
    const char* GetNormalMapName(NormalMap normalMap);

    // 어떤 색(알베도) 텍스처를 붙일지. None이면 baseColor 한 가지 색이다. (M14)
    // 무늬는 노멀맵과 같은 세 가지라서 같은 이름을 고르면 줄눈 위치가 맞는다. 하지만 따로 고를 수 있다
    // (색과 요철은 서로 다른 성질이라서. 예: 벽돌 요철 + 단색)
    enum class AlbedoMap
    {
        None,
        Tiles,
        Bricks,
        Bumps,
        Count
    };

    const char* GetAlbedoMapName(AlbedoMap albedoMap);

    // 메시 표면의 재질. PBR(metallic / roughness 방식)에서 쓰는 값이다
    struct Material
    {
        Color baseColor;                       // 기본 색 (금속이면 반사되는 빛의 색)
        float metallic = 0.0f;                 // 0 = 비금속(플라스틱, 돌), 1 = 금속
        float roughness = 0.5f;                // 0 = 거울처럼 매끈, 1 = 아주 거침
        NormalMap normalMap = NormalMap::None;
        AlbedoMap albedoMap = AlbedoMap::None; // 최종 색 = 텍스처 색 x baseColor
    };

    // 모든 값이 같은지 (Undo 기록을 할지 정할 때 쓴다)
    bool IsSameMaterial(const Material& a, const Material& b);
}
