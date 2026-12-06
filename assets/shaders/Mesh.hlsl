// 메시 셰이더: 방향광 PBR(Cook-Torrance) 또는 Lambert + 약한 ambient + 섀도우맵 그림자 + SSAO
// [주의] 행렬은 C++에서 전치(Transpose)해서 넘긴다. 그래서 여기서는 DirectXMath와 같은 mul(벡터, 행렬) 순서로 곱한다.
// [주의] 아래 cbuffer 배치는 Renderer/src/ShaderConstants.h의 구조체와 같아야 한다.

cbuffer FrameConstants : register(b0)
{
    float4x4 viewProjection;      // 섀도우 패스에서는 빛의 view * projection
    float4x4 view;                // 카메라 뷰 행렬 (프리패스에서 노멀을 뷰 공간으로)
    float4x4 lightViewProjections[3]; // 구간(CSM)마다 월드 → 섀도우맵 공간
    float3 lightDirection;        // 빛이 "나아가는" 방향 (정규화됨)
    float ambient;                // 빛을 받지 않는 면의 최소 밝기 (0 ~ 1)
    float shadowEnabled;          // 1이면 그림자 비교
    float softShadows;            // 1이면 PCF 3x3
    float shadowBias;             // 비교 전에 깊이에서 빼는 값 (shadow acne 방지)
    float shadowTexelSize;        // 1 / 섀도우맵 크기
    float ssaoEnabled;            // 1이면 ambient에 SSAO 결과를 곱한다
    float pbrEnabled;             // 1이면 PBR, 0이면 Lambert
    float normalMapping;          // 1이면 노멀맵을 읽는다
    float cascadeCount;           // 쓰는 구간 수 (CSM을 끄면 1)
    float3 cameraPosition;        // 카메라 월드 위치 (반사광 계산)
    float gammaCorrection;        // 1이면 색을 sRGB → 선형으로 바꿔서 계산한다 (출력 쪽 변환은 톤 매핑 패스가 한다)
    float iblEnabled;             // 1이면 간접광을 IBL 텍스처에서 읽는다 (M12)
    float iblIntensity;           // IBL 간접광 세기
    float prefilteredMaxMip;      // prefiltered 큐브맵의 마지막 밉 (roughness 1)
    float showCascades;           // 1이면 구간마다 색을 칠한다 (디버그)
    float4 cascadeSplits;         // xyz: 구간 i가 끝나는 카메라 깊이, w: 그림자가 흐려지기 시작하는 깊이
    float4 cascadeNormalOffsets;  // xyz: 구간마다 normal offset 최대 거리 (월드 단위)
    float parallaxEnabled;        // 1이면 시차 매핑 (노멀맵이 있는 오브젝트만)
    float parallaxScale;          // 가장 깊은 곳의 깊이 (UV 단위)
    float lightCount;             // t8 빛 목록에서 읽을 개수 (M17)
    float sunIntensity;           // 방향광(해) 세기 배율. 0이면 밤 (M17)
    float4x4 inverseViewProjection; // 화면 좌표 + 깊이 → 월드 위치 (디퍼드 조명 패스, M18)
    float4 forwardPlus;           // x = 1이면 타일 빛 목록만 계산, y = 가로 타일 수, z = 1이면 타일 빛 수 표시 (M19)
};

cbuffer ObjectConstants : register(b1)
{
    float4x4 world;
    float4x4 normalMatrix;   // world의 역행렬의 전치. 비균일 스케일에서도 법선이 휘지 않게 한다
    float4 color;
    float4 material;         // x = metallic, y = roughness
};

// GPU 인스턴싱용: 인스턴스마다 위 ObjectConstants와 같은 값. C++의 ObjectConstantData 배열을 그대로 올린다
struct InstanceData
{
    float4x4 world;
    float4x4 normalMatrix;
    float4 color;
    float4 material;
};
StructuredBuffer<InstanceData> instances : register(t0);

// 점광원 / 스포트 (M17). C++의 LightData 배열을 그대로 올린다
struct PointLightData
{
    float3 position;
    float range;          // 이 거리에서 빛이 0
    float3 color;         // sRGB 색 (감마 보정을 켜면 선형으로 바꿔서 쓴다)
    float intensity;
    float3 direction;     // 스포트가 비추는 방향
    float type;           // 0 = 점광원, 1 = 스포트
    float spotCosOuter;
    float spotCosInner;
    float2 padding;
};
StructuredBuffer<PointLightData> pointLights : register(t8);

// 포워드+ (M19): 타일마다 [빛 수, 빛 번호...]. LightCulling.hlsl이 만든다
// [주의] kTileSize, kTileStride는 LightCulling.hlsl, C++ LightCullingPass.h와 같아야 한다
static const uint kTileSize = 16;
static const uint kTileStride = 128;
StructuredBuffer<uint> tileLights : register(t13);

// 섀도우맵(빛 시점 깊이) 배열과 비교 샘플러. 구간마다 한 장.
// SampleCmp는 "넘긴 값 <= 저장된 깊이"면 1(빛), 아니면 0(그림자)
Texture2DArray<float> shadowMap : register(t1);
SamplerComparisonState shadowSampler : register(s0);

// SSAO 결과 (1 = 안 가려짐). 씬 뷰와 크기가 같아서 픽셀 좌표로 바로 읽는다
Texture2D<float> aoMap : register(t2);

// 노멀맵 (탄젠트 공간. x = u 방향, y = v 방향, z = 표면 바깥). 색 0 ~ 1을 -1 ~ 1로 바꿔서 쓴다
Texture2D<float4> normalMapTexture : register(t3);
SamplerState textureSampler : register(s1);

