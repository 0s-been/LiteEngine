# include 규칙 검사 스크립트
#
# CMake 타깃 연결로는 "모듈 단위" 의존만 막을 수 있다.
# 그래서 "imgui는 Views 폴더에서만" 같은 폴더 단위 규칙과
# "Editor는 Renderer의 Camera, RenderSettings만" 같은 파일 단위 규칙은 이 스크립트로 검사한다.
#
# 규칙 출처: CLAUDE.md 3절, docs/guide/01_Architecture.md 3절
#
# 사용법 (저장소 루트에서):
#   python tools/check_includes.py
# 위반이 하나라도 있으면 종료 코드 1을 돌려준다.

import os
import re
import sys

# 검사할 폴더 (external/, build/는 검사하지 않는다)
SOURCE_ROOTS = ["Engine", "Editor", "App"]
SOURCE_EXTENSIONS = [".h", ".hpp", ".cpp", ".inl", ".hlsl"]

# #include "..." 또는 #include <...> 를 찾는 정규식
INCLUDE_PATTERN = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')

# 우리 모듈 헤더는 "<모듈 이름>/..." 형태로 include 한다
OUR_MODULES = ["Core", "Scene", "Platform", "Renderer", "Editor"]

# 모듈별로 include 해도 되는 우리 모듈 (의존성 표)
ALLOWED_MODULES = {
    "Core": ["Core"],
    "Scene": ["Core", "Scene"],
    "Platform": ["Core", "Platform"],
    "Renderer": ["Core", "Scene", "Renderer"],
    "Editor": ["Core", "Scene", "Platform", "Renderer", "Editor"],
    "App": ["Core", "Scene", "Platform", "Renderer", "Editor"],
}

# Editor가 include 해도 되는 Renderer 헤더 (DX12 타입이 없는 값 구조체만: Camera, RenderSettings)
EDITOR_ALLOWED_RENDERER_HEADERS = ["Renderer/Camera.h", "Renderer/RenderSettings.h"]


def get_module_name(relative_path):
    # "Engine/Core/src/Log.cpp" -> "Core", "Editor/src/..." -> "Editor", "App/main.cpp" -> "App"
    parts = relative_path.split("/")
    if parts[0] == "Engine":
        return parts[1]
    return parts[0]


def is_in_folder(relative_path, folder):
    return relative_path.startswith(folder)


def is_dx12_header(header):
    lower = header.lower()
    if lower.startswith("d3d12") or lower.startswith("dxgi"):
        return True
    if lower.startswith("d3dx12") or lower.startswith("d3dcompiler"):
        return True
    if lower.startswith("wrl"):
        return True
    return False


def is_windows_header(header):
    lower = header.lower()
    if lower == "windows.h" or lower == "windowsx.h":
        return True
    return False


def is_imgui_header(header):
    lower = header.lower()
    # "imgui.h", "imgui_internal.h", "imgui_impl_dx12.h" 등
    file_name = lower.split("/")[-1]
    if file_name.startswith("imgui"):
        return True
    return False


def is_directxmath_header(header):
    lower = header.lower()
    if lower.startswith("directxmath"):
        return True
    return False


def check_one_include(relative_path, module, header):
    # 규칙을 하나씩 검사하고, 위반이면 이유 문자열을 돌려준다. 위반이 없으면 None.

    # 1. DX12 헤더: Renderer src/ 와 App 에서만
    if is_dx12_header(header):
        if is_in_folder(relative_path, "Engine/Renderer/src/"):
            return None
        if module == "App":
            return None
        return "DX12 헤더는 Renderer/src 와 App 에서만 include 할 수 있습니다"

    # 2. windows.h: Platform src/, Renderer src/, App 에서만
    if is_windows_header(header):
        if is_in_folder(relative_path, "Engine/Platform/src/"):
            return None
        if is_in_folder(relative_path, "Engine/Renderer/src/"):
            return None
        if module == "App":
            return None
        return "windows.h 는 Platform/src, Renderer/src, App 에서만 include 할 수 있습니다"

    # 3. imgui: Editor 의 UI/Views 폴더와 App 에서만
    if is_imgui_header(header):
        if is_in_folder(relative_path, "Editor/include/Editor/UI/Views/"):
            return None
        if is_in_folder(relative_path, "Editor/src/UI/Views/"):
            return None
        if module == "App":
            return None
        return "imgui 헤더는 Editor/UI/Views 와 App 에서만 include 할 수 있습니다"

    # 4. DirectXMath: Core 와 Renderer src/ 에서만
    #    Renderer 는 셰이더로 넘길 행렬 계산(전치 등)을 직접 해야 해서 비공개 구현에서는 허용한다.
    if is_directxmath_header(header):
        if module == "Core":
            return None
        if is_in_folder(relative_path, "Engine/Renderer/src/"):
            return None
        return "DirectXMath 는 Core 와 Renderer/src 에서만 include 할 수 있습니다 (Core 의 Math 래퍼를 쓰세요)"

    # 5. 우리 모듈 헤더: 의존성 표에 있는 모듈만
    header_module = header.split("/")[0]
    if header_module in OUR_MODULES:
        allowed = ALLOWED_MODULES[module]
        if header_module not in allowed:
            return module + " 는 " + header_module + " 에 의존할 수 없습니다 (의존성 표 위반)"

        # 5-1. Editor 는 Renderer 중 Camera, RenderSettings 만
        if module == "Editor" and header_module == "Renderer":
            if header not in EDITOR_ALLOWED_RENDERER_HEADERS:
                return "Editor 는 Renderer 의 Camera, RenderSettings 만 include 할 수 있습니다"

        # 5-2. Renderer/DX12/ 공개 헤더는 App 에서만
        if header.startswith("Renderer/DX12/"):
            if module != "App" and not is_in_folder(relative_path, "Engine/Renderer/"):
                return "Renderer/DX12/ 헤더는 App 에서만 include 할 수 있습니다"

    return None


def main():
    # 이 스크립트가 tools/ 안에 있으므로 한 단계 위가 저장소 루트다
    repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

    violation_count = 0
    checked_file_count = 0

    for source_root in SOURCE_ROOTS:
        root_path = os.path.join(repo_root, source_root)
        if not os.path.isdir(root_path):
            continue

        for folder, _, file_names in os.walk(root_path):
            for file_name in file_names:
                extension = os.path.splitext(file_name)[1].lower()
                if extension not in SOURCE_EXTENSIONS:
                    continue

                full_path = os.path.join(folder, file_name)
                relative_path = os.path.relpath(full_path, repo_root).replace("\\", "/")
                module = get_module_name(relative_path)
                if module not in ALLOWED_MODULES:
                    print("[경고] 어느 모듈인지 알 수 없는 파일: " + relative_path)
                    continue

                checked_file_count += 1

                with open(full_path, "r", encoding="utf-8") as source_file:
                    lines = source_file.readlines()

                for line_index in range(len(lines)):
                    match = INCLUDE_PATTERN.match(lines[line_index])
                    if match is None:
                        continue

                    header = match.group(1)
                    reason = check_one_include(relative_path, module, header)
                    if reason is not None:
                        line_number = line_index + 1
                        print(relative_path + ":" + str(line_number) + ": #include \"" + header + "\" -> " + reason)
                        violation_count += 1

    print("검사한 파일: " + str(checked_file_count) + "개, 위반: " + str(violation_count) + "개")
    if violation_count > 0:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
