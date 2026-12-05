// 큐브맵 스카이박스: 카메라를 둘러싼 큐브를 그리고, 큐브 위의 점 방향으로 큐브맵을 읽는다.
// [주의] 행렬은 C++에서 전치해서 넘긴다 (Mesh.hlsl과 같은 규칙)

cbuffer SkyboxConstants : register(b0)
{
    float4x4 skyViewProjection;   // 이동을 뺀 view * projection
    float gammaCorrection;        // 1이면 큐브맵 색(sRGB)을 선형으로 바꾼다
};

TextureCube skyCubemap : register(t0);
SamplerState linearSampler : register(s0);

struct VSOutput
{
    float4 position : SV_POSITION;
    float3 direction : TEXCOORD0;   // 큐브맵을 읽을 방향 (큐브 위의 점 = 카메라에서 본 방향)
};

// 큐브 6면 x 삼각형 2개 x 정점 3개 = 36개. 정점 버퍼 없이 SV_VertexID로 고른다
// 컬링을 끄고 그려서 감기 순서는 맞추지 않아도 된다
static const float3 kCubeCorners[8] =
{
    float3(-1, -1, -1), float3( 1, -1, -1), float3( 1,  1, -1), float3(-1,  1, -1),
    float3(-1, -1,  1), float3( 1, -1,  1), float3( 1,  1,  1), float3(-1,  1,  1)
};

static const uint kCubeIndices[36] =
{
    0, 1, 2, 0, 2, 3,   // -Z
    4, 6, 5, 4, 7, 6,   // +Z
    0, 3, 7, 0, 7, 4,   // -X
    1, 5, 6, 1, 6, 2,   // +X
    3, 2, 6, 3, 6, 7,   // +Y
    0, 4, 5, 0, 5, 1    // -Y
};

VSOutput VSSkybox(uint vertexId : SV_VertexID)
{
    float3 corner = kCubeCorners[kCubeIndices[vertexId]];

    VSOutput output;
    float4 clipPosition = mul(float4(corner, 1.0f), skyViewProjection);
    // z를 w로 바꾸면 원근 나누기 뒤 깊이가 항상 1(가장 먼 곳)이 된다. 그래서 하늘은 모든 오브젝트 뒤에 있다
    output.position = clipPosition.xyww;
    output.direction = corner;
    return output;
}

float4 PSSkybox(VSOutput input) : SV_TARGET
{
    float3 color = skyCubemap.Sample(linearSampler, input.direction).rgb;
    // 큐브맵 그림은 "보이는 색"(sRGB)으로 만들었다. 톤 매핑 패스가 마지막에 sRGB로 바꾸니 여기서는 선형으로
    if (gammaCorrection > 0.5f)
    {
        color = pow(abs(color), 2.2f);
    }
    return float4(color, 1.0f);
}
