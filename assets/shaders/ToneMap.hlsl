// 톤 매핑: 씬 뷰의 HDR 컬러를 읽어서 표시용 텍스처(0 ~ 1)에 쓴다. 프레임의 마지막 패스
// [주의] HDR 텍스처와 표시용 텍스처는 크기가 같아서 픽셀 좌표로 바로 읽는다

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

float4 PSToneMap(VSOutput input) : SV_TARGET
{
    float3 color = hdrTexture.Load(int3(input.position.xy, 0)).rgb;

    // 지금은 그대로 복사한다 (8비트 텍스처에 쓰면서 0 ~ 1 밖은 잘린다)
    return float4(saturate(color), 1.0f);
}
