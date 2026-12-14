//
// D3D11FrameRenderer — минимальный D3D11 frame renderer для gtaRenderHook
// ----------------------------------------------------------------------------
//  Заменяет RayTracingRenderer (Vulkan RT) на базовый пайплайн через
//  абстрактный IDeviceState: Im2D (меню/HUD) + Im3D (эффекты).
//  Не грузит Vulkan .comp/.rgen/.rchit шейдеры.
//

#include "D3D11FrameRenderer.h"

#include <DebugUtils/DebugLogger.h>
#include <Engine/Common/IBuffer.h>
#include <Engine/Common/ICommandBuffer.h>
#include <Engine/Common/IDeviceState.h>
#include <Engine/Common/IFrameBuffer.h>
#include <Engine/Common/IImageBuffer.h>
#include <Engine/Common/IImageView.h>
#include <Engine/Common/IRenderPass.h>
#include <Engine/Common/ISwapchain.h>
#include <Engine/Common/ScopedPtr.h>

#include <data_desc/frame_info.h>
#include <render_client/im2d_state_recorder.h>
#include <render_client/im3d_state_recorder.h>
#include <rw_engine/rh_backend/im2d_renderer.h>
#include <rw_engine/rh_backend/im3d_renderer.h>
#include <rw_engine/system_funcs/rw_device_system_globals.h>
#include <rendering_loop/ray_tracing/CameraDescription.h>
#include <render_driver/gpu_resources/resource_mgr.h>

