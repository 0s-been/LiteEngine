#pragma once

namespace le::renderer
{
    // 모듈 이름을 돌려준다.
    // [설계] M0에서 빌드 골격(타깃, include 경로, 링크)이 맞는지 확인하려고 둔 자리표시 함수다.
    //        static library는 소스가 하나도 없으면 만들 수 없어서 이 파일이 필요하다.
    // TODO(M1): Renderer 모듈에 실제 클래스가 생기면 이 파일과 RendererModule.cpp를 지운다.
    const char* GetModuleName();
}
