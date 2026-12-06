// 포워드+ 빛 컬링 (M19): 화면을 16 x 16 픽셀 타일로 나누고, 타일마다 "이 타일에 닿을 수 있는 빛" 목록을 만든다.
// 스레드 그룹 하나 = 타일 하나, 스레드 하나 = 픽셀 하나.
//   1. 타일 안 픽셀들의 깊이(프리패스)에서 가장 가까운 / 먼 깊이를 구한다 (groupshared + InterlockedMin / Max)
//   2. 타일 네 모서리와 두 깊이로 뷰 공간 상자를 만든다
//   3. 빛마다 (뷰 공간 구) vs (상자)를 검사해서 닿으면 목록에 넣는다 (스레드 256개가 빛을 나눠서 검사)
//   4. 목록을 결과 버퍼에 쓴다: 타일마다 [빛 수, 빛 번호 0, 빛 번호 1, ...]
// [설계] 타일의 정확한 모양은 잘린 피라미드(절두체)인데, 계산이 쉬운 상자로 감쌌다.
//        상자가 조금 더 커서 실제로는 안 닿는 빛이 들어갈 수 있지만, 닿는 빛이 빠지지는 않는다 (결과 화면은 같다)
// [주의] 셰이더의 kTileSize, kTileStride는 C++ LightCullingPass.h와 같아야 한다

static const uint kTileSize = 16;
static const uint kTileStride = 128;                     // 타일 하나가 쓰는 칸 수 (빛 수 1칸 + 빛 번호 127칸)
static const uint kMaxLightsPerTile = kTileStride - 1;

cbuffer LightCullConstants : register(b0)
{
    float4x4 view;            // 월드 → 뷰 (C++에서 전치해서 넘긴다)
    float projectionScaleX;   // 투영 행렬 _11 (뷰 x / z → 화면 x)
    float projectionScaleY;   // 투영 행렬 _22
    float nearPlane;
    float farPlane;
    uint screenWidth;
    uint screenHeight;
    uint tileCountX;
    uint lightCount;
};

// Mesh.hlsl의 PointLightData와 같은 배치 (C++ LightData)
struct PointLightData
{
    float3 position;
    float range;
    float3 color;
    float intensity;
    float3 direction;
    float type;
    float spotCosOuter;
    float spotCosInner;
    float2 padding;
};

Texture2D<float> depthTexture : register(t0);           // 프리패스 깊이 (0 ~ 1)
StructuredBuffer<PointLightData> lights : register(t1);
RWStructuredBuffer<uint> tileLights : register(u0);     // 결과

groupshared uint tileMinDepth;      // float 깊이를 uint로 본 값 (양수 float는 uint로 봐도 크기 순서가 같다)
groupshared uint tileMaxDepth;
groupshared uint tileLightCount;
groupshared uint tileLightIndices[kMaxLightsPerTile];

// 깊이 버퍼 값(0 ~ 1) → 뷰 공간 z (카메라에서 앞쪽으로 떨어진 거리). 원근 투영(LH)의 식을 거꾸로 푼 것
float ToViewDepth(float depth)
{
    return nearPlane * farPlane / (farPlane - depth * (farPlane - nearPlane));
}

