// GPU 컬링 (M16): 절두체 컬링을 컴퓨트 셰이더로 하고, 그 결과를 ExecuteIndirect의 그리기 인자로 바로 쓴다.
//   CSResetArgs: 묶음마다 그리기 인자를 초기값(인스턴스 수 = 0)으로 되돌린다
//   CSCull: 인스턴스마다 월드 상자를 만들어 절두체와 비교하고, 보이면
//           (1) 자기 묶음의 인스턴스 수를 원자적으로 1 늘리고, 늘리기 전 값을 자리 번호로 받아서
//           (2) 결과 배열의 "묶음 시작 + 자리 번호"에 자기 데이터를 복사한다
// [주의] 스레드 수천 개가 같은 인스턴스 수를 동시에 늘리므로 그냥 += 하면 값이 섞인다. InterlockedAdd를 써야 한다

// Mesh.hlsl의 InstanceData와 같은 배치 (C++ ObjectConstantData)
struct InstanceData
{
    float4x4 world;
    float4x4 normalMatrix;
    float4 color;
    float4 material;
};

// 인스턴스마다 컬링에 필요한 값 (C++ CullItem)
struct CullItem
{
    float3 boundsMin;   // 메시 로컬 상자
    uint batchIndex;
    float3 boundsMax;
    uint outputStart;   // 이 묶음이 결과 배열에서 시작하는 번호
};

// D3D12_DRAW_INDEXED_ARGUMENTS와 같은 배치 (20바이트)
struct DrawArgs
{
    uint indexCountPerInstance;
    uint instanceCount;
    uint startIndexLocation;
    int baseVertexLocation;
    uint startInstanceLocation;
};

cbuffer CullConstants : register(b0)
{
    float4 planes[6];   // xyz = 안쪽을 보는 법선, w = 거리. dot(n, p) + w >= 0 이면 안쪽 (C++ core::Frustum과 같다)
    uint instanceCount;
    uint batchCount;
    uint2 padding;
};

StructuredBuffer<InstanceData> instances : register(t0);
StructuredBuffer<CullItem> items : register(t1);
StructuredBuffer<DrawArgs> argTemplates : register(t2);
RWStructuredBuffer<InstanceData> culledInstances : register(u0);
RWStructuredBuffer<DrawArgs> drawArgs : register(u1);

[numthreads(64, 1, 1)]
void CSResetArgs(uint3 threadId : SV_DispatchThreadID)
{
    if (threadId.x >= batchCount)
    {
        return;
    }
    drawArgs[threadId.x] = argTemplates[threadId.x];
}

[numthreads(64, 1, 1)]
void CSCull(uint3 threadId : SV_DispatchThreadID)
{
    // 그룹 크기(64)로 올림해서 디스패치했기 때문에 마지막 그룹에는 남는 스레드가 있다
    if (threadId.x >= instanceCount)
    {
        return;
    }

    CullItem item = items[threadId.x];
    InstanceData instance = instances[threadId.x];

    // 1. 로컬 상자 → 중심과 반 크기
    float3 localCenter = (item.boundsMin + item.boundsMax) * 0.5f;
    float3 localExtent = (item.boundsMax - item.boundsMin) * 0.5f;

    // 2. 월드 상자 (C++ core::TransformBounds와 같은 결과)
    //    중심은 그대로 변환하고, 반 크기는 행렬 각 성분의 절댓값으로 "가장 많이 늘어나는 쪽"을 더한다
    //    (이 프로젝트는 행 벡터 x 행렬이라서 world[행][열]에서 행이 로컬 축이다)
    float4x4 world = instance.world;
    float3 worldCenter = mul(float4(localCenter, 1.0f), world).xyz;
    float3 worldExtent;
    worldExtent.x = abs(world[0][0]) * localExtent.x + abs(world[1][0]) * localExtent.y + abs(world[2][0]) * localExtent.z;
    worldExtent.y = abs(world[0][1]) * localExtent.x + abs(world[1][1]) * localExtent.y + abs(world[2][1]) * localExtent.z;
    worldExtent.z = abs(world[0][2]) * localExtent.x + abs(world[1][2]) * localExtent.y + abs(world[2][2]) * localExtent.z;

    // 3. 평면 6개 검사: 상자에서 평면 안쪽으로 가장 멀리 나간 점마저 바깥이면 안 보인다
    //    (가장 멀리 나간 점까지의 거리 = 중심 거리 + 반 크기를 법선 쪽으로 투영한 길이)
    for (int i = 0; i < 6; ++i)
    {
        float3 normal = planes[i].xyz;
        float centerDistance = dot(normal, worldCenter) + planes[i].w;
        float radius = dot(abs(normal), worldExtent);
        if (centerDistance + radius < 0.0f)
        {
            return;
        }
    }

    // 4. 보인다: 자리 번호를 받고 결과 배열에 복사한다
    uint slot = 0;
    InterlockedAdd(drawArgs[item.batchIndex].instanceCount, 1, slot);
    culledInstances[item.outputStart + slot] = instance;
}
