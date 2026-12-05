// 디버그 화면: 텍스처 하나를 읽어서 씬 뷰를 덮어쓴다 (Render Settings > Debug View)
// mode 0: 씬 깊이. 원근 투영 깊이를 카메라 거리(선형 깊이)로 바꿔 흑백으로. 가까우면 어둡고 멀면 밝다. 빈 곳은 흰색
// mode 1: 섀도우맵 (PSShadowMapView). 직교 투영이라 깊이가 이미 거리에 비례해서 그대로 쓴다.
//         CSM 구간마다 한 장씩 정사각형으로 씬 뷰 가운데에 나란히 놓는다
// mode 2: 뷰 공간 노멀. -1 ~ 1을 0 ~ 1 색으로. 아무것도 없는 곳(a = 0)은 검정
// mode 3: SSAO 결과. 1채널 값을 흑백으로 (흰색 = 안 가려짐)
// [주의] 씬 깊이 / 노멀 텍스처는 씬 뷰와 크기가 같아서 픽셀 좌표로 바로 읽는다

cbuffer DebugViewConstants : register(b0)
{
    float nearPlane;     // mode 1에서는 섀도우맵 장 수 (CSM 구간 수)
    float farPlane;
    float maxDistance;   // 이 거리 이상은 전부 흰색 (far는 1000이라 그대로 나누면 거의 검게만 보인다)
    float mode;          // 위의 mode 번호
    float targetWidth;   // 씬 뷰 크기 (mode 1에서만 쓴다)
    float targetHeight;
};

// 깊이(R32_FLOAT)를 float4로 읽으면 (깊이, 0, 0, 1)이 나온다. 그래서 한 가지 선언으로 모든 텍스처를 읽는다
Texture2D<float4> sourceTexture : register(t0);
// 섀도우맵은 배열(Texture2DArray)이라 따로 선언한다. 같은 t0이지만 PSShadowMapView만 이것을 쓰고
// PSDebugView는 위의 sourceTexture만 써서 겹치지 않는다 (엔트리마다 따로 컴파일되어서 FXC가 허용한다)
Texture2DArray<float> shadowMapArray : register(t0);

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

// mode 0: 씬 깊이 → 선형 거리
float4 DrawSceneDepth(float2 pixel)
{
    // 1. 이 픽셀의 깊이 (0 ~ 1). SV_POSITION.xy는 픽셀 중심 좌표라서 그대로 Load에 쓴다
    float depth = sourceTexture.Load(int3(pixel, 0)).r;

    // 2. 원근 투영의 깊이는 가까운 곳에 값이 몰려 있다. 투영 식을 거꾸로 풀어 카메라 거리로 되돌린다
    //    d = f / (f - n) - n * f / ((f - n) * z)  →  z = n * f / (f - d * (f - n))
    float viewZ = nearPlane * farPlane / (farPlane - depth * (farPlane - nearPlane));

    // 3. near ~ maxDistance를 0 ~ 1로
    float shade = saturate((viewZ - nearPlane) / (maxDistance - nearPlane));
    return float4(shade, shade, shade, 1.0f);
}

// mode 1: 섀도우맵 장들을 씬 뷰 가운데에 정사각형으로 나란히 그린다. 정사각형 밖은 어두운 회색
float4 PSShadowMapView(VSOutput input) : SV_TARGET
{
    float2 pixel = input.position.xy;
    float cascadeCount = nearPlane;

    // 1. 정사각형 한 변: 가로를 장 수로 나눈 것과 세로 중 짧은 쪽. 전체 묶음을 가운데에 놓는다
    float side = min(targetWidth / cascadeCount, targetHeight);
    float2 groupStart = float2((targetWidth - side * cascadeCount) * 0.5f, (targetHeight - side) * 0.5f);
    float2 groupUv = (pixel - groupStart) / side; // x는 0 ~ 장 수, y는 0 ~ 1

    float4 color = float4(0.15f, 0.15f, 0.15f, 1.0f);
    if (groupUv.x >= 0.0f && groupUv.x < cascadeCount && groupUv.y >= 0.0f && groupUv.y < 1.0f)
    {
        // 2. 몇 번째 장인지와 그 장 안의 위치
        float slice = floor(groupUv.x);
        float2 uv = float2(groupUv.x - slice, groupUv.y);

        // 3. 텍스처 크기를 곱해서 텍셀 좌표로 바꾼 뒤 그대로 읽는다
        uint textureWidth;
        uint textureHeight;
        uint sliceCount;
        shadowMapArray.GetDimensions(textureWidth, textureHeight, sliceCount);
        float depth = shadowMapArray.Load(int4(uv * float2(textureWidth, textureHeight), slice, 0)).r;
        color = float4(depth, depth, depth, 1.0f);

        // 4. 장 사이 경계를 알아보게 왼쪽 가장자리 2픽셀을 어둡게
        if (uv.x * side < 2.0f && slice > 0.5f)
        {
            color = float4(0.15f, 0.15f, 0.15f, 1.0f);
        }
    }
    return color;
}

// mode 2: 뷰 공간 노멀 → 색
float4 DrawNormal(float2 pixel)
{
    float4 normal = sourceTexture.Load(int3(pixel, 0));
    float3 color = normal.xyz * 0.5f + 0.5f;
    // a가 0이면 아무것도 그려지지 않은 곳
    color = color * normal.a;
    return float4(color, 1.0f);
}

float4 PSDebugView(VSOutput input) : SV_TARGET
{
    // [주의] 중간 return 대신 결과 변수 하나에 모은다 (FXC 경고 X4000 방지, M8)
    // mode 1(섀도우맵)은 텍스처 종류가 달라서 PSShadowMapView가 따로 그린다
    float4 color = float4(0.0f, 0.0f, 0.0f, 1.0f);
    if (mode < 0.5f)
    {
        color = DrawSceneDepth(input.position.xy);
    }
    else if (mode < 2.5f)
    {
        color = DrawNormal(input.position.xy);
    }
    else
    {
        float ao = sourceTexture.Load(int3(input.position.xy, 0)).r;
        color = float4(ao, ao, ao, 1.0f);
    }
    return color;
}
