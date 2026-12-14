//
// Created by peter on 12.02.2021.
//

#include "render_scene_cmd.h"
#include "rw_device_system_globals.h"
#include <Engine/Common/IDeviceState.h>
#include <Engine/Common/ISwapchain.h>
#include <string>
#include <data_desc/frame_info.h>
#include <ipc/shared_memory_queue_client.h>
#include <render_client/imgui_state_recorder.h>
#include <render_client/render_client.h>
#include <render_driver/gpu_resources/resource_mgr.h>
#include <render_driver/render_driver.h>

namespace rh::rw::engine
{

RenderSceneCmd::RenderSceneCmd( SharedMemoryTaskQueue &task_queue )
    : TaskQueue( task_queue )
{
}

void WriteChainBlock( MemoryWriter &                          writer,
                      std::function<void( MemoryWriter & )> &&serialize )
{
    // reserve next block ptr
    auto &next_block_offset = writer.Current<uint64_t>();
    writer.Skip( sizeof( uint64_t ) );
    // store current address
    auto start_pos = writer.Pos();
    // Serialize
    serialize( writer );
    // store next block offset
    next_block_offset = writer.Pos() - start_pos;
}

template <typename deserialize, typename T>
T ReadChainBlock( MemoryReader &reader )
{
    auto next_block_offset = *reader.Read<uint64_t>();
    return deserialize( reader );
}

void SerializeDrawCalls( MemoryWriter &&writer )
{
    rh::debug::DebugLogger::Log( "SerializeDrawCalls: ENTER" );
    auto &state = gRenderClient->RenderState;

    writer.Write( &state.ImGuiInputState );   rh::debug::DebugLogger::Log( "SDC: 1 imgui" );
    writer.Write( &state.ViewportState );     rh::debug::DebugLogger::Log( "SDC: 2 viewport" );
    writer.Write( &state.SkyState );          rh::debug::DebugLogger::Log( "SDC: 3 sky" );
    state.Lights.Serialize( writer );         rh::debug::DebugLogger::Log( "SDC: 4 lights" );
    state.Im2D.Serialize( writer );           rh::debug::DebugLogger::Log( "SDC: 5 im2d" );
    state.Im3D.Serialize( writer );           rh::debug::DebugLogger::Log( "SDC: 6 im3d" );
    state.MeshDrawCalls.Serialize( writer );  rh::debug::DebugLogger::Log( "SDC: 7 mesh" );
    state.SkinMeshDrawCalls.Serialize( writer ); rh::debug::DebugLogger::Log( "SDC: 8 skin" );
}

bool RenderSceneCmd::Invoke()
{

    rh::debug::DebugLogger::Log( "RenderSceneCmd: Invoke begin" );
    auto &      state          = gRenderClient->RenderState;
    static auto key_ctrl_state = 0;
    bool        was_paused     = false;

    /// Debug Pause Loop, allows to stop execution for a moment and change some
    /// values
    do
    {
        UpdateStateClient( state.ImGuiInputState );

        // TODO: Replace with something more flexible
        key_ctrl_state += ( state.ImGuiInputState.KeyAlt &&
                            state.ImGuiInputState.KeysDown['1'] )
                              ? 1
                              : -1;
        if ( key_ctrl_state > 3 )
            state.ImGuiInputState.EnablePause =
                !state.ImGuiInputState.EnablePause;
        if ( key_ctrl_state < 0 )
            key_ctrl_state = 0;

        rh::debug::DebugLogger::Log( "RenderSceneCmd: about to serialize" );
    rh::debug::DebugLogger::Log( "RenderSceneCmd: sending RENDER" );
        TaskQueue.ExecuteTask( SharedMemoryTaskType::RENDER,
                               SerializeDrawCalls );
        rh::debug::DebugLogger::Log( "RenderSceneCmd: RENDER returned" );
        if ( state.ImGuiInputState.EnablePause )
        {
            MSG msg;

            // Read pending messages
            while (
                PeekMessageA( &msg, nullptr, 0, 0, PM_NOYIELD | PM_REMOVE ) )
            {
                TranslateMessage( &msg );
                DispatchMessageA( &msg );
            }

            // Show cursor on pause
            {
                auto result = ::ShowCursor( true );
                while ( result < 0 )
                    result = ::ShowCursor( true );
            }
            was_paused = true;
        }

    } while ( state.ImGuiInputState.EnablePause );

    // Hide cursor if game was paused
    if ( was_paused )
    {
        {
            auto result = ::ShowCursor( false );
            while ( result >= 0 )
                result = ::ShowCursor( false );
        }
    }
    gRenderClient->RenderState.Im2D.Flush();
    gRenderClient->RenderState.Im3D.Flush();
    gRenderClient->RenderState.MeshDrawCalls.Flush();
    gRenderClient->RenderState.SkinMeshDrawCalls.Flush();
    gRenderClient->RenderState.Lights.Flush();
    return true;
}

void Render( rh::engine::IWindow &window, rh::engine::IDeviceState &device,
             const FrameState &state )
{
}

void RenderSceneTaskImpl( void *memory )
{
    using namespace rh::engine;
    rh::debug::DebugLogger::Log( "RenderSceneTaskImpl: ENTER" );
    assert( gRenderDriver );
    auto &driver = *gRenderDriver;

    // FIX: ограничиваем чтение реальным размером shared memory (32 MB).
    // Без лимита повреждённый count давал "vector too long" и падал драйвер.
    MemoryReader reader( memory, 32ull * 1024ull * 1024ull );
    FrameState   state = FrameState::Deserialize( reader );

    if ( reader.Overflowed() )
    {
        rh::debug::DebugLogger::Error(
            "RenderSceneTaskImpl: deserialize overflowed, skip frame" );
        return;
    }

    driver.DrawFrame( state );
}

void RenderSceneCmd::RegisterCallHandler( SharedMemoryTaskQueue &task_queue )
{
    task_queue.RegisterTask(
        SharedMemoryTaskType::RENDER,
        std::make_unique<SharedMemoryTask>( RenderSceneTaskImpl ) );
}

} // namespace rh::rw::engine