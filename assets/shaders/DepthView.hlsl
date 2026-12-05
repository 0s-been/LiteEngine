// 깊이 보기: 깊이 텍스처를 흑백으로 그린다. 가까우면 어둡고 멀면 밝다. 아무것도 없는 곳(깊이 1)은 흰색이다.
// mode 0: 씬 깊이. 원근 투영 깊이를 카메라 거리(선형 깊이)로 바꿔 화면 전체에 그린다
// mode 1: 섀도우맵. 직교 투영이라 깊이가 이미 거리에 비례해서 그대로 쓴다. 정사각형을 씬 뷰 가운데에 맞춘다

cbuffer DepthViewConstants : register(b0)
{
    float nearPlane;
    float farPlane;
    float maxDistance;   // 이 거리 이상은 전부 흰색 (far는 1000이라 그대로 나누면 거의 검게만 보인다)
    float mode;          // 0 = 씬 깊이, 1 = 섀도우맵
    float targetWidth;   // 씬 뷰 크기 (mode 1에서만 쓴다)
    float targetHeight;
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

// 섀도우맵을 씬 뷰 가운데 정사각형에 그린다. 정사각형 밖은 어두운 회색
float4 DrawShadowMap(float2 pixel)
{
    // 1. 씬 뷰에서 가로 / 세로 중 짧은 쪽을 한 변으로 하는 가운데 정사각형
    float side = min(targetWidth, targetHeight);
    float2 squareStart = float2((targetWidth - side) * 0.5f, (targetHeight - side) * 0.5f);
    float2 uv = (pixel - squareStart) / side;

    float4 color = float4(0.15f, 0.15f, 0.15f, 1.0f);
    if (uv.x >= 0.0f && uv.x < 1.0f && uv.y >= 0.0f && uv.y < 1.0f)
    {
        // 2. 텍스처 크기를 곱해서 텍셀 좌표로 바꾼 뒤 그대로 읽는다
        uint textureWidth;
        uint textureHeight;
        depthTexture.GetDimensions(textureWidth, textureHeight);
        float depth = depthTexture.Load(int3(uv * float2(textureWidth, textureHeight), 0));
        color = float4(depth, depth, depth, 1.0f);
    }
    return color;
}

float4 PSDepthView(VSOutput input) : SV_TARGET
{
    if (mode > 0.5f)
    {
        return DrawShadowMap(input.position.xy);
    }

    // 1. 이 픽셀의 깊이 (0 ~ 1). SV_POSITION.xy는 픽셀 중심 좌표라서 그대로 Load에 쓴다
    float depth = depthTexture.Load(int3(input.position.xy, 0));

    // 2. 원근 투영의 깊이는 가까운 곳에 값이 몰려 있다. 투영 식을 거꾸로 풀어 카메라 거리로 되돌린다
    //    d = f / (f - n) - n * f / ((f - n) * z)  →  z = n * f / (f - d * (f - n))
    float viewZ = nearPlane * farPlane / (farPlane - depth * (farPlane - nearPlane));

    // 3. near ~ maxDistance를 0 ~ 1로
    float shade = saturate((viewZ - nearPlane) / (maxDistance - nearPlane));
    return float4(shade, shade, shade, 1.0f);
}
