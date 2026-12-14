//
// Created by peter on 07.01.2021.
//

#include "raster_lock_cmd.h"
#include <vector>
#include "rw_device_system_globals.h"

#include <render_client/render_client.h>
#include <render_driver/gpu_resources/resource_mgr.h>
#include <render_driver/render_driver.h>
#include <rw_engine/rh_backend/raster_backend.h>

#include <Engine/Common/IDeviceState.h>
#include <Engine/Common/ScopedPtr.h>

namespace rh::rw::engine
{

RasterLockResult RasterLockCmdImpl::Invoke( const RasterLockParams &params )
{
    auto &           task_queue = gRenderClient->GetTaskQueue();
    RasterLockResult result{};

    task_queue.ExecuteTask(
        SharedMemoryTaskType::RASTER_LOCK,
        [params]( MemoryWriter &&writer ) { writer.Write( &params ); },
        [&result, &params]( MemoryReader &&memory_reader ) {
            // deserialize
            result = { *memory_reader.Read<RasterLockResultData>() };
            if ( params.mImageId != BackendRasterPlugin::NullRasterId )
                result.mData = memory_reader.Read<uint8_t>(
                    result.mLockDataHeight * result.mLockDataStride );
        } );
    return result;
}

void RasterLockCallback( void *memory )
{
    // FIX: D3D11-Р±СЌРєРµРЅРґ РЅРµ СЂРµР°Р»РёР·СѓРµС‚ CopyImageToBuffer (TODO РІ
    // D3D11CommandBuffer.cpp), Р° Lock/Memcpy РЅР° staging-Р±СѓС„РµСЂРµ
    // РїРѕРґРІРµС€РёРІР°Р» TaskLoop РґСЂР°Р№РІРµСЂР° (STALL РЅР° RASTER_LOCK).
    // Р’РѕР·РІСЂР°С‰Р°РµРј РІР°Р»РёРґРЅС‹Р№ СЂРµР·СѓР»СЊС‚Р°С‚ СЃ РЅСѓР»РµРІС‹РјРё РїРёРєСЃРµР»СЏРјРё.
    using namespace rh::engine;

    MemoryReader reader( memory );
    MemoryWriter writer( memory );

    RasterLockParams params = *reader.Read<RasterLockParams>();
    rh::debug::DebugLogger::Log(
        "RasterLock id=" + std::to_string( params.mImageId ) +
        " w=" + std::to_string( params.mWidth ) +
        " h=" + std::to_string( params.mHeight ) +
        " mip=" + std::to_string( params.mMipLevel ) );

    RasterLockResultData result{};
    result.mLockDataStride = 4 * params.mWidth;
    result.mLockDataHeight = params.mHeight;
    writer.Write( &result );

    const size_t bytes = static_cast<size_t>( result.mLockDataStride ) *
                         static_cast<size_t>( result.mLockDataHeight );
    if ( bytes > 0 )
    {
        std::vector<uint8_t> zeros( bytes, 0 );
        writer.Write( zeros.data(), bytes );
    }
}

void RasterLockCmdImpl::RegisterCallHandler( SharedMemoryTaskQueue &task_queue )
{
    task_queue.RegisterTask(
        SharedMemoryTaskType::RASTER_LOCK,
        std::make_unique<SharedMemoryTask>( RasterLockCallback ) );
}

} // namespace rh::rw::engine