// M12 IBL: IblPass가 처음 한 번 계산한 텍스처 세 장 (값은 선형)
TextureCube irradianceMap : register(t4);   // 노멀 방향에서 들어오는 확산 간접광
TextureCube prefilteredMap : register(t5);  // 반사 방향의 하늘. 밉이 클수록 거친 면용으로 흐리다
Texture2D<float2> brdfLut : register(t6);   // (N·V, roughness) → 반사 세기 (scale, bias)
SamplerState clampSampler : register(s2);   // 선형 + CLAMP (LUT 가장자리에서 반대쪽을 읽지 않게)

// M14 알베도(색) 텍스처. 값은 sRGB. 알베도가 없는 오브젝트는 흰색 1 x 1이 묶여 있다 (흰색 x 색 = 색)
Texture2D<float4> albedoMapTexture : register(t7);

struct VSInput
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD;
    float3 tangent : TANGENT;
};

struct PSInput
{
    float4 position : SV_POSITION;
    float3 normal : NORMAL;
    float4 color : COLOR;    // 일반 그리기는 상수 버퍼의 색, 인스턴싱은 인스턴스의 색
    float3 worldPosition : TEXCOORD0; // 그림자 비교, 카메라 방향 계산용
    float3 material : TEXCOORD1;      // x = metallic, y = roughness, z = 1이면 노멀맵 있음
    float2 uv : TEXCOORD2;
    float3 tangent : TANGENT;         // 월드 공간 (노멀맵용)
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
    output.material = material.xyz;
    output.uv = input.uv;
    // tangent는 표면을 따라가는 방향이라 노멀과 달리 world 행렬로 바꾼다
    output.tangent = mul(float4(input.tangent, 0.0f), world).xyz;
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
    output.material = instance.material.xyz;
    output.uv = input.uv;
    output.tangent = mul(float4(input.tangent, 0.0f), instance.world).xyz;
    return output;
}

// 이 월드 위치가 빛을 받는 비율 (0 = 완전히 그림자, 1 = 빛)
// geometryNormal: 노멀맵을 적용하기 전의 면 노멀 (노멀맵의 울퉁불퉁함으로 위치를 밀면 그림자가 흔들린다)
// 픽셀의 카메라 깊이로 구간을 고른다. 가까운 구간부터 확인해서 처음 들어가는 구간. 마지막 구간보다 멀면 -1 (그림자 없음)
int SelectCascade(float viewDepth)
{
    int cascade = -1;
    if (viewDepth < cascadeSplits.z && cascadeCount > 2.5f)
    {
        cascade = 2;
    }
    if (viewDepth < cascadeSplits.y && cascadeCount > 1.5f)
    {
        cascade = 1;
    }
    if (viewDepth < cascadeSplits.x)
    {
        cascade = 0;
    }
    return cascade;
}

// 이 월드 위치가 구간의 섀도우맵 범위(빛 행렬의 상자) 안에 있는지
// 구간 경계를 섞을 때, 다음 구간의 섀도우맵이 이 위치를 실제로 덮는지 확인하는 데 쓴다
bool IsInsideCascade(float3 worldPosition, int cascade)
{
    float4 lightClip = mul(float4(worldPosition, 1.0f), lightViewProjections[cascade]);
    float3 lightNdc = lightClip.xyz / lightClip.w;
    bool insideX = abs(lightNdc.x) < 1.0f;
    bool insideY = abs(lightNdc.y) < 1.0f;
    bool insideZ = lightNdc.z > 0.0f && lightNdc.z < 1.0f;
    return insideX && insideY && insideZ;
}

// 구간 끝에서 다음 구간과 섞기 시작하는 비율 (구간 길이의 10%)
static const float kCascadeBlendRatio = 0.1f;

float ComputeShadow(float3 worldPosition, float3 geometryNormal, int cascade)
{
    // 0. normal offset: 비교할 위치를 노멀 쪽으로 조금 띄운다.
    //    빛이 비스듬히 닿는 면은 섀도우맵 텍셀 하나가 덮는 깊이 폭이 커서 고정 bias만으로는 acne가 남는다.
    //    그렇다고 bias를 키우면 그림자가 물체에서 떨어진다(peter-panning). 그래서 비스듬할수록(1 - N·L) 더 민다.
    //    빛을 정면으로 받는 면은 거의 밀지 않아서 물체와 그림자가 닿는 곳은 그대로다
    float NdotL = saturate(dot(geometryNormal, -lightDirection));
    //    구간마다 텍셀 크기가 달라서 미는 거리도 구간 값을 쓴다
    float3 offsetPosition = worldPosition + geometryNormal * (cascadeNormalOffsets[cascade] * (1.0f - NdotL));

    // 1. 월드 → 이 구간의 섀도우맵 공간. 직교 투영이라 w는 1이지만 규칙대로 나눈다
    float4 lightClip = mul(float4(offsetPosition, 1.0f), lightViewProjections[cascade]);
    float3 lightNdc = lightClip.xyz / lightClip.w;

    // 2. NDC(-1 ~ 1, y 위쪽) → 텍스처 좌표(0 ~ 1, v 아래쪽)
    float2 shadowUv = float2(lightNdc.x * 0.5f + 0.5f, 0.5f - lightNdc.y * 0.5f);

    // 3. 내 깊이에서 bias를 빼고 비교한다. bias가 없으면 면이 자기 자신의 그림자에 가려 줄무늬가 생긴다 (acne)
    float compareDepth = lightNdc.z - shadowBias;

    // [주의] 중간에 return하면 FXC가 "초기화 안 된 변수" 경고(X4000)를 내서 결과를 변수 하나에 모은다
    float lit = 0.0f;
    if (softShadows < 0.5f)
    {
        lit = shadowMap.SampleCmpLevelZero(shadowSampler, float3(shadowUv, cascade), compareDepth);
    }
    else
    {
        // 4. PCF 3x3: 주변 9개 텍셀을 각각 비교해서 평균. 경계가 부드러워진다
        for (int y = -1; y <= 1; ++y)
        {
            for (int x = -1; x <= 1; ++x)
            {
                float2 offset = float2(x, y) * shadowTexelSize;
                lit += shadowMap.SampleCmpLevelZero(shadowSampler, float3(shadowUv + offset, cascade), compareDepth);
            }
        }
        lit = lit / 9.0f;
    }
    return lit;
}

