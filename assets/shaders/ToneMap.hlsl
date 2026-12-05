// 톤 매핑: 씬 뷰의 HDR 컬러를 읽어서 표시용 텍스처(0 ~ 1)에 쓴다. 프레임의 마지막 패스
//   1. 노출: 색에 2^EV를 곱한다
//   2. 톤 매핑: 0 ~ 무한대 밝기를 0 ~ 1로 부드럽게 줄인다 (ACES 근사 곡선)
//      톤 매핑을 끄면 1에서 그냥 자른다. 그러면 1보다 밝은 곳은 전부 같은 흰색이 된다
//   3. 감마: 선형 값 → sRGB(모니터가 기대하는 값). 셰이더들이 색을 선형으로 바꿔 계산했기 때문에 되돌린다
// [주의] HDR 텍스처와 표시용 텍스처는 크기가 같아서 픽셀 좌표로 바로 읽는다

cbuffer ToneMapConstants : register(b0)
{
    float exposureScale; // 2^EV (CPU에서 계산)
    float toneMapping;   // 1이면 ACES, 0이면 자르기
    float passthrough;   // 1이면 디버그 화면: 아무것도 하지 않고 그대로 쓴다
    float gammaCorrection; // 1이면 마지막에 선형 → sRGB
};

Texture2D<float4> hdrTexture : register(t0);

struct VSOutput
{
    float4 position : SV_POSITION;
};

// 화면 전체를 덮는 큰 삼각형 하나 (DebugView.hlsl과 같은 방법)
VSOutput VSFullscreen(uint vertexId : SV_VertexID)
{
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);

    VSOutput output;
    output.position = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
    return output;
}

// ACES 영화용 톤 커브를 식 하나로 근사한 것 (Krzysztof Narkowicz, 2016)
//   어두운 곳은 거의 그대로, 밝은 곳은 점점 눌러서 아무리 밝아도 1을 넘지 않는다
//   예: 0.18 → 약 0.27,  1 → 약 0.80,  4 → 약 0.97
float3 ToneMapAces(float3 color)
{
    float a = 2.51f;
    float b = 0.03f;
    float c = 2.43f;
    float d = 0.59f;
    float e = 0.14f;
    float3 numerator = color * (a * color + b);
    float3 denominator = color * (c * color + d) + e;
    return saturate(numerator / denominator);
}

float4 PSToneMap(VSOutput input) : SV_TARGET
{
    float3 color = hdrTexture.Load(int3(input.position.xy, 0)).rgb;

    // 디버그 화면: 값 그대로
    if (passthrough > 0.5f)
    {
        return float4(saturate(color), 1.0f);
    }

    // 1. 노출
    color = color * exposureScale;

    // 2. 톤 매핑 (또는 자르기)
    if (toneMapping > 0.5f)
    {
        color = ToneMapAces(color);
    }
    else
    {
        color = saturate(color);
    }

    // 3. 감마: 2.2 제곱의 역 (Mesh.hlsl의 SrgbToLinear와 짝)
    if (gammaCorrection > 0.5f)
    {
        color = pow(color, 1.0f / 2.2f);
    }

    return float4(color, 1.0f);
}
