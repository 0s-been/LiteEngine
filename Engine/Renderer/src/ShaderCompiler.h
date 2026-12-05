#pragma once

#include "DX12Common.h"

#include <d3dcommon.h>

#include <string>

namespace le::renderer
{
    // HLSL 파일 하나의 함수 하나를 컴파일한다 (D3DCompileFromFile, SM 5.1).
    // 에러 / 경고 메시지는 Console에 그대로 출력한다. 실패하면 false
    // [설계] 씬 파이프라인과 패스들(깊이 보기 등)이 같이 쓰려고 ScenePipeline에서 꺼냈다 (M7)
    bool CompileShaderFromFile(const std::wstring& path, const char* entryPoint, const char* target,
                               ComPtr<ID3DBlob>& outBlob);
}
