// IBL 미리 계산 (컴퓨트 셰이더). 하늘 큐브맵에서 간접광 텍스처 세 장을 만든다. 처음 한 번만 실행한다
//   CSBrdfLut    : (N·V, roughness) → 반사 세기 배율 (scale, bias). 하늘과 상관없이 식만으로 계산한다
//   CSIrradiance : 노멀 방향 반구에서 들어오는 빛의 평균 → 확산 간접광
//   CSPrefilter  : roughness별로 흐리게 만든 반사 환경 → 반사 간접광 (밉 하나 = roughness 하나)
// 스레드 하나가 결과 픽셀 하나를 맡는다. 그룹 = 8 x 8 픽셀, SV_DispatchThreadID.z = 큐브맵 면 번호
// [주의] 하늘 큐브맵은 "보이는 색"(sRGB)이라서 읽자마자 2.2 제곱으로 선형 값으로 바꾼다. 결과는 항상 선형이다

cbuffer IblConstants : register(b0)
{
    float outputSize;    // 이번에 쓰는 결과(밉) 한 변의 픽셀 수
    float roughness;     // CSPrefilter: 이 밉의 roughness
    float skyFaceSize;   // 하늘 큐브맵 한 면의 픽셀 수 (밉 0)
    float iblPadding;
};

TextureCube skyCubemap : register(t0);
SamplerState linearSampler : register(s0);
// 큐브맵(배열 6)과 BRDF LUT(배열 1) 둘 다 이 선언 하나로 쓴다. LUT는 x, y 두 값만 저장된다
RWTexture2DArray<float4> outputTexture : register(u0);

static const float PI = 3.14159265f;

// 큐브맵 면 번호와 픽셀 위치 → 방향. SkyboxPass.cpp의 GetCubemapDirection과 같은 규칙 (D3D 큐브맵 면 순서)
float3 GetCubemapDirection(uint face, float2 pixel, float size)
{
    // 픽셀 중심을 -1 ~ 1로 (u 오른쪽, v 아래로 커진다)
    float u = (pixel.x + 0.5f) / size * 2.0f - 1.0f;
    float v = (pixel.y + 0.5f) / size * 2.0f - 1.0f;
    float3 direction;
    if (face == 0)
    {
        direction = float3(1.0f, -v, -u);
    }
    else if (face == 1)
    {
        direction = float3(-1.0f, -v, u);
    }
    else if (face == 2)
    {
        direction = float3(u, 1.0f, v);
    }
    else if (face == 3)
    {
        direction = float3(u, -1.0f, -v);
    }
    else if (face == 4)
    {
        direction = float3(u, -v, 1.0f);
    }
    else
    {
        direction = float3(-u, -v, -1.0f);
    }
    return normalize(direction);
}

float3 SampleSkyLinear(float3 direction, float mip)
{
    float3 color = skyCubemap.SampleLevel(linearSampler, direction, mip).rgb;
    return pow(abs(color), 2.2f);
}

// 노멀 N을 z축으로 하는 좌표계 (반구 위 방향을 월드 방향으로 바꿀 때)
void MakeTangentFrame(float3 normal, out float3 tangent, out float3 bitangent)
{
    float3 up = abs(normal.y) < 0.999f ? float3(0.0f, 1.0f, 0.0f) : float3(0.0f, 0.0f, 1.0f);
    tangent = normalize(cross(up, normal));
    bitangent = cross(normal, tangent);
}

// ---- 반사(GGX) 샘플링에 쓰는 함수 ----

// Hammersley 점열: 0 ~ 1 정사각형에 고르게 퍼진 점 i번째 (무작위보다 적은 개수로 고르게 덮는다)
float2 Hammersley(uint i, uint count)
{
    // 비트를 거꾸로 뒤집은 값 = 0.xxxx (2진수)
    uint bits = i;
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    float radicalInverse = float(bits) * 2.3283064365386963e-10f; // / 2^32
    return float2(float(i) / float(count), radicalInverse);
}

// GGX 분포를 따라 하프 벡터 H를 고른다 (반사가 많이 일어나는 방향일수록 자주 뽑힌다 = 중요도 샘플링)
float3 ImportanceSampleGgx(float2 xi, float3 normal, float sampleRoughness)
{
    float a = sampleRoughness * sampleRoughness;
    float phi = 2.0f * PI * xi.x;
    float cosTheta = sqrt((1.0f - xi.y) / (1.0f + (a * a - 1.0f) * xi.y));
    float sinTheta = sqrt(1.0f - cosTheta * cosTheta);
    float3 halfLocal = float3(cos(phi) * sinTheta, sin(phi) * sinTheta, cosTheta);

    float3 tangent;
    float3 bitangent;
    MakeTangentFrame(normal, tangent, bitangent);
    return normalize(tangent * halfLocal.x + bitangent * halfLocal.y + normal * halfLocal.z);
}

float DistributionGgx(float nDotH, float sampleRoughness)
{
    float a = sampleRoughness * sampleRoughness;
    float a2 = a * a;
    float denominator = nDotH * nDotH * (a2 - 1.0f) + 1.0f;
    return a2 / (PI * denominator * denominator);
}

// IBL용 Smith G. 직접광(Mesh.hlsl)과 k만 다르다: k = roughness^2 / 2
float GeometrySmithIbl(float nDotV, float nDotL, float sampleRoughness)
{
    float k = (sampleRoughness * sampleRoughness) / 2.0f;
    float gv = nDotV / (nDotV * (1.0f - k) + k);
    float gl = nDotL / (nDotL * (1.0f - k) + k);
    return gv * gl;
}

