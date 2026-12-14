//
// D3D11FrameRenderer — минимальный D3D11 frame renderer для gtaRenderHook
// ----------------------------------------------------------------------------
//  Заменяет RayTracingRenderer (Vulkan RT) на базовый D3D11 пайплайн:
//    - Im2D (меню, HUD, загрузочный экран)
//    - Im3D (частицы, эффекты)
//    - mesh (мир) — через MeshRenderingBackend
//  Не использует Vulkan/.comp/.rgen/.rchit шейдеры.
//

#pragma once

#include "render_driver/frame_renderer.h"

#include <Engine/Common/IShader.h>
#include <Engine/Common/ScopedPtr.h>
#include <Engine/Common/IBuffer.h>
#include <Engine/Common/IRenderPass.h>
#include <Engine/Common/IImageView.h>
#include <Engine/Common/IImageBuffer.h>
#include <Engine/Common/IFrameBuffer.h>
#include <Engine/Common/ICommandBuffer.h>
#include <Engine/Common/ISwapchain.h>

#include <cstdint>
#include <vector>

namespace rh::rw::engine
{
class Im2DRenderer;
class Im3DRenderer;
class MeshRenderingBackend;
class EngineResourceHolder;
class CameraDescription;
struct FrameState;
struct RasterData;
} // namespace rh::rw::engine

namespace rh::rw::engine
{

class D3D11FrameRenderer : public IFrameRenderer
{
  public:
    explicit D3D11FrameRenderer( const RendererBase &info );
    ~D3D11FrameRenderer() override;

    void OnResize( const rh::engine::WindowParams &window ) override;

    std::vector<rh::engine::CommandBufferSubmitInfo>
    Render( const FrameState &scene, rh::engine::ICommandBuffer *dest,
            const rh::engine::SwapchainFrame &frame ) override;

  private:
    rh::engine::IRenderPass *GetForwardPass(
        rh::engine::ImageBufferFormat swapchain_fmt );

    rh::engine::IFrameBuffer *
    GetFrameBuffer( const rh::engine::SwapchainFrame &frame,
                    rh::engine::IRenderPass          *pass );

    rh::engine::IDeviceState &Device;
    rh::engine::IWindow      &Window;
    EngineResourceHolder     &Resources;

    // Depth buffer
    rh::engine::ScopedPointer<rh::engine::IImageBuffer> mDepthBuffer;
    rh::engine::ScopedPointer<rh::engine::IImageView>   mDepthBufferView;

    // Render pass
    rh::engine::ScopedPointer<rh::engine::IRenderPass> mForwardPass;

    // Framebuffer cache (по числу swapchain frames)
    static constexpr uint32_t kFbCacheSize = 8;
    rh::engine::IFrameBuffer *mFramebufferCache[kFbCacheSize]{};

    // 2D/3D рендереры (они уже работают через IDeviceState)
    rh::engine::ScopedPointer<Im2DRenderer> mIm2D;
    rh::engine::ScopedPointer<Im3DRenderer> mIm3D;
    rh::engine::ScopedPointer<CameraDescription> mCameraDesc;
    bool                                         mIm2DInitFailed = false;
    bool                                         mIm3DInitFailed = false;

    rh::engine::ImageBufferFormat mSwapchainFormat{};
    bool                          mInitialized = false;
    uint32_t                      mDepthWidth  = 0;
    uint32_t                      mDepthHeight = 0;
};

} // namespace rh::rw::engine
