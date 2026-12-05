// FXAA (Fast Approximate Anti-Aliasing): 톤 매핑이 끝난 화면(0 ~ 1)만 보고 계단을 부드럽게 한다
//   1. 픽셀과 상하좌우의 밝기(luma) 차이가 작으면 가장자리가 아니라서 그대로 둔다
//   2. 가장자리가 가로인지 세로인지 정하고, 가장자리 반대편 픽셀이 위/아래(왼쪽/오른쪽) 중 어느 쪽인지 정한다
//   3. 가장자리를 따라 양쪽으로 걸어가서 가장자리가 끝나는 곳을 찾는다 (가장자리 길이)
//   4. 이 픽셀이 가장자리 끝에 가까울수록 반대편 픽셀 쪽으로 많이 밀어서 읽는다 (선형 보간이 두 픽셀을 섞어 준다)
//   5. 픽셀 하나짜리 점(하이라이트 같은 것)은 주변 평균과 조금 섞는다 (서브픽셀)
// NVIDIA FXAA 3.11의 "Quality" 방식에서 핵심 단계만 남기고 읽기 쉽게 풀어 쓴 것이다

cbuffer FxaaConstants : register(b0)
{
    float2 texelSize; // 1 / 너비, 1 / 높이
};

Texture2D<float4> inputTexture : register(t0);
SamplerState linearSampler : register(s0);

// 밝기 차이가 이 값보다 작으면 가장자리가 아니다 (어두운 곳의 작은 노이즈를 무시)
static const float kEdgeThresholdMin = 0.0312f;
// 주변 최대 밝기의 이 비율보다 차이가 작아도 가장자리가 아니다 (밝은 곳은 기준을 크게)
static const float kEdgeThresholdMax = 0.125f;
// 서브픽셀 섞는 세기 (0 = 끄기, 1 = 최대). 클수록 흐려진다
static const float kSubpixelQuality = 0.75f;
// 가장자리를 따라 걷는 횟수와 걸음마다 건너뛰는 픽셀 수 (멀어질수록 크게 건너뛴다)
static const int kSearchSteps = 10;
static const float kSearchStepSizes[10] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.5f, 2.0f, 2.0f, 2.0f, 4.0f, 8.0f };

struct VSOutput
{
    float4 position : SV_POSITION;
};

// 화면 전체를 덮는 큰 삼각형 하나 (ToneMap.hlsl과 같은 방법)
VSOutput VSFullscreen(uint vertexId : SV_VertexID)
{
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);

    VSOutput output;
    output.position = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
    return output;
}

// 사람 눈이 느끼는 밝기. 입력이 이미 감마 공간(sRGB)이라 그대로 쓴다
float Luma(float3 color)
{
    return dot(color, float3(0.299f, 0.587f, 0.114f));
}

float LumaAt(float2 uv)
{
    return Luma(inputTexture.SampleLevel(linearSampler, uv, 0.0f).rgb);
}

