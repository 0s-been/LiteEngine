// SSAO (Screen Space Ambient Occlusion): 프리패스의 노멀 + 깊이만으로 "이 점 주변이 얼마나 막혀 있는지"를 구한다.
// 구석이나 물체가 바닥에 닿는 곳처럼 주변이 막힌 곳일수록 ambient 빛이 덜 들어온다고 보고 어둡게 만든다.
// [주의] 행렬은 C++에서 전치해서 넘긴다 (Mesh.hlsl과 같은 규칙). 뷰 공간은 왼손 좌표계라 카메라 앞이 +z다

cbuffer SsaoConstants : register(b0)
{
    float4x4 projection;
    float4 kernel[16];      // 노멀 쪽 반구 안의 샘플 점 (탄젠트 공간, z가 노멀 방향). w는 안 쓴다
    float nearPlane;
    float farPlane;
    float radius;           // 반구 크기 (월드 단위)
    float intensity;        // AO를 몇 제곱할지. 클수록 진하다
    float targetWidth;
    float targetHeight;
    float2 padding;
};

Texture2D<float> inputTexture : register(t0);   // SSAO: 프리패스 깊이, 블러: SSAO 결과
Texture2D<float4> normalTexture : register(t1); // 뷰 공간 노멀 (a = 0이면 빈 곳)
Texture2D<float4> noiseTexture : register(t2);  // 4x4 랜덤 방향 (0 ~ 1로 저장, -1 ~ 1로 되돌려 쓴다)

struct VSOutput
{
    float4 position : SV_POSITION;
};

// 정점 버퍼 없이 화면 전체를 덮는 삼각형 하나 (DebugView.hlsl과 같다)
VSOutput VSFullscreen(uint vertexId : SV_VertexID)
{
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);

    VSOutput output;
    output.position = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
    return output;
}

// 깊이 버퍼 값(0 ~ 1) → 카메라로부터의 거리(뷰 공간 z). DebugView.hlsl의 깊이 화면과 같은 식
float LinearizeDepth(float depth)
{
    return nearPlane * farPlane / (farPlane - depth * (farPlane - nearPlane));
}

// 픽셀 좌표 + 깊이 → 뷰 공간 위치
float3 ReconstructViewPosition(float2 pixel, float depth)
{
    // 1. 픽셀 → NDC (-1 ~ 1, y 위쪽)
    float2 ndc = float2(pixel.x / targetWidth * 2.0f - 1.0f, 1.0f - pixel.y / targetHeight * 2.0f);

    // 2. 원근 투영은 x' = x * P[0][0] / z 이라서, 거꾸로 x = x' * z / P[0][0]
    float viewZ = LinearizeDepth(depth);
    return float3(ndc.x * viewZ / projection[0][0], ndc.y * viewZ / projection[1][1], viewZ);
}

float PSSsao(VSOutput input) : SV_TARGET
{
    int2 pixel = int2(input.position.xy);
    float depth = inputTexture.Load(int3(pixel, 0));
    float4 normalSample = normalTexture.Load(int3(pixel, 0));

    // [주의] 중간 return 대신 결과 변수 하나에 모은다 (FXC 경고 X4000 방지, M8)
    float ao = 1.0f;
    if (normalSample.a > 0.5f && depth < 1.0f)
    {
        // 1. 이 픽셀의 뷰 공간 위치와 노멀
        float3 position = ReconstructViewPosition(input.position.xy, depth);
        float3 normal = normalize(normalSample.xyz);

        // 2. 노이즈로 반구를 픽셀마다 다르게 돌린다. 노멀에 수직인 탄젠트를 만들고(그람-슈미트) 탄젠트 공간 축을 정한다
        //    (int 나머지는 느리다는 FXC 경고 X3556이 나와서 uint로 계산한다)
        uint2 noisePixel = uint2(pixel) % 4u;
        float3 randomVector = noiseTexture.Load(int3(noisePixel, 0)).xyz * 2.0f - 1.0f;
        randomVector.z = 0.0f;
        float3 tangent = normalize(randomVector - normal * dot(randomVector, normal));
        float3 bitangent = cross(normal, tangent);
        float3x3 tangentToView = float3x3(tangent, bitangent, normal);

        // 3. 샘플 점마다: 화면에 투영해서 그 자리의 깊이와 비교한다
        //    bias: 평평한 면이 자기 자신에게 가려지지 않게 빼는 값 (섀도우 bias와 같은 이유).
        //    멀리서 비스듬히 보이는 바닥은 픽셀 하나가 덮는 깊이 폭이 커서, 거리에 비례해서 늘린다
        float depthBias = 0.02f + 0.005f * position.z;
        float occlusion = 0.0f;
        for (int i = 0; i < 16; ++i)
        {
            float3 samplePosition = position + mul(kernel[i].xyz, tangentToView) * radius;

            // 3-1. 뷰 공간 → 픽셀 좌표
            float4 clip = mul(float4(samplePosition, 1.0f), projection);
            float2 sampleNdc = clip.xy / clip.w;
            float2 sampleUv = float2(sampleNdc.x * 0.5f + 0.5f, 0.5f - sampleNdc.y * 0.5f);

            if (sampleUv.x >= 0.0f && sampleUv.x < 1.0f && sampleUv.y >= 0.0f && sampleUv.y < 1.0f)
            {
                // 3-2. 그 픽셀에 실제로 보이는 표면의 거리
                int2 samplePixel = int2(sampleUv * float2(targetWidth, targetHeight));
                float sceneZ = LinearizeDepth(inputTexture.Load(int3(samplePixel, 0)));

                // 3-3. 표면이 샘플 점보다 카메라에 가까우면 샘플 점은 가려져 있다
                float occluded = 0.0f;
                if (sceneZ <= samplePosition.z - depthBias)
                {
                    occluded = 1.0f;
                }

                // 3-4. 반구보다 훨씬 앞에 있는 물체(멀리 떨어진 앞쪽 물체)는 세지 않는다. 안 그러면 물체 테두리에 검은 띠가 생긴다
                float rangeCheck = smoothstep(0.0f, 1.0f, radius / abs(position.z - sceneZ));
                occlusion += occluded * rangeCheck;
            }
        }

        // 4. 가려진 비율 → AO. intensity로 진하기를 조절한다
        ao = 1.0f - occlusion / 16.0f;
        ao = pow(saturate(ao), intensity);
    }
    return ao;
}

// 4x4 평균 블러. 노이즈 텍스처 크기(4x4)와 같아서 노이즈 무늬가 고르게 지워진다
float PSBlur(VSOutput input) : SV_TARGET
{
    int2 pixel = int2(input.position.xy);
    float sum = 0.0f;
    for (int y = -2; y < 2; ++y)
    {
        for (int x = -2; x < 2; ++x)
        {
            // 화면 밖은 가장자리 픽셀을 다시 읽는다
            int2 samplePixel = clamp(pixel + int2(x, y), int2(0, 0), int2(targetWidth - 1.0f, targetHeight - 1.0f));
            sum += inputTexture.Load(int3(samplePixel, 0));
        }
    }
    return sum / 16.0f;
}
