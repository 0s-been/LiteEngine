// 단색 메시 셰이더: 방향광 Lambert + 약한 ambient + 섀도우맵 그림자
// [주의] 행렬은 C++에서 전치(Transpose)해서 넘긴다. 그래서 여기서는 DirectXMath와 같은 mul(벡터, 행렬) 순서로 곱한다.
// [주의] 아래 cbuffer 배치는 Renderer/src/ShaderConstants.h의 구조체와 같아야 한다.

cbuffer FrameConstants : register(b0)
{
    float4x4 viewProjection;      // 섀도우 패스에서는 빛의 view * projection
    float4x4 view;                // 카메라 뷰 행렬 (프리패스에서 노멀을 뷰 공간으로)
    float4x4 lightViewProjection; // 월드 → 섀도우맵 공간
    float3 lightDirection;        // 빛이 "나아가는" 방향 (정규화됨)
    float ambient;                // 빛을 받지 않는 면의 최소 밝기 (0 ~ 1)
    float shadowEnabled;          // 1이면 그림자 비교
    float softShadows;            // 1이면 PCF 3x3
    float shadowBias;             // 비교 전에 깊이에서 빼는 값 (shadow acne 방지)
    float shadowTexelSize;        // 1 / 섀도우맵 크기
    float ssaoEnabled;            // 1이면 ambient에 SSAO 결과를 곱한다
    float3 framePadding;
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

// 섀도우맵(빛 시점 깊이)과 비교 샘플러. SampleCmp는 "넘긴 값 <= 저장된 깊이"면 1(빛), 아니면 0(그림자)
Texture2D<float> shadowMap : register(t1);
SamplerComparisonState shadowSampler : register(s0);

// SSAO 결과 (1 = 안 가려짐). 씬 뷰와 크기가 같아서 픽셀 좌표로 바로 읽는다
Texture2D<float> aoMap : register(t2);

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
    float3 worldPosition : TEXCOORD0; // 그림자 비교용
};

PSInput VSMain(VSInput input)
{
    PSInput output;
    float4 worldPosition = mul(float4(input.position, 1.0f), world);
    output.position = mul(worldPosition, viewProjection);
    // 법선은 방향이라 w = 0 (이동의 영향을 받지 않는다)
    output.normal = mul(float4(input.normal, 0.0f), normalMatrix).xyz;
    output.color = color;
    output.worldPosition = worldPosition.xyz;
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
    output.worldPosition = worldPosition.xyz;
    return output;
}

// 이 월드 위치가 빛을 받는 비율 (0 = 완전히 그림자, 1 = 빛)
float ComputeShadow(float3 worldPosition)
{
    // 1. 월드 → 섀도우맵 공간. 직교 투영이라 w는 1이지만 규칙대로 나눈다
    float4 lightClip = mul(float4(worldPosition, 1.0f), lightViewProjection);
    float3 lightNdc = lightClip.xyz / lightClip.w;

    // 2. NDC(-1 ~ 1, y 위쪽) → 텍스처 좌표(0 ~ 1, v 아래쪽)
    float2 shadowUv = float2(lightNdc.x * 0.5f + 0.5f, 0.5f - lightNdc.y * 0.5f);

    // 3. 내 깊이에서 bias를 빼고 비교한다. bias가 없으면 면이 자기 자신의 그림자에 가려 줄무늬가 생긴다 (acne)
    float compareDepth = lightNdc.z - shadowBias;

    // [주의] 중간에 return하면 FXC가 "초기화 안 된 변수" 경고(X4000)를 내서 결과를 변수 하나에 모은다
    float lit = 0.0f;
    if (softShadows < 0.5f)
    {
        lit = shadowMap.SampleCmpLevelZero(shadowSampler, shadowUv, compareDepth);
    }
    else
    {
        // 4. PCF 3x3: 주변 9개 텍셀을 각각 비교해서 평균. 경계가 부드러워진다
        for (int y = -1; y <= 1; ++y)
        {
            for (int x = -1; x <= 1; ++x)
            {
                float2 offset = float2(x, y) * shadowTexelSize;
                lit += shadowMap.SampleCmpLevelZero(shadowSampler, shadowUv + offset, compareDepth);
            }
        }
        lit = lit / 9.0f;
    }
    return lit;
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float3 normal = normalize(input.normal);

    // 빛을 "향하는" 방향(-lightDirection)과 법선이 이루는 각도로 밝기를 정한다 (Lambert)
    float diffuse = saturate(dot(normal, -lightDirection));

    // 그림자 안이면 direct light(diffuse)만 줄인다. ambient는 그대로 남아서 완전히 검게 되지 않는다
    if (shadowEnabled > 0.5f)
    {
        diffuse = diffuse * ComputeShadow(input.worldPosition);
    }
    // SSAO: 주변이 막힌 곳일수록 ambient(간접광 대신 쓰는 고정 밝기)를 줄인다. 직접광(diffuse)은 그대로
    // SV_POSITION.xy는 픽셀 중심 좌표라서 MSAA를 켜도 같은 AO 픽셀을 읽는다
    float ambientLight = ambient;
    if (ssaoEnabled > 0.5f)
    {
        ambientLight = ambient * aoMap.Load(int3(input.position.xy, 0));
    }
    float brightness = ambientLight + (1.0f - ambient) * diffuse;

    return float4(input.color.rgb * brightness, input.color.a);
}

// 조명 없이 색 그대로. 선택 하이라이트(와이어프레임)에 쓴다
float4 PSUnlit(PSInput input) : SV_TARGET
{
    return input.color;
}

// 노멀 + 깊이 프리패스: 뷰 공간 노멀을 노멀 텍스처에 쓴다 (깊이는 깊이 버퍼에 자동으로 써진다)
// a = 1은 "여기에 물체가 있음" 표시. 지울 때 a = 0이라 SSAO가 빈 곳을 구분할 수 있다
float4 PSNormal(PSInput input) : SV_TARGET
{
    float3 worldNormal = normalize(input.normal);
    float3 viewNormal = normalize(mul(float4(worldNormal, 0.0f), view).xyz);
    return float4(viewNormal, 1.0f);
}