// ---- PBR (Cook-Torrance) ----
// 반사광 = D * G * F / (4 * N·L * N·V)
//   D: 미세면 중 하이라이트 방향(H)을 보는 비율 (GGX). roughness가 작을수록 좁고 밝은 하이라이트
//   G: 미세면끼리 가려서 빛이 줄어드는 정도 (Smith + Schlick-GGX)
//   F: 보는 각도에 따라 반사가 세지는 정도 (Schlick 근사). 비스듬히 볼수록 더 반사한다

static const float kPi = 3.14159265f;

// 감마 보정: sRGB(화면에 보이는 값, 어두운 쪽에 값을 많이 쓴다) → 선형(빛의 양에 비례하는 값)
// 정확한 sRGB 식은 구간이 둘로 나뉘는데, 여기서는 많이 쓰는 근사인 2.2 제곱을 쓴다
float3 SrgbToLinear(float3 color)
{
    return pow(abs(color), 2.2f);
}

float DistributionGGX(float NdotH, float roughness)
{
    float a = roughness * roughness;
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0f) + 1.0f;
    return a2 / (kPi * d * d);
}

float GeometrySchlickGGX(float NdotX, float roughness)
{
    float r = roughness + 1.0f;
    float k = (r * r) / 8.0f;
    return NdotX / (NdotX * (1.0f - k) + k);
}

float3 FresnelSchlick(float cosTheta, float3 F0)
{
    // pow(x, 5)는 x가 음수일 수 있다는 FXC 경고가 나서 곱셈으로 쓴다
    float x = saturate(1.0f - cosTheta);
    float x2 = x * x;
    float x5 = x2 * x2 * x;
    return F0 + (1.0f - F0) * x5;
}

// 직접광(방향광 하나)의 색. shadow는 이미 곱할 준비가 된 0 ~ 1 값
// 빛 하나가 이 픽셀에서 카메라 쪽으로 반사되는 비율 (BRDF x N·L). 빛의 세기는 곱하지 않았다.
// 방향광(ComputeDirectPbr)과 점광원 / 스포트(ComputeLocalLights)가 같이 쓴다 (M17에서 나눔)
float3 ComputePbrReflectance(float3 normal, float3 toCamera, float3 toLight, float3 albedo, float metallic,
                             float roughness)
{
    // 1. 각도들. 0으로 나누지 않게 N·V에 작은 값을 둔다
    float3 halfVector = normalize(toCamera + toLight);
    float NdotL = saturate(dot(normal, toLight));
    float NdotV = max(dot(normal, toCamera), 0.0001f);
    float NdotH = saturate(dot(normal, halfVector));
    float VdotH = saturate(dot(toCamera, halfVector));

    // 2. F0: 정면에서 봤을 때 반사율. 비금속은 대부분 4% 정도, 금속은 자기 색으로 반사한다
    float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), albedo, metallic);

    // 3. 반사광 (specular)
    float D = DistributionGGX(NdotH, roughness);
    float G = GeometrySchlickGGX(NdotV, roughness) * GeometrySchlickGGX(NdotL, roughness);
    float3 F = FresnelSchlick(VdotH, F0);
    float3 specular = (D * G * F) / (4.0f * NdotV * NdotL + 0.0001f);

    // 4. 확산광 (diffuse): 반사되지 않은 나머지(1 - F)만 들어간다. 금속은 확산광이 없다
    float3 kd = (1.0f - F) * (1.0f - metallic);
    float3 diffuse = kd * albedo / kPi;

    return (diffuse + specular) * NdotL;
}

float3 ComputeDirectPbr(float3 normal, float3 toCamera, float3 toLight, float3 albedo, float metallic,
                        float roughness, float shadow)
{
    // 빛의 세기: π * (1 - ambient)로 두면 비금속의 확산광이 예전 Lambert와 같은 밝기가 된다 (비교하기 쉽게)
    float lightRadiance = kPi * (1.0f - ambient) * sunIntensity;
    return ComputePbrReflectance(normal, toCamera, toLight, albedo, metallic, roughness) * lightRadiance * shadow;
}

// 거리에 따른 빛 감쇠: 역제곱(1 / d²)에 "범위 끝에서 0이 되는" 창을 곱한다 (언리얼 엔진 4가 쓰는 식)
//   - 1 / (d² + 1): 가까우면 세고 멀면 약하다. +1은 d가 0일 때 무한대가 되지 않게
//   - (1 - (d / range)⁴)²: range에서 정확히 0. 범위 밖 픽셀은 계산하지 않아도 된다
float ComputeDistanceAttenuation(float distance, float range)
{
    float ratio = distance / range;
    float window = saturate(1.0f - ratio * ratio * ratio * ratio);
    return (window * window) / (distance * distance + 1.0f);
}

