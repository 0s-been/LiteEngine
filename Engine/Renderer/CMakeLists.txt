# Renderer: IRenderer(공개) / DX12Renderer(비공개 구현)
# 의존: Core, Scene (외부: d3d12, dxgi, d3dcompiler, d3dx12 - 모두 비공개)
# [설계] DX12 라이브러리를 PRIVATE으로 연결해서, Renderer를 쓰는 쪽(Editor)에 d3dx12 include 경로가 퍼지지 않게 한다.
add_library(Renderer STATIC
    include/Renderer/Camera.h
    include/Renderer/IRenderer.h
    include/Renderer/RenderSettings.h
    include/Renderer/DX12/DX12Renderer.h

    src/CommandContext.h
    src/CommandContext.cpp
    src/DX12Common.h
    src/DX12Common.cpp
    src/DX12Device.h
    src/DX12Device.cpp
    src/DX12Renderer.cpp
    src/DebugViewPass.h
    src/DebugViewPass.cpp
    src/DeferredReleaseQueue.h
    src/DeferredReleaseQueue.cpp
    src/DescriptorAllocator.h
    src/DescriptorAllocator.cpp
    src/GpuResource.h
    src/FrameConstants.h
    src/FrameConstants.cpp
    src/FrameContext.h
    src/GpuResource.cpp
    src/IblPass.h
    src/IblPass.cpp
    src/MeshBufferCache.h
    src/MeshBufferCache.cpp
    src/NormalDepthPass.h
    src/NormalDepthPass.cpp
    src/GBufferPass.h
    src/GBufferPass.cpp
    src/GpuTimer.h
    src/GpuTimer.cpp
    src/LightCullingPass.h
    src/LightCullingPass.cpp
    src/RenderTexture.h
    src/RenderTexture.cpp
    src/SsaoPass.h
    src/SsaoPass.cpp
    src/FxaaPass.h
    src/FxaaPass.cpp
    src/GpuCullingPass.h
    src/GpuCullingPass.cpp
    src/ShadowCascades.h
    src/ShadowCascades.cpp
    src/ShadowMapPass.h
    src/ShadowMapPass.cpp
    src/SkyboxPass.h
    src/SrgbAverage.h
    src/SrgbAverage.cpp
    src/SkyboxPass.cpp
    src/SceneDrawing.h
    src/SceneDrawing.cpp
    src/ScenePipeline.h
    src/ScenePipeline.cpp
    src/SceneViewTarget.h
    src/SceneViewTarget.cpp
    src/ShaderCompiler.h
    src/ShaderCompiler.cpp
    src/ShaderConstants.h
    src/SwapChain.h
    src/TextureCache.h
    src/TextureCache.cpp
    src/TextureLoader.h
    src/TextureLoader.cpp
    src/ToneMapPass.h
    src/ToneMapPass.cpp
    src/SwapChain.cpp
)
target_include_directories(Renderer
    PUBLIC include
    PRIVATE src
)
# dxguid: 누수 보고(ReportLiveObjects)에 쓰는 DXGI_DEBUG_ALL GUID가 들어 있다
# windowscodecs, ole32: 노멀맵 PNG를 읽는 WIC (TextureLoader)
target_link_libraries(Renderer
    PUBLIC Core Scene
    PRIVATE d3d12 dxgi dxguid d3dcompiler d3dx12 windowscodecs ole32
)
le_set_module_options(Renderer)
set_target_properties(Renderer PROPERTIES FOLDER "Engine")
