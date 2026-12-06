#include "ShaderCompiler.h"

#include "Core/Log.h"

#include <d3dcompiler.h>

namespace le::renderer
{
    // 로그에 쓰려고 wstring 경로를 UTF-8 문자열로 바꾼다
    static std::string ToUtf8(const std::wstring& text)
    {
        if (text.empty())
        {
            return std::string();
        }

        int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                                       nullptr, 0, nullptr, nullptr);
        std::string result(static_cast<size_t>(size), '\0');
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                            &result[0], size, nullptr, nullptr);
        return result;
    }

    bool CompileShaderFromFile(const std::wstring& path, const char* entryPoint, const char* target,
                               ComPtr<ID3DBlob>& outBlob)
    {
        UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#ifdef _DEBUG
        // 디버그 빌드에서는 PIX / RenderDoc에서 셰이더 코드를 보기 쉽게 최적화를 끈다
        flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
        // 셰이더 경고는 빌드가 아니라 실행할 때 로그에만 나와서 놓치기 쉽다 (M8의 X4000).
        // 디버그 빌드에서는 경고도 실패로 처리해서 시작하자마자 드러나게 한다
        flags |= D3DCOMPILE_WARNINGS_ARE_ERRORS;
#endif

        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3DCompileFromFile(path.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
                                        entryPoint, target, flags, 0, &outBlob, &errors);

        // 컴파일 에러 / 경고 메시지는 Console에 그대로 출력한다
        if (errors != nullptr)
        {
            const char* message = static_cast<const char*>(errors->GetBufferPointer());
            if (FAILED(hr))
            {
                core::Log::Error("셰이더 컴파일 실패 (%s, %s):\n%s", entryPoint, target, message);
            }
            else
            {
                core::Log::Warn("셰이더 컴파일 경고 (%s, %s):\n%s", entryPoint, target, message);
            }
        }

        if (FAILED(hr))
        {
            if (errors == nullptr)
            {
                // 에러 메시지가 없으면 대부분 파일을 못 찾은 경우다
                core::Log::Error("셰이더 파일을 열 수 없습니다: %s (hr = 0x%08X)",
                                 ToUtf8(path).c_str(), static_cast<unsigned int>(hr));
            }
            return false;
        }
        return true;
    }
}