[numthreads(16, 16, 1)]
void CSCullLights(uint3 groupId : SV_GroupID, uint3 threadId : SV_DispatchThreadID, uint groupIndex : SV_GroupIndex)
{
    // 1. 공유 값 초기화 (스레드 하나만). 가장 가까운 깊이는 1(가장 먼 값)에서 시작해서 줄여 간다
    if (groupIndex == 0)
    {
        tileMinDepth = asuint(1.0f);
        tileMaxDepth = 0;
        tileLightCount = 0;
    }
    GroupMemoryBarrierWithGroupSync();

    // 2. 내 픽셀의 깊이를 타일 최소 / 최대에 반영한다. 하늘(깊이 1)은 빛을 받을 표면이 없어서 뺀다
    if (threadId.x < screenWidth && threadId.y < screenHeight)
    {
        float depth = depthTexture.Load(int3((int)threadId.x, (int)threadId.y, 0));
        if (depth < 1.0f)
        {
            InterlockedMin(tileMinDepth, asuint(depth));
            InterlockedMax(tileMaxDepth, asuint(depth));
        }
    }
    GroupMemoryBarrierWithGroupSync();

    // 3. 표면이 하나라도 있는 타일만 빛을 검사한다
    float minDepth = asfloat(tileMinDepth);
    float maxDepth = asfloat(tileMaxDepth);
    if (minDepth <= maxDepth)
    {
        // 3-1. 타일의 화면 범위 → NDC (-1 ~ 1). 화면 y는 아래로, NDC y는 위로 커져서 뒤집는다
        float2 tileStart = float2(groupId.xy * kTileSize);
        float2 tileEnd = min(tileStart + float(kTileSize), float2(screenWidth, screenHeight));
        float ndcLeft = tileStart.x / (float)screenWidth * 2.0f - 1.0f;
        float ndcRight = tileEnd.x / (float)screenWidth * 2.0f - 1.0f;
        float ndcTop = 1.0f - tileStart.y / (float)screenHeight * 2.0f;
        float ndcBottom = 1.0f - tileEnd.y / (float)screenHeight * 2.0f;

        // 3-2. 가까운 깊이 / 먼 깊이에서 네 모서리씩, 모두 8개 점을 뷰 공간으로 되돌려 감싸는 상자를 만든다
        //      (뷰 x = NDC x * z / 투영 _11, 뷰 y = NDC y * z / 투영 _22)
        float depths[2] = { ToViewDepth(minDepth), ToViewDepth(maxDepth) };
        float ndcXs[2] = { ndcLeft, ndcRight };
        float ndcYs[2] = { ndcBottom, ndcTop };
        float3 boxMin = float3(1.0e30f, 1.0e30f, 1.0e30f);
        float3 boxMax = float3(-1.0e30f, -1.0e30f, -1.0e30f);
        for (int d = 0; d < 2; ++d)
        {
            for (int x = 0; x < 2; ++x)
            {
                for (int y = 0; y < 2; ++y)
                {
                    float z = depths[d];
                    float3 corner = float3(ndcXs[x] * z / projectionScaleX, ndcYs[y] * z / projectionScaleY, z);
                    boxMin = min(boxMin, corner);
                    boxMax = max(boxMax, corner);
                }
            }
        }

        // 3-3. 빛마다 구(위치, 범위) vs 상자. 스레드 256개가 빛을 256개씩 건너뛰며 나눠서 검사한다
        //      상자에서 구 중심에 가장 가까운 점까지의 거리가 범위 안이면 닿는다
        for (uint i = groupIndex; i < lightCount; i += kTileSize * kTileSize)
        {
            PointLightData light = lights[i];
            float3 center = mul(float4(light.position, 1.0f), view).xyz;
            float3 closest = clamp(center, boxMin, boxMax);
            float3 offset = center - closest;
            if (dot(offset, offset) <= light.range * light.range)
            {
                // 여러 스레드가 동시에 넣으므로 InterlockedAdd로 자리 번호를 받는다
                uint slot = 0;
                InterlockedAdd(tileLightCount, 1, slot);
                if (slot < kMaxLightsPerTile)
                {
                    tileLightIndices[slot] = i;
                }
            }
        }
    }
    GroupMemoryBarrierWithGroupSync();

    // 4. 결과 쓰기: [빛 수, 빛 번호들]. 칸이 모자라면 앞에서부터 kMaxLightsPerTile개만
    uint tileIndex = groupId.y * tileCountX + groupId.x;
    uint baseIndex = tileIndex * kTileStride;
    uint count = min(tileLightCount, kMaxLightsPerTile);
    if (groupIndex == 0)
    {
        tileLights[baseIndex] = count;
    }
    for (uint j = groupIndex; j < count; j += kTileSize * kTileSize)
    {
        tileLights[baseIndex + 1 + j] = tileLightIndices[j];
    }
}
