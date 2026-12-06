#include "Editor/Services/RenderSettingsStore.h"

#include "Core/Log.h"

#include <cstdlib>
#include <fstream>

namespace le::editor
{
    // 파일에 쓰는 DebugView 이름. 순서는 DebugView enum과 같다
    static const char* kDebugViewKeys[] = { "Final", "Depth", "ShadowMap", "Normal", "Ssao" };
    static_assert(sizeof(kDebugViewKeys) / sizeof(kDebugViewKeys[0]) == static_cast<size_t>(renderer::DebugView::Count),
                  "DebugView를 추가하면 kDebugViewKeys에도 이름을 추가해야 한다");

    // 파일에 쓰는 RenderPath 이름. 순서는 RenderPath enum과 같다 (M18)
    static const char* kRenderPathKeys[] = { "Forward", "Deferred", "ForwardPlus" };
    static_assert(sizeof(kRenderPathKeys) / sizeof(kRenderPathKeys[0]) == static_cast<size_t>(renderer::RenderPath::Count),
                  "RenderPath를 추가하면 kRenderPathKeys에도 이름을 추가해야 한다");

    static bool ParseBool(const std::string& text, bool fallback)
    {
        if (text == "1")
        {
            return true;
        }
        if (text == "0")
        {
            return false;
        }
        return fallback;
    }

    RenderSettingsStore::RenderSettingsStore(const std::string& filePath)
        : m_filePath(filePath)
    {
    }

    void RenderSettingsStore::Load(renderer::RenderSettings& outSettings, float& outCameraFarPlane) const
    {
        std::ifstream file(m_filePath);
        if (!file.is_open())
        {
            core::Log::Info("렌더 설정 파일이 없어서 기본값을 씁니다: %s", m_filePath.c_str());
            return;
        }

        // 한 줄씩 "키=값"으로 나눠서 아는 키만 읽는다
        std::string line;
        while (std::getline(file, line))
        {
            size_t equal = line.find('=');
            if (equal == std::string::npos)
            {
                continue;
            }
            std::string key = line.substr(0, equal);
            std::string value = line.substr(equal + 1);

            if (key == "debugView")
            {
                for (int i = 0; i < static_cast<int>(renderer::DebugView::Count); ++i)
                {
                    if (value == kDebugViewKeys[i])
                    {
                        outSettings.debugView = static_cast<renderer::DebugView>(i);
                        break;
                    }
                }
            }
            else if (key == "renderPath")
            {
                for (int i = 0; i < static_cast<int>(renderer::RenderPath::Count); ++i)
                {
                    if (value == kRenderPathKeys[i])
                    {
                        outSettings.renderPath = static_cast<renderer::RenderPath>(i);
                        break;
                    }
                }
            }
            else if (key == "showLightTiles")
            {
                outSettings.showLightTiles = ParseBool(value, outSettings.showLightTiles);
            }
            else if (key == "frustumCulling")
            {
                outSettings.frustumCulling = ParseBool(value, outSettings.frustumCulling);
            }
            else if (key == "gpuCulling")
            {
                outSettings.gpuCulling = ParseBool(value, outSettings.gpuCulling);
            }
            else if (key == "instancing")
            {
                outSettings.instancing = ParseBool(value, outSettings.instancing);
            }
            else if (key == "skybox")
            {
                outSettings.skybox = ParseBool(value, outSettings.skybox);
            }
            else if (key == "ibl")
            {
                outSettings.ibl = ParseBool(value, outSettings.ibl);
            }
            else if (key == "iblIntensity")
            {
                // 숫자가 아니면 0이 된다. 범위는 Presenter가 자른다
                outSettings.iblIntensity = static_cast<float>(std::atof(value.c_str()));
            }
            else if (key == "fxaa")
            {
                outSettings.fxaa = ParseBool(value, outSettings.fxaa);
            }
            else if (key == "msaa")
            {
                outSettings.msaa = ParseBool(value, outSettings.msaa);
            }
            else if (key == "toneMapping")
            {
                outSettings.toneMapping = ParseBool(value, outSettings.toneMapping);
            }
            else if (key == "gammaCorrection")
            {
                outSettings.gammaCorrection = ParseBool(value, outSettings.gammaCorrection);
            }
            else if (key == "exposure")
            {
                // 숫자가 아니면 0(기본값)이 된다. 범위는 Presenter가 자른다
                outSettings.exposure = static_cast<float>(std::atof(value.c_str()));
            }
            else if (key == "parallax")
            {
                outSettings.parallax = ParseBool(value, outSettings.parallax);
            }
            else if (key == "parallaxScale")
            {
                // 숫자가 아니면 0이 된다. 범위는 Presenter가 자른다
                outSettings.parallaxScale = static_cast<float>(std::atof(value.c_str()));
            }
            else if (key == "normalMapping")
            {
                outSettings.normalMapping = ParseBool(value, outSettings.normalMapping);
            }
            else if (key == "pbr")
            {
                outSettings.pbr = ParseBool(value, outSettings.pbr);
            }
            else if (key == "ssao")
            {
                outSettings.ssao = ParseBool(value, outSettings.ssao);
            }
            else if (key == "ssaoRadius")
            {
                // 숫자가 아니면 0이 된다. 범위는 Presenter가 자른다
                outSettings.ssaoRadius = static_cast<float>(std::atof(value.c_str()));
            }
            else if (key == "ssaoIntensity")
            {
                outSettings.ssaoIntensity = static_cast<float>(std::atof(value.c_str()));
            }
            else if (key == "lightYaw")
            {
                // 숫자가 아니면 0이 된다. 범위는 Presenter가 자른다
                outSettings.lightYaw = static_cast<float>(std::atof(value.c_str()));
            }
            else if (key == "sunIntensity")
            {
                outSettings.sunIntensity = static_cast<float>(std::atof(value.c_str()));
            }
            else if (key == "lightPitch")
            {
                outSettings.lightPitch = static_cast<float>(std::atof(value.c_str()));
            }
            else if (key == "shadows")
            {
                outSettings.shadows = ParseBool(value, outSettings.shadows);
            }
            else if (key == "cascadedShadows")
            {
                outSettings.cascadedShadows = ParseBool(value, outSettings.cascadedShadows);
            }
            else if (key == "shadowDistance")
            {
                // 숫자가 아니면 0이 된다. 범위는 Presenter가 자른다
                outSettings.shadowDistance = static_cast<float>(std::atof(value.c_str()));
            }
            else if (key == "showCascades")
            {
                outSettings.showCascades = ParseBool(value, outSettings.showCascades);
            }
            else if (key == "tintedGlass")
            {
                outSettings.tintedGlass = ParseBool(value, outSettings.tintedGlass);
            }
            else if (key == "pointLights")
            {
                outSettings.pointLights = ParseBool(value, outSettings.pointLights);
            }
            else if (key == "lightIcons")
            {
                outSettings.lightIcons = ParseBool(value, outSettings.lightIcons);
            }
            else if (key == "alphaBlending")
            {
                outSettings.alphaBlending = ParseBool(value, outSettings.alphaBlending);
            }
            else if (key == "softShadows")
            {
                outSettings.softShadows = ParseBool(value, outSettings.softShadows);
            }
            else if (key == "shadowBias")
            {
                // 0도 올바른 값이라(acne 확인용) 음수만 무시한다. 숫자가 아니면 atof가 0을 돌려준다
                float bias = static_cast<float>(std::atof(value.c_str()));
                if (bias >= 0.0f)
                {
                    outSettings.shadowBias = bias;
                }
            }
            else if (key == "cameraFarPlane")
            {
                // 숫자가 아니면 atof가 0을 돌려준다. 0 이하는 무시하고 범위는 EditorCamera가 자른다
                float farPlane = static_cast<float>(std::atof(value.c_str()));
                if (farPlane > 0.0f)
                {
                    outCameraFarPlane = farPlane;
                }
            }
        }
        core::Log::Info("렌더 설정을 읽었습니다: %s", m_filePath.c_str());
    }