// 점광원 / 스포트 하나의 직접광 (M17, M19에서 빛 하나 계산을 따로 뺐다). 그림자는 없다
float3 ComputeOneLight(PointLightData light, float3 worldPosition, float3 normal, float3 toCamera, float3 albedo,
                       float metallic, float roughness)
{
    float3 result = float3(0.0f, 0.0f, 0.0f);

    // 1. 빛까지의 거리. 범위 밖이면 0 그대로
    float3 toLightVector = light.position - worldPosition;
    float distance = length(toLightVector);
    if (distance < light.range)
    {
        float3 toLight = toLightVector / max(distance, 0.0001f);
        float attenuation = ComputeDistanceAttenuation(distance, light.range);

        // 2. 스포트: 원뿔 중심에서 벗어난 각도로 줄인다 (안쪽 각도까지 1, 바깥 각도에서 0)
        if (light.type > 0.5f)
        {
            float cosAngle = dot(-toLight, light.direction);
            float cone = saturate((cosAngle - light.spotCosOuter) /
                                  max(light.spotCosInner - light.spotCosOuter, 0.0001f));
            attenuation = attenuation * cone * cone;
        }

        // 3. 빛 색과 세기. 색 선택기의 색이라 감마 보정을 켜면 선형으로
        float3 lightColor = light.color;
        if (gammaCorrection > 0.5f)
        {
            lightColor = SrgbToLinear(lightColor);
        }
        float3 radiance = lightColor * light.intensity * attenuation;

        // 4. 반사: PBR이면 방향광과 같은 BRDF, 아니면 Lambert. π를 곱해 세기 1이 방향광 1과 비슷하게
        if (pbrEnabled > 0.5f)
        {
            result = ComputePbrReflectance(normal, toCamera, toLight, albedo, metallic, roughness) * radiance * kPi;
        }
        else
        {
            result = albedo * saturate(dot(normal, toLight)) * radiance;
        }
    }
    return result;
}

// 이 픽셀이 속한 타일의 빛 목록이 시작하는 칸 (포워드+)
uint GetTileBaseIndex(float2 pixelPosition)
{
    uint tileX = (uint)pixelPosition.x / kTileSize;
    uint tileY = (uint)pixelPosition.y / kTileSize;
    uint tileCountX = (uint)forwardPlus.y;
    return (tileY * tileCountX + tileX) * kTileStride;
}

// 점광원 / 스포트 전부의 직접광
//   포워드 / 디퍼드: 빛 목록 전체를 돈다
//   포워드+: 이 픽셀 타일의 빛 목록만 돈다 (컴퓨트 셰이더가 미리 골라 둔 것)
float3 ComputeLocalLights(float3 worldPosition, float3 normal, float3 toCamera, float3 albedo, float metallic,
                          float roughness, float2 pixelPosition)
{
    float3 result = float3(0.0f, 0.0f, 0.0f);
    if (forwardPlus.x > 0.5f)
    {
        uint baseIndex = GetTileBaseIndex(pixelPosition);
        uint tileCount = tileLights[baseIndex];
        for (uint t = 0; t < tileCount; ++t)
        {
            uint lightIndex = tileLights[baseIndex + 1 + t];
            result += ComputeOneLight(pointLights[lightIndex], worldPosition, normal, toCamera, albedo, metallic,
                                      roughness);
        }
    }
    else
    {
        int count = (int)lightCount;
        for (int i = 0; i < count; ++i)
        {
            result += ComputeOneLight(pointLights[i], worldPosition, normal, toCamera, albedo, metallic, roughness);
        }
    }
    return result;
}

// 포워드+ 디버그: 타일 빛 수를 색으로 (0 = 파랑 → 8 = 초록 → 16 이상 = 빨강)
float3 GetTileHeatColor(float2 pixelPosition)
{
    uint count = tileLights[GetTileBaseIndex(pixelPosition)];
    float amount = saturate((float)count / 16.0f);
    float3 color = lerp(float3(0.0f, 0.2f, 1.0f), float3(0.0f, 1.0f, 0.2f), saturate(amount * 2.0f));
    if (amount > 0.5f)
    {
        color = lerp(float3(0.0f, 1.0f, 0.2f), float3(1.0f, 0.1f, 0.0f), (amount - 0.5f) * 2.0f);
    }
    // 타일 경계에 얇은 선을 그어서 타일이 보이게 한다
    uint2 inTile = uint2(pixelPosition) % kTileSize;
    if (inTile.x == 0 || inTile.y == 0)
    {
        color = color * 0.5f;
    }
    return color;
}

// Fresnel인데 거칠수록 비스듬한 곳의 반사가 덜 세지게 한 버전 (간접광용. 빛 방향이 하나가 아니라서 H 대신 N·V를 쓴다)
float3 FresnelSchlickRoughness(float cosTheta, float3 F0, float roughness)
{
    float3 maxReflectance = max(float3(1.0f - roughness, 1.0f - roughness, 1.0f - roughness), F0);
    float x = 1.0f - cosTheta;
    float x5 = x * x * x * x * x;
    return F0 + (maxReflectance - F0) * x5;
}

// IBL 텍스처 값(선형)을 지금 계산 공간에 맞춘다. 감마 보정을 끈 비교 모드는 sRGB 값으로 계산해서 되돌린다
float3 IblToShadingSpace(float3 color)
{
    float3 result = color;
    if (gammaCorrection < 0.5f)
    {
        result = pow(abs(color), 1.0f / 2.2f);
    }
    return result;
}

// PBR 간접광: 확산(irradiance) + 반사(prefiltered x LUT)
float3 ComputeIndirectPbr(float3 normal, float3 toCamera, float3 albedo, float metallic, float roughness)
{
    float NdotV = max(dot(normal, toCamera), 0.0001f);
    float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), albedo, metallic);
    float3 F = FresnelSchlickRoughness(NdotV, F0, roughness);

    // 1. 확산: 노멀 방향의 irradiance. 반사되지 않은 나머지만, 금속은 없다
    float3 kd = (1.0f - F) * (1.0f - metallic);
    float3 irradiance = IblToShadingSpace(irradianceMap.SampleLevel(clampSampler, normal, 0.0f).rgb);
    float3 diffuse = kd * irradiance * albedo;

    // 2. 반사: 반사 방향의 하늘을 roughness에 맞는 밉에서 읽고, LUT의 scale / bias로 세기를 맞춘다
    float3 reflection = reflect(-toCamera, normal);
    float3 prefiltered = prefilteredMap.SampleLevel(clampSampler, reflection, roughness * prefilteredMaxMip).rgb;
    prefiltered = IblToShadingSpace(prefiltered);
    float2 scaleBias = brdfLut.SampleLevel(clampSampler, float2(NdotV, roughness), 0.0f);
    float3 specular = prefiltered * (F * scaleBias.x + scaleBias.y);

    return diffuse + specular;
}