namespace rh::rw::engine
{

D3D11FrameRenderer::D3D11FrameRenderer( const RendererBase &info )
    : Device( info.Device ), Window( info.Window ), Resources( info.Resources )
{
    rh::debug::DebugLogger::Log( "D3D11FrameRenderer: created" );
    for ( auto &fb : mFramebufferCache )
        fb = nullptr;
}

D3D11FrameRenderer::~D3D11FrameRenderer()
{
    rh::debug::DebugLogger::Log( "D3D11FrameRenderer: destroyed" );

    for ( auto &fb : mFramebufferCache )
    {
        delete fb;
        fb = nullptr;
    }

    mForwardPass   = nullptr;
    mDepthBufferView = nullptr;
    mDepthBuffer   = nullptr;

    mIm2D = nullptr;
    mIm3D = nullptr;
}

void D3D11FrameRenderer::OnResize( const rh::engine::WindowParams &window )
{
    rh::debug::DebugLogger::Log(
        "D3D11FrameRenderer::OnResize " + std::to_string( window.mWidth ) +
        "x" + std::to_string( window.mHeight ) );

    for ( auto &fb : mFramebufferCache )
    {
        delete fb;
        fb = nullptr;
    }

    mDepthBufferView = nullptr;
    mDepthBuffer     = nullptr;
}

rh::engine::IRenderPass *
D3D11FrameRenderer::GetForwardPass( rh::engine::ImageBufferFormat fmt )
{
    using namespace rh::engine;
    if ( mForwardPass != nullptr )
        return mForwardPass;

    mForwardPass = Device.CreateRenderPass( RenderPassCreateParams{
        .mAttachments =
            {
                { .mFormat     = fmt,
                  .mDestLayout = ImageLayout::PresentSrc },
                { .mFormat     = ImageBufferFormat::D24S8,
                  .mDestLayout = ImageLayout::DepthStencilReadOnly },
            },
        .mSubpasses = {
            { .mBindPoint              = PipelineBindPoint::Graphics,
              .mColorAttachments       = { { .mReqLayout =
                                                 ImageLayout::ColorAttachment,
                                             .mAttachmentId = 0 } },
              .mDepthStencilAttachment = AttachmentRef{
                  .mReqLayout    = ImageLayout::DepthStencilAttachment,
                  .mAttachmentId = 1 } } } } );

    rh::debug::DebugLogger::Log( "D3D11FrameRenderer: forward pass created" );
    return mForwardPass;
}

rh::engine::IFrameBuffer *D3D11FrameRenderer::GetFrameBuffer(
    const rh::engine::SwapchainFrame &frame, rh::engine::IRenderPass *pass )
{
    using namespace rh::engine;

    if ( frame.mImageId >= kFbCacheSize )
    {
        rh::debug::DebugLogger::Error(
            "D3D11FrameRenderer: frame image id out of cache range" );
        return nullptr;
    }

    auto &fb = mFramebufferCache[frame.mImageId];
    if ( fb != nullptr )
        return fb;

    // Depth buffer (пересоздаём при смене размера)
    if ( mDepthBuffer == nullptr || mDepthWidth != frame.mWidth ||
         mDepthHeight != frame.mHeight )
    {
        mDepthBufferView = nullptr;
        mDepthBuffer     = nullptr;

        rh::debug::DebugLogger::Log( "FB: before CreateImageBuffer D24S8" );
        ImageBufferCreateParams ds{};
        ds.mHeight    = frame.mHeight;
        ds.mWidth     = frame.mWidth;
        ds.mFormat    = ImageBufferFormat::D24S8;
        ds.mUsage     = ImageBufferUsage::DepthStencilAttachment;
        ds.mDimension = ImageDimensions::d2D;
        mDepthBuffer  = Device.CreateImageBuffer( ds );
        rh::debug::DebugLogger::Log( "FB: after CreateImageBuffer" );

        rh::debug::DebugLogger::Log( "FB: before CreateImageView" );
        ImageViewCreateInfo dsView{};
        dsView.mBuffer  = mDepthBuffer;
        dsView.mFormat  = ImageBufferFormat::D24S8;
        dsView.mUsage   = ImageViewUsage::DepthStencilTarget;
        mDepthBufferView = Device.CreateImageView( dsView );
        rh::debug::DebugLogger::Log( "FB: after CreateImageView" );

        mDepthWidth  = frame.mWidth;
        mDepthHeight = frame.mHeight;
    }

    if ( mDepthBufferView == nullptr )
        return nullptr;

    rh::debug::DebugLogger::Log( "FB: before CreateFrameBuffer" );
    // FIX: ArrayProxy из initializer_list держал указатель на временный
    // массив, который умирал до копирования в D3D11Framebuffer -> AV.
    static thread_local std::array<IImageView *, 2> s_fbViews{};
    s_fbViews[0] = frame.mImageView;
    s_fbViews[1] = mDepthBufferView;

    FrameBufferCreateParams fb_params{};
    fb_params.width      = frame.mWidth;
    fb_params.height     = frame.mHeight;
    fb_params.imageViews = ArrayProxy<IImageView *>( s_fbViews );
    fb_params.renderPass = pass;

    fb = Device.CreateFrameBuffer( fb_params );
    rh::debug::DebugLogger::Log( "FB: after CreateFrameBuffer" );

    rh::debug::DebugLogger::Log(
        "D3D11FrameRenderer: framebuffer #" +
        std::to_string( frame.mImageId ) + " " +
        std::to_string( frame.mWidth ) + "x" +
        std::to_string( frame.mHeight ) );

    return fb;
}

std::vector<rh::engine::CommandBufferSubmitInfo>
D3D11FrameRenderer::Render( const FrameState &scene,
                            rh::engine::ICommandBuffer *dest,
                            const rh::engine::SwapchainFrame &frame )
{
    using namespace rh::engine;

    std::vector<CommandBufferSubmitInfo> dispatch{};

    if ( dest == nullptr || frame.mImageView == nullptr )
        return dispatch;

    auto *pass = GetForwardPass( frame.mImageFormat );
    if ( pass == nullptr )
        return dispatch;
    mSwapchainFormat = frame.mImageFormat;

    auto *fb = GetFrameBuffer( frame, pass );
    if ( fb == nullptr )
        return dispatch;

    // Im2D/Im3D создаются лениво, как в RayTracingRenderer
    // FIX: Im2DRenderer/Im3DRenderer вызывают cdsec->GetSetLayout() в
    // конструкторе. nullptr -> падение ("vector too long" из ArrayProxy).
    if ( mCameraDesc == nullptr )
        mCameraDesc = new CameraDescription(
            RendererBase{ Device, Window, Resources } );
    // FIX: флаг ставится ДО создания и снимается ПОСЛЕ — так видно, что
    // конструктор упал (SEH на /EHsc не ловится try/catch), и повторных
    // попыток new на каждом кадре (утечка до 357 MB) не будет.
    if ( mIm2D == nullptr && !mIm2DInitFailed )
    {
        mIm2DInitFailed = true;
        rh::debug::DebugLogger::Log( "D3D11FrameRenderer: creating Im2DRenderer" );
        mIm2D = new Im2DRenderer( Device, Resources.GetRasterPool(),
                                  mCameraDesc, pass );
        mIm2DInitFailed = false;
        rh::debug::DebugLogger::Log( "D3D11FrameRenderer: Im2DRenderer OK" );
    }
    if ( mIm3D == nullptr && !mIm3DInitFailed )
    {
        mIm3DInitFailed = true;
        rh::debug::DebugLogger::Log( "D3D11FrameRenderer: creating Im3DRenderer" );
        mIm3D = new Im3DRenderer( Device, Resources.GetRasterPool(),
                                  mCameraDesc, pass );
        mIm3DInitFailed = false;
        rh::debug::DebugLogger::Log( "D3D11FrameRenderer: Im3DRenderer OK" );
    }

    rh::debug::DebugLogger::Log( "R: BeginRecord" );
    // FIX: CameraDescription::Update обязателен — без него camera-UBO остаётся
    // неинициализированным. ВАЖНО: Update разыменовывает state.Viewport->Camera
    // без проверки, поэтому scene.Viewport проверяем здесь.
    if ( mCameraDesc != nullptr && scene.Viewport != nullptr )
        mCameraDesc->Update( scene );

    dest->BeginRecord();

    dest->SetViewports( 0, { ViewPort{ .width    = static_cast<float>( frame.mWidth ),
                                       .height   = static_cast<float>( frame.mHeight ),
                                       .maxDepth = 1.0f } } );
    dest->SetScissors( 0, { Scissor{ 0, 0, frame.mWidth, frame.mHeight } } );

    ClearValue clears[2] = { ClearValue( ClearColor{ 30, 36, 46, 255 } ),
                             ClearValue( ClearDepthStencil{ 1.0f, 0 } ) };

    RenderPassBeginInfo rp_begin{};
    rp_begin.m_pRenderPass  = pass;
    rp_begin.m_pFrameBuffer = fb;
    rp_begin.m_aClearValues = ArrayProxy<ClearValue>( &clears[0], 2 );
    rh::debug::DebugLogger::Log( "R: BeginRenderPass" );
    dest->BeginRenderPass( rp_begin );
    rh::debug::DebugLogger::Log( "R: BeginRenderPass done" );

    // --- Im2D: меню, загрузочный экран, HUD
    rh::debug::DebugLogger::Log(
        "R: Im2D idx=" + std::to_string( scene.Im2D.IndexBuffer.Size() ) +
        " vtx=" + std::to_string( scene.Im2D.VertexBuffer.Size() ) +
        " dc=" + std::to_string( scene.Im2D.DrawCalls.Size() ) +
        " | Im3D vtx=" + std::to_string( scene.Im3D.VertexBuffer.Size() ) +
        " dc=" + std::to_string( scene.Im3D.DrawCalls.Size() ) );
    if ( mIm2D != nullptr && scene.Im2D.DrawCalls.Size() > 0 )
    {
        rh::debug::DebugLogger::Log( "R: Im2D Render enter" );
        mIm2D->Render( scene.Im2D, dest );
        rh::debug::DebugLogger::Log( "R: Im2D Render done" );
    }

    // --- Im3D: частицы, эффекты, свет
    if ( mIm3D != nullptr && scene.Im3D.DrawCalls.Size() > 0 )
    {
        rh::debug::DebugLogger::Log( "R: Im3D Render enter" );
        mIm3D->Render( scene.Im3D, dest );
        rh::debug::DebugLogger::Log( "R: Im3D Render done" );
    }

    rh::debug::DebugLogger::Log( "R: EndRenderPass" );
    dest->EndRenderPass();
    rh::debug::DebugLogger::Log( "R: EndRecord" );
    dest->EndRecord();

    // После рендера сбрасываем накопленные состояния
    if ( mIm2D != nullptr )
        mIm2D->Reset();
    if ( mIm3D != nullptr )
        mIm3D->Reset();

    return dispatch;
}



} // namespace rh::rw::engine
