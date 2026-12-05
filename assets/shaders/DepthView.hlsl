// 깊이맵 보기: 씬 깊이 버퍼를 카메라로부터의 거리(선형 깊이)로 바꿔 흑백으로 그린다.
// 가까우면 어둡고 멀면 밝다. 아무것도 없는 곳(깊이 1)은 흰색이다.

cbuffer DepthViewConstants : register(b0)
{
    float nearPlane;
    float farPlane;
    float maxDistance;   // 이 거리 이상은 전부 흰색 (far는 1000이라 그대로 나누면 거의 검게만 보인다)
    float padding;
};

Texture2D<float> depthTexture : register(t0);

struct VSOutput
{
    float4 position : SV_POSITION;
};

// 정점 버퍼 없이 화면 전체를 덮는 큰 삼각형 하나를 만든다 (풀스크린 삼각형)
//   vertexId 0 → (-1,  1), 1 → (3,  1), 2 → (-1, -3)
//   삼각형이 화면보다 크지만 화면 밖은 잘려서, 사각형 두 개보다 대각선 이음매가 없다
VSOutput VSFullscreen(uint vertexId : SV_VertexID)
{
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);

    VSOutput output;
    output.position = float4(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f, 0.0f, 1.0f);
    return output;
}

float4 PSDepthView(VSOutput input) : SV_TARGET
{
    // 1. 이 픽셀의 깊이 (0 ~ 1). SV_POSITION.xy는 픽셀 중심 좌표라서 그대로 Load에 쓴다
    float depth = depthTexture.Load(int3(input.position.xy, 0));

    // 2. 원근 투영의 깊이는 가까운 곳에 값이 몰려 있다. 투영 식을 거꾸로 풀어 카메라 거리로 되돌린다
    //    d = f / (f - n) - n * f / ((f - n) * z)  →  z = n * f / (f - d * (f - n))
    float viewZ = nearPlane * farPlane / (farPlane - depth * (farPlane - nearPlane));

    // 3. near ~ maxDistance를 0 ~ 1로
    float shade = saturate((viewZ - nearPlane) / (maxDistance - nearPlane));
    return float4(shade, shade, shade, 1.0f);
}