float4 PSFxaa(VSOutput input) : SV_TARGET
{
    // SV_POSITION은 픽셀 중심(0.5, 1.5, ...)이라 텍셀 크기를 곱하면 바로 텍스처 좌표다
    float2 uv = input.position.xy * texelSize;
    float4 centerColor = inputTexture.SampleLevel(linearSampler, uv, 0.0f);

    // 1. 가운데와 상하좌우 밝기
    float lumaCenter = Luma(centerColor.rgb);
    float lumaUp = LumaAt(uv + float2(0.0f, -texelSize.y));
    float lumaDown = LumaAt(uv + float2(0.0f, texelSize.y));
    float lumaLeft = LumaAt(uv + float2(-texelSize.x, 0.0f));
    float lumaRight = LumaAt(uv + float2(texelSize.x, 0.0f));

    float lumaMin = min(lumaCenter, min(min(lumaUp, lumaDown), min(lumaLeft, lumaRight)));
    float lumaMax = max(lumaCenter, max(max(lumaUp, lumaDown), max(lumaLeft, lumaRight)));
    float lumaRange = lumaMax - lumaMin;

    // [주의] 중간에 return하면 FXC가 X4000 경고를 낼 수 있어서 결과를 변수 하나에 모은다
    float4 result = centerColor;
    if (lumaRange >= max(kEdgeThresholdMin, lumaMax * kEdgeThresholdMax))
    {
        // 2. 대각선 네 픽셀
        float lumaUpLeft = LumaAt(uv + float2(-texelSize.x, -texelSize.y));
        float lumaUpRight = LumaAt(uv + float2(texelSize.x, -texelSize.y));
        float lumaDownLeft = LumaAt(uv + float2(-texelSize.x, texelSize.y));
        float lumaDownRight = LumaAt(uv + float2(texelSize.x, texelSize.y));

        // 3. 가로 방향 변화량과 세로 방향 변화량을 비교해서 가장자리 방향을 정한다
        //    (위아래로 밝기가 많이 바뀌면 가장자리는 가로로 놓여 있다)
        float edgeHorizontal = abs(lumaUpLeft - 2.0f * lumaLeft + lumaDownLeft)
                             + abs(lumaUp - 2.0f * lumaCenter + lumaDown) * 2.0f
                             + abs(lumaUpRight - 2.0f * lumaRight + lumaDownRight);
        float edgeVertical = abs(lumaUpLeft - 2.0f * lumaUp + lumaUpRight)
                           + abs(lumaLeft - 2.0f * lumaCenter + lumaRight) * 2.0f
                           + abs(lumaDownLeft - 2.0f * lumaDown + lumaDownRight);
        bool isHorizontal = edgeHorizontal >= edgeVertical;

        // 4. 가장자리 반대편이 어느 쪽인지: 가운데와 밝기 차이가 더 큰 쪽
        float luma1 = isHorizontal ? lumaUp : lumaLeft;    // 위 또는 왼쪽
        float luma2 = isHorizontal ? lumaDown : lumaRight; // 아래 또는 오른쪽
        float gradient1 = abs(luma1 - lumaCenter);
        float gradient2 = abs(luma2 - lumaCenter);

        // 가장자리에 수직인 방향의 한 걸음 (위/왼쪽이 음수)
        float stepLength = isHorizontal ? texelSize.y : texelSize.x;
        float lumaOtherSide = luma1;
        float gradientScaled = 0.25f * max(gradient1, gradient2);
        if (gradient1 >= gradient2)
        {
            stepLength = -stepLength;
        }
        else
        {
            lumaOtherSide = luma2;
        }
        // 가장자리 위(두 픽셀 사이)의 평균 밝기. 걸어가면서 이 값에서 많이 벗어나면 가장자리가 끝난 것이다
        float lumaEdgeAverage = 0.5f * (lumaCenter + lumaOtherSide);

        // 5. 가장자리 위로 반 픽셀 옮긴 위치에서 시작한다
        float2 edgeUv = uv;
        float2 alongEdge = float2(0.0f, 0.0f); // 가장자리를 따라가는 한 걸음
        if (isHorizontal)
        {
            edgeUv.y = edgeUv.y + stepLength * 0.5f;
            alongEdge = float2(texelSize.x, 0.0f);
        }
        else
        {
            edgeUv.x = edgeUv.x + stepLength * 0.5f;
            alongEdge = float2(0.0f, texelSize.y);
        }

        // 6. 양쪽(음수 쪽 1, 양수 쪽 2)으로 걸어가며 가장자리 끝을 찾는다
        float2 uv1 = edgeUv - alongEdge;
        float2 uv2 = edgeUv + alongEdge;
        float lumaEnd1 = LumaAt(uv1) - lumaEdgeAverage;
        float lumaEnd2 = LumaAt(uv2) - lumaEdgeAverage;
        bool reached1 = abs(lumaEnd1) >= gradientScaled;
        bool reached2 = abs(lumaEnd2) >= gradientScaled;

        for (int i = 1; i < kSearchSteps; ++i)
        {
            if (reached1 && reached2)
            {
                break;
            }
            if (!reached1)
            {
                uv1 = uv1 - alongEdge * kSearchStepSizes[i];
                lumaEnd1 = LumaAt(uv1) - lumaEdgeAverage;
                reached1 = abs(lumaEnd1) >= gradientScaled;
            }
            if (!reached2)
            {
                uv2 = uv2 + alongEdge * kSearchStepSizes[i];
                lumaEnd2 = LumaAt(uv2) - lumaEdgeAverage;
                reached2 = abs(lumaEnd2) >= gradientScaled;
            }
        }

        // 7. 양쪽 끝까지 거리. 가까운 쪽 끝을 기준으로 한다
        float distance1 = isHorizontal ? (uv.x - uv1.x) : (uv.y - uv1.y);
        float distance2 = isHorizontal ? (uv2.x - uv.x) : (uv2.y - uv.y);
        bool closerToSide1 = distance1 < distance2;
        float closestDistance = min(distance1, distance2);
        float edgeLength = distance1 + distance2;

        // 8. 가까운 끝의 밝기 변화 방향이 가운데와 같으면 이 픽셀은 계단의 "안쪽"이라 밀지 않는다
        bool centerIsSmaller = (lumaCenter - lumaEdgeAverage) < 0.0f;
        float lumaEndClosest = closerToSide1 ? lumaEnd1 : lumaEnd2;
        bool correctVariation = (lumaEndClosest < 0.0f) != centerIsSmaller;

        // 끝에 가까울수록 많이 민다 (최대 반 픽셀)
        float pixelOffset = -closestDistance / edgeLength + 0.5f;
        float finalOffset = correctVariation ? pixelOffset : 0.0f;

        // 9. 서브픽셀: 주변 8개 평균과 가운데 차이가 클수록(점 하나만 튀는 경우) 더 민다
        float lumaAverage = (2.0f * (lumaUp + lumaDown + lumaLeft + lumaRight)
                             + lumaUpLeft + lumaUpRight + lumaDownLeft + lumaDownRight) / 12.0f;
        float subpixel1 = saturate(abs(lumaAverage - lumaCenter) / lumaRange);
        float subpixel2 = (-2.0f * subpixel1 + 3.0f) * subpixel1 * subpixel1; // smoothstep 모양
        float subpixelOffset = subpixel2 * subpixel2 * kSubpixelQuality;
        finalOffset = max(finalOffset, subpixelOffset);

        // 10. 가장자리 반대편 쪽으로 밀어서 읽는다. 선형 보간이 두 픽셀을 그 비율로 섞어 준다
        float2 finalUv = uv;
        if (isHorizontal)
        {
            finalUv.y = finalUv.y + finalOffset * stepLength;
        }
        else
        {
            finalUv.x = finalUv.x + finalOffset * stepLength;
        }
        result = inputTexture.SampleLevel(linearSampler, finalUv, 0.0f);
    }
    return float4(result.rgb, 1.0f);
}