    void RenderSettingsStore::Save(const renderer::RenderSettings& settings, float cameraFarPlane) const
    {
        std::ofstream file(m_filePath);
        if (!file.is_open())
        {
            core::Log::Warn("렌더 설정을 저장하지 못했습니다: %s", m_filePath.c_str());
            return;
        }

        file << "debugView=" << kDebugViewKeys[static_cast<int>(settings.debugView)] << "\n";
        file << "renderPath=" << kRenderPathKeys[static_cast<int>(settings.renderPath)] << "\n";
        file << "showLightTiles=" << (settings.showLightTiles ? 1 : 0) << "\n";
        file << "frustumCulling=" << (settings.frustumCulling ? 1 : 0) << "\n";
        file << "instancing=" << (settings.instancing ? 1 : 0) << "\n";
        file << "gpuCulling=" << (settings.gpuCulling ? 1 : 0) << "\n";
        file << "skybox=" << (settings.skybox ? 1 : 0) << "\n";
        file << "ibl=" << (settings.ibl ? 1 : 0) << "\n";
        file << "iblIntensity=" << settings.iblIntensity << "\n";
        file << "fxaa=" << (settings.fxaa ? 1 : 0) << "\n";
        file << "msaa=" << (settings.msaa ? 1 : 0) << "\n";
        file << "toneMapping=" << (settings.toneMapping ? 1 : 0) << "\n";
        file << "exposure=" << settings.exposure << "\n";
        file << "gammaCorrection=" << (settings.gammaCorrection ? 1 : 0) << "\n";
        file << "normalMapping=" << (settings.normalMapping ? 1 : 0) << "\n";
        file << "parallax=" << (settings.parallax ? 1 : 0) << "\n";
        file << "parallaxScale=" << settings.parallaxScale << "\n";
        file << "pbr=" << (settings.pbr ? 1 : 0) << "\n";
        file << "ssao=" << (settings.ssao ? 1 : 0) << "\n";
        file << "ssaoRadius=" << settings.ssaoRadius << "\n";
        file << "ssaoIntensity=" << settings.ssaoIntensity << "\n";
        file << "lightYaw=" << settings.lightYaw << "\n";
        file << "lightPitch=" << settings.lightPitch << "\n";
        file << "sunIntensity=" << settings.sunIntensity << "\n";
        file << "shadows=" << (settings.shadows ? 1 : 0) << "\n";
        file << "softShadows=" << (settings.softShadows ? 1 : 0) << "\n";
        file << "pointLights=" << (settings.pointLights ? 1 : 0) << "\n";
        file << "lightIcons=" << (settings.lightIcons ? 1 : 0) << "\n";
        file << "alphaBlending=" << (settings.alphaBlending ? 1 : 0) << "\n";
        file << "tintedGlass=" << (settings.tintedGlass ? 1 : 0) << "\n";
        file << "cascadedShadows=" << (settings.cascadedShadows ? 1 : 0) << "\n";
        file << "shadowDistance=" << settings.shadowDistance << "\n";
        file << "showCascades=" << (settings.showCascades ? 1 : 0) << "\n";
        file << "shadowBias=" << settings.shadowBias << "\n";
        file << "cameraFarPlane=" << cameraFarPlane << "\n";
    }
}
