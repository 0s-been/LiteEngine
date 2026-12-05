// 단색 메시 셰이더: 방향광 Lambert + 약한 ambient
// [주의] 행렬은 C++에서 전치(Transpose)해서 넘긴다. 그래서 여기서는 DirectXMath와 같은 mul(벡터, 행렬) 순서로 곱한다.
// [주의] 아래 cbuffer 배치는 Renderer/src/ShaderConstants.h의 구조체와 같아야 한다.

cbuffer FrameConstants : register(b0)
{
    float4x4 viewProjection;
    float3 lightDirection;   // 빛이 "나아가는" 방향 (정규화됨)
    float ambient;           // 빛을 받지 않는 면의 최소 밝기 (0 ~ 1)
};

cbuffer ObjectConstants : register(b1)
{
    float4x4 world;
    float4x4 normalMatrix;   // world의 역행렬의 전치. 비균일 스케일에서도 법선이 휘지 않게 한다
    float4 color;
};

// GPU 인스턴싱용: 인스턴스마다 위 ObjectConstants와 같은 값. C++의 ObjectConstantData 배열을 그대로 올린다
struct InstanceData
{
    float4x4 world;
    float4x4 normalMatrix;
    float4 color;
};
StructuredBuffer<InstanceData> instances : register(t0);

struct VSInput
{
    float3 position : POSITION;
    float3 normal : NORMAL;
};

struct PSInput
{
    float4 position : SV_POSITION;
    float3 normal : NORMAL;
    float4 color : COLOR;    // 일반 그리기는 상수 버퍼의 색, 인스턴싱은 인스턴스의 색
};

PSInput VSMain(VSInput input)
{
    PSInput output;
    float4 worldPosition = mul(float4(input.position, 1.0f), world);
    output.position = mul(worldPosition, viewProjection);
    // 법선은 방향이라 w = 0 (이동의 영향을 받지 않는다)
    output.normal = mul(float4(input.normal, 0.0f), normalMatrix).xyz;
    output.color = color;
    return output;
}

// GPU 인스턴싱: 같은 메시를 instanceId만 바꿔 여러 번 그린다. 행렬과 색은 instances 배열에서 읽는다
PSInput VSInstanced(VSInput input, uint instanceId : SV_InstanceID)
{
    InstanceData instance = instances[instanceId];

    PSInput output;
    float4 worldPosition = mul(float4(input.position, 1.0f), instance.world);
    output.position = mul(worldPosition, viewProjection);
    output.normal = mul(float4(input.normal, 0.0f), instance.normalMatrix).xyz;
    output.color = instance.color;
    return output;
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float3 normal = normalize(input.normal);

    // 빛을 "향하는" 방향(-lightDirection)과 법선이 이루는 각도로 밝기를 정한다 (Lambert)
    float diffuse = saturate(dot(normal, -lightDirection));
    float brightness = ambient + (1.0f - ambient) * diffuse;

    return float4(input.color.rgb * brightness, input.color.a);
}

// 조명 없이 색 그대로. 선택 하이라이트(와이어프레임)에 쓴다
float4 PSUnlit(PSInput input) : SV_TARGET
{
    return input.color;
}