// 노멀맵으로 노멀을 바꾼다. TBN = (tangent, bitangent, normal)로 탄젠트 공간 → 월드 공간
float3 ApplyNormalMap(float3 normal, float3 tangent, float2 uv)
{
    // 1. 보간하면서 tangent가 normal과 수직에서 조금 벗어나서, normal 성분을 빼고 다시 정규화한다 (그람-슈미트)
    float3 N = normal;
    float3 T = normalize(tangent - dot(tangent, N) * N);
    // 2. bitangent는 v가 커지는 쪽. 정점 데이터를 cross(normal, tangent)가 그쪽이 되도록 만들었다 (SceneTests에서 확인)
    float3 B = cross(N, T);

    // 3. 텍스처 값 → 탄젠트 공간 노멀 → 월드 공간
    float3 sampled = normalMapTexture.Sample(textureSampler, uv).xyz * 2.0f - 1.0f;
    return normalize(sampled.x * T + sampled.y * B + sampled.z * N);
}

// 시차 매핑 (Parallax Occlusion Mapping, M14)
// 노멀맵 알파의 높이(1 = 표면, 0 = 가장 깊은 곳)를 "실제로 파인 홈"으로 보고, 보는 방향으로 들어가는 시선이
// 홈의 바닥과 처음 만나는 곳의 UV를 찾는다. 그 UV로 색과 노멀을 읽으면 비스듬히 볼 때 앞쪽 턱이 뒤쪽을 가린다.
//   1. 시선을 탄젠트 공간으로 바꾼다 (x = u 방향, y = v 방향, z = 표면 바깥)
//   2. 깊이 0 ~ 1을 층 여러 개로 나누고, 한 층 내려갈 때마다 시선 방향으로 UV를 조금씩 민다
//   3. "지금 층의 깊이 >= 높이맵의 깊이"가 되면 홈 바닥에 닿은 것이다
//   4. 마지막 두 층 사이를 직선으로 보간해서 계단처럼 보이지 않게 한다
// [주의] 실루엣(물체 가장자리 모양)은 바뀌지 않는다. 그림자와 SSAO도 평평한 면 기준이다
float2 ApplyParallax(float3 normal, float3 tangent, float3 toCamera, float2 uv)
{
    // 1. 탄젠트 공간의 시선 (ApplyNormalMap과 같은 T, B, N)
    float3 N = normal;
    float3 T = normalize(tangent - dot(tangent, N) * N);
    float3 B = cross(N, T);
    float3 viewTangent = float3(dot(toCamera, T), dot(toCamera, B), dot(toCamera, N));
    viewTangent = normalize(viewTangent);

    // 2. 비스듬히 볼수록 UV가 많이 밀려서 층을 많이 쓴다 (8 ~ 32층)
    float layerCount = lerp(32.0f, 8.0f, saturate(viewTangent.z));
    float layerDepth = 1.0f / layerCount;
    // 깊이 1(가장 깊은 곳)까지 내려갔을 때 밀리는 UV. z가 0에 가까우면 끝없이 커져서 0.1로 막는다
    float2 maxShift = viewTangent.xy / max(viewTangent.z, 0.1f) * parallaxScale;
    float2 uvStep = maxShift / layerCount;

    // 반복문 안에서 Sample을 쓰면 밉 레벨을 구하는 미분이 불안정해서, 원래 UV의 미분을 미리 구해 SampleGrad로 읽는다
    float2 uvDx = ddx(uv);
    float2 uvDy = ddy(uv);

    // 3. 한 층씩 내려간다
    float2 currentUv = uv;
    float currentLayer = 0.0f;
    float currentDepth = 1.0f - normalMapTexture.SampleGrad(textureSampler, currentUv, uvDx, uvDy).a;
    [loop]
    for (int i = 0; i < 32; ++i)
    {
        if (currentLayer >= currentDepth || (float)i >= layerCount)
        {
            break;
        }
        currentUv = currentUv - uvStep;
        currentLayer = currentLayer + layerDepth;
        currentDepth = 1.0f - normalMapTexture.SampleGrad(textureSampler, currentUv, uvDx, uvDy).a;
    }

    // 4. 바로 앞 층(아직 홈 위)과 지금 층(홈 아래) 사이에서 높이맵과 만나는 곳을 비율로 찾는다
    float2 previousUv = currentUv + uvStep;
    float afterGap = currentDepth - currentLayer;
    float previousDepth = 1.0f - normalMapTexture.SampleGrad(textureSampler, previousUv, uvDx, uvDy).a;
    float beforeGap = previousDepth - (currentLayer - layerDepth);
    float weight = 0.0f;
    if (afterGap - beforeGap != 0.0f)
    {
        weight = afterGap / (afterGap - beforeGap);
    }
    return lerp(currentUv, previousUv, saturate(weight));
}

