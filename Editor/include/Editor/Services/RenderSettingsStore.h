#pragma once

#include "Renderer/RenderSettings.h"

#include <string>

namespace le::editor
{
    // 렌더 설정을 텍스트 파일(키=값)로 저장하고 읽는다.
    // [설계] 파일 읽기 / 쓰기는 화면과 상관없는 일이라 Presenter가 아니라 서비스로 뺐다.
    //        표준 라이브러리(fstream)만 써서 OS를 몰라도 된다.
    class RenderSettingsStore
    {
    public:
        // filePath: 예) "render_settings.ini" (imgui.ini와 같은 폴더 = 작업 폴더)
        explicit RenderSettingsStore(const std::string& filePath);

        RenderSettingsStore(const RenderSettingsStore&) = delete;
        RenderSettingsStore& operator=(const RenderSettingsStore&) = delete;

        // 파일이 없거나 모르는 줄이 있으면 그 값은 원래 들어 있던 값(기본값)으로 둔다
        // cameraFarPlane: 카메라 far 거리. 렌더러 설정은 아니지만 같은 패널에서 바꾸는 값이라 같은 파일에 둔다
        void Load(renderer::RenderSettings& outSettings, float& outCameraFarPlane) const;
        // 실패하면 경고 로그만 남긴다 (설정 저장 실패로 에디터를 멈출 필요는 없다)
        void Save(const renderer::RenderSettings& settings, float cameraFarPlane) const;

    private:
        std::string m_filePath;
    };
}