// ---- 1. BRDF LUT ----
// 반사 간접광 = prefiltered 색 * (F0 * scale + bias). 이 scale, bias를 (N·V, roughness)마다 미리 적분해 둔다
[numthreads(8, 8, 1)]
void CSBrdfLut(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= (uint)outputSize || id.y >= (uint)outputSize)
    {
        return;
    }
    float nDotV = (id.x + 0.5f) / outputSize;
    float sampleRoughness = (id.y + 0.5f) / outputSize;

    // 노멀을 z축으로 두고, 보는 방향 V를 N·V가 맞게 놓는다
    float3 normal = float3(0.0f, 0.0f, 1.0f);
    float3 view = float3(sqrt(1.0f - nDotV * nDotV), 0.0f, nDotV);

    float scale = 0.0f;
    float bias = 0.0f;
    const uint sampleCount = 1024u;
    for (uint i = 0u; i < sampleCount; ++i)
    {
        float3 halfVector = ImportanceSampleGgx(Hammersley(i, sampleCount), normal, sampleRoughness);
        float3 lightDirection = normalize(2.0f * dot(view, halfVector) * halfVector - view);
        float nDotL = saturate(lightDirection.z);
        float nDotH = saturate(halfVector.z);
        float vDotH = saturate(dot(view, halfVector));
        if (nDotL > 0.0f)
        {
            float g = GeometrySmithIbl(nDotV, nDotL, sampleRoughness);
            float gVisible = (g * vDotH) / (nDotH * nDotV);
            float fresnel = pow(1.0f - vDotH, 5.0f);
            scale += (1.0f - fresnel) * gVisible;
            bias += fresnel * gVisible;
        }
    }
    outputTexture[uint3(id.xy, 0)] = float4(scale / sampleCount, bias / sampleCount, 0.0f, 1.0f);
}

// ---- 2. Irradiance ----
// 노멀 방향 반구를 각도로 고르게 나눠 하늘을 읽고 cos(입사각)으로 가중 평균한다
[numthreads(8, 8, 1)]
void CSIrradiance(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= (uint)outputSize || id.y >= (uint)outputSize)
    {
        return;
    }
    float3 normal = GetCubemapDirection(id.z, float2(id.xy), outputSize);
    float3 tangent;
    float3 bitangent;
    MakeTangentFrame(normal, tangent, bitangent);

    // 샘플 간격(약 1.4도)보다 하늘 텍셀이 작으면 무늬가 튀어서, 한 면이 32픽셀 정도 되는 밉을 읽는다
    float skyMip = max(0.0f, log2(skyFaceSize / 32.0f));

    float3 sum = float3(0.0f, 0.0f, 0.0f);
    float sampleCount = 0.0f;
    const float sampleStep = 0.025f;
    for (float phi = 0.0f; phi < 2.0f * PI; phi += sampleStep)
    {
        for (float theta = 0.0f; theta < 0.5f * PI; theta += sampleStep)
        {
            float3 local = float3(sin(theta) * cos(phi), sin(theta) * sin(phi), cos(theta));
            float3 direction = tangent * local.x + bitangent * local.y + normal * local.z;
            // cos(theta): 비스듬히 들어오는 빛은 약하다, sin(theta): 위쪽은 각도 칸이 좁아서 덜 센다
            sum += SampleSkyLinear(direction, skyMip) * cos(theta) * sin(theta);
            sampleCount += 1.0f;
        }
    }
    float3 irradiance = PI * sum / sampleCount;
    outputTexture[id] = float4(irradiance, 1.0f);
}

// ---- 3. Prefiltered ----
// N = V = R로 두고 GGX로 뽑은 방향들의 하늘을 평균한다. roughness가 클수록 넓게 퍼져서 흐려진다
[numthreads(8, 8, 1)]
void CSPrefilter(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= (uint)outputSize || id.y >= (uint)outputSize)
    {
        return;
    }
    float3 normal = GetCubemapDirection(id.z, float2(id.xy), outputSize);
    float3 view = normal;

    // 매끈한 밉(roughness 0)은 하늘을 그대로 옮긴다
    if (roughness <= 0.0f)
    {
        outputTexture[id] = float4(SampleSkyLinear(normal, 0.0f), 1.0f);
        return;
    }

    // 하늘 텍셀 하나가 덮는 입체각 (샘플 하나가 덮는 입체각과 비교해서 읽을 밉을 고른다)
    float texelSolidAngle = 4.0f * PI / (6.0f * skyFaceSize * skyFaceSize);

    float3 sum = float3(0.0f, 0.0f, 0.0f);
    float weight = 0.0f;
    const uint sampleCount = 512u;
    for (uint i = 0u; i < sampleCount; ++i)
    {
        float3 halfVector = ImportanceSampleGgx(Hammersley(i, sampleCount), normal, roughness);
        float3 lightDirection = normalize(2.0f * dot(view, halfVector) * halfVector - view);
        float nDotL = saturate(dot(normal, lightDirection));
        if (nDotL > 0.0f)
        {
            // 이 샘플이 대표하는 입체각이 클수록 흐린(작은) 밉을 읽는다. 적은 샘플로 생기는 점박이 노이즈를 줄인다
            float nDotH = saturate(dot(normal, halfVector));
            float hDotV = saturate(dot(halfVector, view));
            float pdf = DistributionGgx(nDotH, roughness) * nDotH / (4.0f * hDotV) + 0.0001f;
            float sampleSolidAngle = 1.0f / (float(sampleCount) * pdf + 0.0001f);
            float mip = max(0.0f, 0.5f * log2(sampleSolidAngle / texelSolidAngle) + 1.0f);

            sum += SampleSkyLinear(lightDirection, mip) * nDotL;
            weight += nDotL;
        }
    }
    outputTexture[id] = float4(sum / weight, 1.0f);
}