// 표면 정보: 조명 계산에 필요한 값만 모은 것 (M18에서 ShadeSurface를 둘로 나눴다)
//   포워드: GetSurface → LightSurface를 한 픽셀 셰이더 안에서 바로 이어서 한다
//   디퍼드: GetSurface 결과를 G-Buffer에 저장했다가, 조명 패스가 읽어서 LightSurface를 한다
struct SurfaceData
{
    float3 worldPosition;
    float3 normal;          // 노멀맵까지 적용한 노멀 (정규화됨)
    float3 geometryNormal;  // 노멀맵 적용 전 노멀 (그림자 normal offset에 쓴다)
    float3 albedo;          // 계산 공간의 색 (감마 보정을 켜면 선형)
    float metallic;
    float roughness;
    float2 pixelPosition;   // SV_POSITION.xy (SSAO 결과를 읽을 픽셀)
};

// 머티리얼, 텍스처, 노멀맵, 시차 매핑으로 표면 정보를 만든다 (빛은 아직 계산하지 않는다)
// isFrontFace: 이 픽셀이 삼각형 앞면에서 왔는지. 반투명 물체의 안쪽 면(뒷면)을 그릴 때만 false다
SurfaceData GetSurface(PSInput input, bool isFrontFace)
{
    // 안쪽 면은 법선이 카메라 반대쪽(바깥)을 봐서 빛 계산이 뒤집힌다. 법선과 탄젠트를 같이 뒤집어서 안쪽을 보게 한다
    // (둘 다 뒤집으면 노멀맵의 bitangent = cross(N, T) 방향은 그대로다)
    if (!isFrontFace)
    {
        input.normal = -input.normal;
        input.tangent = -input.tangent;
    }
    float3 normal = normalize(input.normal);
    float3 toCamera = normalize(cameraPosition - input.worldPosition);

    SurfaceData surface;
    surface.worldPosition = input.worldPosition;
    surface.geometryNormal = normal;
    surface.metallic = input.material.x;
    surface.roughness = input.material.y;
    surface.pixelPosition = input.position.xy;

    // 1. 시차 매핑: 색과 노멀을 읽을 UV를 시선 방향으로 민다 (노멀맵이 있는 오브젝트만. 알파에 높이가 있다)
    float2 uv = input.uv;
    if (parallaxEnabled > 0.5f && input.material.z > 0.5f)
    {
        uv = ApplyParallax(normal, input.tangent, toCamera, input.uv);
    }

    // 2. 노멀맵
    if (normalMapping > 0.5f && input.material.z > 0.5f)
    {
        normal = ApplyNormalMap(normal, input.tangent, uv);
    }
    surface.normal = normal;

    // 3. 색. 색 선택기에서 고른 색과 알베도 텍스처는 "화면에 보이는 색"(sRGB)이라서, 빛 계산 전에 선형 값으로 바꾼다
    //    둘을 먼저 곱하고 바꿔도 결과가 같다 (pow(a * b) = pow(a) * pow(b))
    float3 albedo = input.color.rgb * albedoMapTexture.Sample(textureSampler, uv).rgb;
    if (gammaCorrection > 0.5f)
    {
        albedo = SrgbToLinear(albedo);
    }
    surface.albedo = albedo;
    return surface;
}

// 표면 하나의 조명 결과 (그림자, SSAO, PBR / Lambert, IBL, 점광원 / 스포트, 디버그 색까지)
// 포워드(PSMain, PSTintedGlass)와 디퍼드(PSDeferredLighting)가 같이 쓴다
float3 LightSurface(SurfaceData surface)
{
    float3 normal = surface.normal;
    float3 albedo = surface.albedo;
    float3 toCamera = normalize(cameraPosition - surface.worldPosition);
    float3 toLight = -lightDirection; // 빛을 "향하는" 방향

    // 1. 그림자: 그림자 안이면 직접광만 줄인다. ambient는 그대로 남아서 완전히 검게 되지 않는다
    //    CSM: 카메라에서 먼 곳일수록 넓게 덮는(덜 선명한) 구간의 섀도우맵을 읽는다
    float viewDepth = mul(float4(surface.worldPosition, 1.0f), view).z;
    int cascade = SelectCascade(viewDepth);
    float shadow = 1.0f;
    if (shadowEnabled > 0.5f && cascade >= 0)
    {
        shadow = ComputeShadow(surface.worldPosition, surface.geometryNormal, cascade);

        // 구간 경계 섞기: 구간 끝 10%에서는 다음 구간 그림자와 섞는다.
        // 구간마다 섀도우맵 선명도가 달라서, 섞지 않으면 경계에서 그림자 선명도가 갑자기 바뀌는 줄이 보인다
        if (cascade < (int)cascadeCount - 1)
        {
            float cascadeStart = 0.0f;
            if (cascade > 0)
            {
                cascadeStart = cascadeSplits[cascade - 1];
            }
            float cascadeEnd = cascadeSplits[cascade];
            float blendStart = cascadeEnd - (cascadeEnd - cascadeStart) * kCascadeBlendRatio;
            if (viewDepth > blendStart && IsInsideCascade(surface.worldPosition, cascade + 1))
            {
                float nextShadow = ComputeShadow(surface.worldPosition, surface.geometryNormal, cascade + 1);
                float blend = saturate((viewDepth - blendStart) / (cascadeEnd - blendStart));
                shadow = lerp(shadow, nextShadow, blend);
            }
        }

        // 마지막 구간 끝부분에서는 그림자를 서서히 없앤다 (그림자 거리에서 뚝 끊기지 않게)
        float shadowEnd = cascadeSplits[(int)cascadeCount - 1];
        if (viewDepth > cascadeSplits.w)
        {
            float fade = saturate((viewDepth - cascadeSplits.w) / (shadowEnd - cascadeSplits.w));
            shadow = lerp(shadow, 1.0f, fade);
        }
    }

    // 2. SSAO: 주변이 막힌 곳일수록 간접광(ambient 또는 IBL)을 줄인다. 직접광은 그대로
    //    SV_POSITION.xy는 픽셀 중심 좌표라서 MSAA를 켜도 같은 AO 픽셀을 읽는다
    float occlusion = 1.0f;
    if (ssaoEnabled > 0.5f)
    {
        occlusion = aoMap.Load(int3(surface.pixelPosition, 0));
    }
    float ambientLight = ambient * occlusion;

    // 3. 조명. 간접광은 IBL을 켜면 하늘에서 계산한 값, 끄면 예전처럼 "ambient * 색"
    float3 litColor = float3(0.0f, 0.0f, 0.0f);
    if (pbrEnabled > 0.5f)
    {
        float3 direct = ComputeDirectPbr(normal, toCamera, toLight, albedo, surface.metallic, surface.roughness, shadow);
        float3 indirect = albedo * ambientLight;
        if (iblEnabled > 0.5f)
        {
            indirect = ComputeIndirectPbr(normal, toCamera, albedo, surface.metallic, surface.roughness) *
                       iblIntensity * occlusion;
        }
        litColor = direct + indirect;
    }
    else
    {
        // 예전 방식 (Lambert): 빛과 법선이 이루는 각도로만 밝기를 정한다. IBL을 켜면 ambient 대신 irradiance
        float diffuse = saturate(dot(normal, toLight)) * shadow * sunIntensity;
        float3 indirect = float3(ambientLight, ambientLight, ambientLight);
        if (iblEnabled > 0.5f)
        {
            float3 irradiance = IblToShadingSpace(irradianceMap.SampleLevel(clampSampler, normal, 0.0f).rgb);
            indirect = irradiance * iblIntensity * occlusion;
        }
        litColor = albedo * (indirect + (1.0f - ambient) * diffuse);
    }

    // 3-1. 점광원 / 스포트 (M17)
    litColor += ComputeLocalLights(surface.worldPosition, normal, toCamera, albedo, surface.metallic,
                                   surface.roughness, surface.pixelPosition);

    // 3-2. 포워드+ 디버그: 타일마다 계산하는 빛 수를 반쯤 덮어 보여 준다
    if (forwardPlus.z > 0.5f)
    {
        litColor = lerp(litColor, GetTileHeatColor(surface.pixelPosition), 0.5f);
    }

    // 4. 디버그: 구간마다 색을 섞는다 (0 빨강, 1 초록, 2 파랑, 그림자 거리 밖은 그대로)
    if (showCascades > 0.5f && shadowEnabled > 0.5f && cascade >= 0)
    {
        float3 tint = float3(1.0f, 0.25f, 0.25f);
        if (cascade == 1)
        {
            tint = float3(0.25f, 1.0f, 0.25f);
        }
        else if (cascade == 2)
        {
            tint = float3(0.25f, 0.25f, 1.0f);
        }
        litColor = litColor * tint;
    }

    return litColor;
}

