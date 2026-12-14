//
// Created by peter on 18.02.2021.
//
#include "frame_info.h"
#include <ipc/MemoryReader.h>
#include <string>
#include <DebugUtils/DebugLogger.h>

namespace rh::rw::engine
{

FrameState FrameState::Deserialize( MemoryReader &reader )
{
    FrameState state{};
    auto mark = [&reader]( const char *name )
    { debug::DebugLogger::Log( std::string( "DS: " ) + name +
                               " pos=" + std::to_string( reader.Pos() ) ); };
    mark( "start" );
    state.ImGuiInput    = reader.Read<ImGuiInputState>();   mark( "imgui" );
    state.Viewport      = reader.Read<MainViewportState>(); mark( "viewport" );
    state.Sky           = reader.Read<SkyState>();          mark( "sky" );
    state.Lights        = AnalyticLightsState::Deserialize( reader ); mark( "lights" );
    state.Im2D          = Im2DRenderState::Deserialize( reader );     mark( "im2d" );
    state.Im3D          = Im3DRenderState::Deserialize( reader );     mark( "im3d" );
    state.MeshInstances = MeshInstanceState::Deserialize( reader );   mark( "mesh" );
    state.SkinInstances = SkinInstanceState::Deserialize( reader );   mark( "skin" );
    return state;
}
} // namespace rh::rw::engine