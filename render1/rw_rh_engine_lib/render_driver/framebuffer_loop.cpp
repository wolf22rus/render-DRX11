//
// Created by peter on 16.02.2021.
//

#include "framebuffer_loop.h"
#include "frame_renderer.h"

#include <Engine/Common/ISwapchain.h>
#include <DebugUtils/DebugLogger.h>
static int g_flCount = 0;

namespace rh::rw::engine
{

FramebufferLoop::FramebufferLoop( const FramebufferLoopCreateInfo &info )
    : Device( info.Device ), Window( info.Window ), Renderer( info.Renderer ),
      FramebufferState( info.Device )
{
}

void FramebufferLoop::Run( const FrameState &frame_state )
{
    debug::DebugLogger::Log( "FL: Run #" + std::to_string( ++g_flCount ) );
    debug::DebugLogger::Log( "FL: A - before GetSwapchain" );
    auto [swap_chain, resize] = Window.GetSwapchain();
    debug::DebugLogger::Log( "FL: B - got swapchain, resize=" +
                             std::to_string( resize ? 1 : 0 ) );

    // Handle window change
    if ( resize )
        Renderer.OnResize( Window.GetWindowParams() );

    // Acquire display image
    debug::DebugLogger::Log( "FL: C - before CurrentFrameResources" );
    auto &frame_res = FramebufferState.CurrentFrameResources();
    debug::DebugLogger::Log( "FL: D - before GetAvailableFrame" );
    auto  frame     = swap_chain->GetAvailableFrame( frame_res.mImageAquire );
    debug::DebugLogger::Log( "FL: E - got frame" );

    // Record scene to command buffer
    debug::DebugLogger::Log( "FL: F - before Renderer.Render" );
    auto dispatch = Renderer.Render( frame_state, frame_res.mCmdBuffer, frame );
    debug::DebugLogger::Log( "FL: G - after Renderer.Render" );
    auto to_signal = !dispatch.empty() ? dispatch.back().mToSignalDep : nullptr;
    dispatch.push_back( { frame_res.mCmdBuffer,
                          { frame_res.mImageAquire },
                          frame_res.mRenderExecute } );
    if ( to_signal )
        dispatch.back().mWaitForDep.push_back( to_signal );

    debug::DebugLogger::Log( "FL: dispatch size=" + std::to_string( dispatch.size() ) );
    // Send to GPU
    Device.DispatchToGPU( dispatch );

    frame_res.mBufferIsRecorded = true;

    // Release frame
    debug::DebugLogger::Log( "FL: Present" );
    swap_chain->Present( frame.mImageId, frame_res.mRenderExecute );

    // TODO: Allow non-blocking execution
    // Wait for cmd buffer
    Device.Wait( { frame_res.mCmdBuffer->ExecutionFinishedPrimitive() } );

    FramebufferState.NextFrame();
}
} // namespace rh::rw::engine