// 포워드: 표면 정보를 만들고 바로 조명까지. PSMain과 PSTintedGlass가 같이 쓴다
// outAlbedo: 빛 계산에 쓴 선형 색 (색 유리가 뒤 색을 거를 때 쓴다)
float3 ShadeSurface(PSInput input, bool isFrontFace, out float3 outAlbedo)
{
    SurfaceData surface = GetSurface(input, isFrontFace);
    outAlbedo = surface.albedo;
    return LightSurface(surface);
}

// 불투명, 그리고 보통 반투명(알파 블렌딩): 결과 = 내 색 x 알파 + 뒤 색 x (1 - 알파)
float4 PSMain(PSInput input, bool isFrontFace : SV_IsFrontFace) : SV_TARGET
{
    float3 albedo = float3(0.0f, 0.0f, 0.0f);
    float3 litColor = ShadeSurface(input, isFrontFace, albedo);
    return float4(litColor, input.color.a);
}

// 색 유리 반투명: 듀얼 소스 블렌딩으로 결과 = 뒤 색 x transmittance + color
// (PSO 블렌드: Src = ONE, Dest = SRC1_COLOR. SV_Target1은 렌더 타깃에 써지지 않고 블렌드 계수로만 쓰인다)
struct TintedGlassOutput
{
    float4 color : SV_Target0;         // 더할 값: 유리 표면에서 보이는 빛 x 불투명도
    float4 transmittance : SV_Target1; // 곱할 값: 뒤에서 오는 빛 중 통과하는 비율 (색마다 다르다)
};

TintedGlassOutput PSTintedGlass(PSInput input, bool isFrontFace : SV_IsFrontFace)
{
    float3 albedo = float3(0.0f, 0.0f, 0.0f);
    float3 litColor = ShadeSurface(input, isFrontFace, albedo);
    float opacity = input.color.a;

    // 1. 통과하는 빛: 뒤 색을 유리 색으로 거른다. 빨간 유리는 빨간 빛만 통과시켜서,
    //    빨강 + 초록 유리를 겹치면 거의 아무 빛도 통과하지 못해 어두워진다 (알파 블렌딩은 섞어서 노랗게 된다)
    //    - 거르는 색: 불투명도만큼 흰색(그대로 통과) → 유리 색으로
    //    - 막는 양: 불투명도의 제곱. 0.5면 25%만 막아서 뒤가 잘 보이고, 1에 가까워질수록 빠르게 불투명해진다
    //      (불투명도 1이면 다 막고 표면 빛만 남아서, 불투명으로 그릴 때와 이어진다)
    //    [주의] 얇은 판도 안쪽 면 + 바깥 면으로 두 번 걸러진다. 그래서 한 번에 많이 막으면 판이 너무 진해진다
    float3 filterColor = lerp(float3(1.0f, 1.0f, 1.0f), albedo, opacity);
    float blocked = opacity * opacity;

    TintedGlassOutput output;
    output.transmittance = float4(filterColor * (1.0f - blocked), 1.0f);
    // 2. 더하는 빛: 유리 표면이 반사 / 산란하는 빛. 막은 양만큼 표면 색이 보인다
    output.color = float4(litColor * blocked, 1.0f);
    return output;
}

