#pragma once

#include "DX12Common.h"
#include "GpuResource.h"

#include "Scene/Material.h"

#include <string>
#include <vector>

namespace le::renderer
{
    class DX12Device;
    class DescriptorAllocator;
    class DeferredReleaseQueue;

    // 표면 텍스처(노멀맵, 알베도)를 들고 있는다. scene::NormalMap / AlbedoMap 번호 → 파일 이름은 여기서 정한다.
    // 노멀맵의 알파 채널은 높이다 (M14 시차 매핑).
    // [설계] Scene은 노멀맵 번호와 이름만 알고, 파일과 GPU 텍스처는 이 클래스만 안다. (Scene은 그래픽스를 모른다)
    // [설계] 노멀맵이 없는 오브젝트(None)에도 "평평한 노멀" 1 x 1 텍스처를 넣어 둔다.
    //        그러면 셰이더 테이블(t3)이 항상 채워져 있어서 오브젝트마다 "바인딩할까 말까"를 따지지 않아도 된다.
    //        알베도도 같다. None이면 흰색 1 x 1 (흰색 x baseColor = baseColor).
    // 텍스처는 처음 그리는 프레임에 한 번에 다 올린다 (몇 장 안 되고, 그리기 도중에 복사 명령이 섞이지 않게)
    class TextureCache
    {
    public:
        TextureCache(DX12Device& device, DescriptorAllocator& srvAllocator, DeferredReleaseQueue& deferredRelease);

        TextureCache(const TextureCache&) = delete;
        TextureCache& operator=(const TextureCache&) = delete;

        // textureDirectory: normal_*.png, albedo_*.png가 있는 폴더 (끝에 \ 포함)
        void Init(const std::wstring& textureDirectory);
        void Shutdown();

        // 아직 안 올린 텍스처를 올린다 (복사 명령이 이 커맨드 리스트에 기록된다). 두 번째부터는 아무것도 안 한다
        void UploadIfNeeded(ID3D12GraphicsCommandList* commandList);

        // 노멀맵 SRV. 파일을 못 읽은 것은 평평한 노멀맵으로 대신한다
        D3D12_GPU_DESCRIPTOR_HANDLE GetNormalMapSrv(scene::NormalMap normalMap) const;
        // 알베도 SRV. 파일을 못 읽은 것은 흰색으로 대신한다
        D3D12_GPU_DESCRIPTOR_HANDLE GetAlbedoMapSrv(scene::AlbedoMap albedoMap) const;

    private:
        struct Texture
        {
            GpuResource resource;
            uint32_t srvIndex = 0;
            bool hasSrv = false;
        };

        // RGBA 8비트 픽셀로 밉맵 체인을 만들어 GPU 텍스처를 만든다
        // isNormalMap: true면 밉맵을 노멀 평균(정규화)으로, false면 색 평균으로 만든다
        bool CreateTexture(ID3D12GraphicsCommandList* commandList, uint32_t width, uint32_t height,
                           const std::vector<uint8_t>& pixels, const wchar_t* name, bool isNormalMap,
                           Texture& outTexture);
        // 1 x 1 단색 텍스처 (None 자리)
        bool CreateSolidTexture(ID3D12GraphicsCommandList* commandList, uint8_t r, uint8_t g, uint8_t b, uint8_t a,
                                const wchar_t* name, Texture& outTexture);
        void ReleaseTexture(Texture& texture);

        DX12Device& m_device;
        DescriptorAllocator& m_srvAllocator;
        DeferredReleaseQueue& m_deferredRelease;
        std::wstring m_textureDirectory;
        bool m_uploaded;

        // 번호는 scene::NormalMap과 같다. 0번(None)은 평평한 노멀 1 x 1
        Texture m_normalMaps[static_cast<int>(scene::NormalMap::Count)];
        // 번호는 scene::AlbedoMap과 같다. 0번(None)은 흰색 1 x 1
        Texture m_albedoMaps[static_cast<int>(scene::AlbedoMap::Count)];
    };
}