// 조명 없이 색 그대로. 선택 하이라이트(와이어프레임)에 쓴다
float4 PSUnlit(PSInput input) : SV_TARGET
{
    // 톤 매핑 패스가 마지막에 선형 → sRGB로 바꾸기 때문에, 여기서 선형으로 바꿔 둬야 고른 색 그대로 보인다
    float3 color = input.color.rgb;
    if (gammaCorrection > 0.5f)
    {
        color = SrgbToLinear(color);
    }
    return float4(color, input.color.a);
}

// 노멀 + 깊이 프리패스: 뷰 공간 노멀을 노멀 텍스처에 쓴다 (깊이는 깊이 버퍼에 자동으로 써진다)
// a = 1은 "여기에 물체가 있음" 표시. 지울 때 a = 0이라 SSAO가 빈 곳을 구분할 수 있다
float4 PSNormal(PSInput input) : SV_TARGET
{
    float3 worldNormal = normalize(input.normal);
    float3 viewNormal = normalize(mul(float4(worldNormal, 0.0f), view).xyz);
    return float4(viewNormal, 1.0f);
}

// ---------------- 디퍼드 렌더링 (M18) ----------------
// G-Buffer: GBufferPass가 만드는 텍스처들. 조명 패스만 읽는다
Texture2D gBufferAlbedo : register(t9);          // rgb = 알베도 (sRGB 포맷이라 읽으면 다시 선형), a = metallic
Texture2D gBufferNormal : register(t10);         // xyz = 노멀 (노멀맵 적용), w = roughness
Texture2D gBufferGeometryNormal : register(t11); // xyz = 노멀맵 적용 전 노멀 (그림자용)
Texture2D<float> gBufferDepth : register(t12);   // 깊이 (0 ~ 1. 1이면 아무것도 안 그려진 곳)

// G-Buffer 패스: 빛 계산 없이 표면 정보만 세 장에 나눠 쓴다 (깊이는 깊이 버퍼에 자동으로 써진다)
struct GBufferOutput
{
    float4 albedo : SV_Target0;
    float4 normal : SV_Target1;
    float4 geometryNormal : SV_Target2;
};

GBufferOutput PSGBuffer(PSInput input, bool isFrontFace : SV_IsFrontFace)
{
    SurfaceData surface = GetSurface(input, isFrontFace);

    GBufferOutput output;
    output.albedo = float4(surface.albedo, surface.metallic);
    output.normal = float4(surface.normal, surface.roughness);
    output.geometryNormal = float4(surface.geometryNormal, 1.0f);
    return output;
}

// 화면 전체를 덮는 삼각형 하나 (정점 버퍼 없음)
// 정점 0, 1, 2 → 화면 왼쪽 위, 오른쪽으로 두 배, 아래로 두 배. 화면 밖으로 나간 부분은 잘려서 사각형 하나가 채워진다
struct FullscreenOutput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;   // (0, 0) = 왼쪽 위, (1, 1) = 오른쪽 아래
};

FullscreenOutput VSFullscreen(uint vertexId : SV_VertexID)
{
    float2 uv = float2(0.0f, 0.0f);
    if (vertexId == 1)
    {
        uv = float2(2.0f, 0.0f);
    }
    else if (vertexId == 2)
    {
        uv = float2(0.0f, 2.0f);
    }

    FullscreenOutput output;
    // uv (0 ~ 1) → 클립 공간 (-1 ~ 1). 텍스처는 아래로 갈수록 v가 커지고, 클립 공간은 위로 갈수록 y가 커져서 y를 뒤집는다
    output.position = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
    output.uv = uv;
    return output;
}

// 디퍼드 조명 패스: G-Buffer에서 표면 정보를 다시 모아서 포워드와 같은 LightSurface로 계산한다
struct DeferredLightingOutput
{
    float4 color : SV_Target0;
    float depth : SV_Depth;  // G-Buffer 깊이를 씬 뷰 깊이 버퍼로 옮긴다 (하늘, 반투명, 하이라이트가 이 깊이로 검사한다)
};

DeferredLightingOutput PSDeferredLighting(FullscreenOutput input)
{
    // 1. 이 픽셀의 깊이. 1이면 아무것도 안 그려진 곳이라 건너뛴다 (나중에 하늘이 그려진다)
    int3 pixel = int3(input.position.xy, 0);
    float depth = gBufferDepth.Load(pixel);
    if (depth >= 1.0f)
    {
        discard;
    }

    // 2. 깊이 → 월드 위치: 화면 좌표(-1 ~ 1)와 깊이로 클립 공간 점을 만들고 (view * projection)의 역행렬을 곱한다
    //    원근 투영이라 곱한 뒤 w로 나눠야 한다
    float2 ndc = float2(input.uv.x * 2.0f - 1.0f, 1.0f - input.uv.y * 2.0f);
    float4 world = mul(float4(ndc, depth, 1.0f), inverseViewProjection);

    // 3. 나머지 표면 정보는 G-Buffer에서 그대로 읽는다
    float4 albedoMetallic = gBufferAlbedo.Load(pixel);
    float4 normalRoughness = gBufferNormal.Load(pixel);
    SurfaceData surface;
    surface.worldPosition = world.xyz / world.w;
    surface.normal = normalize(normalRoughness.xyz);
    surface.geometryNormal = normalize(gBufferGeometryNormal.Load(pixel).xyz);
    surface.albedo = albedoMetallic.rgb;
    surface.metallic = albedoMetallic.a;
    surface.roughness = normalRoughness.w;
    surface.pixelPosition = input.position.xy;

    DeferredLightingOutput output;
    output.color = float4(LightSurface(surface), 1.0f);
    output.depth = depth;
    return output;
}
