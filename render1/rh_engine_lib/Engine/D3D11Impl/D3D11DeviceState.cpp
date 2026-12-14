#include "D3D11DeviceState.h"
#include "D3D11PipelineLayout.h"
#include <Engine/EngineConfigBlock.h>
#include <string>
#include "D3D11Buffer.h"
#include "D3D11CommandBuffer.h"
#include "D3D11Common.h"
#include "D3D11DescriptorSet.h"
#include "D3D11DescriptorSetAllocator.h"
#include "D3D11DescriptorSetLayout.h"
#include "D3D11Framebuffer.h"
#include "D3D11ImageBuffer.h"
#include "D3D11ImageView.h"
#include "D3D11Pipeline.h"
#include "D3D11RenderPass.h"
#include "D3D11Sampler.h"
#include "D3D11Shader.h"
#include "D3D11Window.h"
#include <Engine/Definitions.h>
#include <cassert>
#include <d3d11.h>
#include <dxgi1_6.h>

#include <wrl/client.h>

namespace rh::engine
{
bool IsHdrAvailableForOutput( Microsoft::WRL::ComPtr<IDXGIOutput> output )
{
    using namespace Microsoft::WRL;

    ComPtr<IDXGIOutput6> output6;

    if ( SUCCEEDED( output.As( &output6 ) ) )
    {
        DXGI_OUTPUT_DESC1 extendedDesc;
        if ( SUCCEEDED( output6->GetDesc1( &extendedDesc ) ) )
        {
            // Check if current operating mode is active HDR10
            if ( extendedDesc.ColorSpace ==
                 DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 )
            {
                return true;
            }
        }
    }
    return false;
}

D3D11DeviceState::D3D11DeviceState()
{
    m_driverType     = D3D_DRIVER_TYPE_NULL;
    m_featureLevel   = D3D_FEATURE_LEVEL_11_0;
    m_vFeatureLevels = {
        D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0, D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0,
        D3D_FEATURE_LEVEL_9_3,  D3D_FEATURE_LEVEL_9_2,  D3D_FEATURE_LEVEL_9_1,
    };
    m_vDriverTypes = { D3D_DRIVER_TYPE_UNKNOWN, D3D_DRIVER_TYPE_HARDWARE };
    IDXGIAdapter *adapterPtr = nullptr;

    // dxgi factory initialization
    if ( !CALL_D3D_API(
             CreateDXGIFactory1( __uuidof( IDXGIFactory1 ),
                                 reinterpret_cast<void **>( &m_pdxgiFactory ) ),
             TEXT( "Failed to create DXGI Factory." ) ) )
        return;

    // Init adapter list.
    // FIX: пропускаем адаптеры без выходов (WARP/MS Basic Render Driver) —
    // иначе игра выберет их и получит 0 видеорежимов.
    HRESULT enumHr = S_OK;
    for ( UINT i = 0;; ++i )
    {
        enumHr = m_pdxgiFactory->EnumAdapters( i, &adapterPtr );
        if ( enumHr == DXGI_ERROR_NOT_FOUND )
            break;
        if ( FAILED( enumHr ) || !adapterPtr )
            break;

        UINT outputCount = 0;
        if ( adapterPtr->EnumOutputs( 0, nullptr ) == DXGI_ERROR_NOT_FOUND )
        {
            rh::debug::DebugLogger::Log(
                "adapter #" + std::to_string( i ) +
                " skipped: no outputs" );
            adapterPtr->Release();
            continue;
        }

        m_vAdapters.push_back( adapterPtr );
    }

    rh::debug::DebugLogger::Log(
        "D3D11DeviceState ctor: adapters=" +
        std::to_string( m_vAdapters.size() ) );

    bool adaptOk = D3D11DeviceState::SetCurrentAdapter( 0 );
    rh::debug::DebugLogger::Log(
        "SetCurrentAdapter(0)=" + std::to_string( adaptOk ) +
        " outputs=" + std::to_string( m_vOutputs.size() ) );

    bool outOk = D3D11DeviceState::SetCurrentOutput( 0 );
    rh::debug::DebugLogger::Log(
        "SetCurrentOutput(0)=" + std::to_string( outOk ) +
        " displayModes=" + std::to_string( m_vDisplayModes.size() ) );

    // FIX: выбираем режим из rh_config.cfg (RendererWidth/Height),
    // иначе m_uiCurrentDisplayMode=0 -> 640x480.
    const auto wantW = rh::engine::EngineConfigBlock::It.RendererWidth;
    const auto wantH = rh::engine::EngineConfigBlock::It.RendererHeight;
    for ( uint32_t i = 0; i < m_vDisplayModes.size(); ++i )
    {
        if ( m_vDisplayModes[i].Width == wantW &&
             m_vDisplayModes[i].Height == wantH )
        {
            m_uiCurrentDisplayMode = i;
            rh::debug::DebugLogger::Log(
                "preferred mode " + std::to_string( wantW ) + "x" +
                std::to_string( wantH ) + " -> id=" + std::to_string( i ) );
            break;
        }
    }
}

D3D11DeviceState::~D3D11DeviceState()
{
    rh::debug::DebugLogger::Log( "D3D11DeviceState destructor..." );

    for ( auto &output : m_vOutputs )
    {
        output->Release();
        output = nullptr;
    }

    for ( auto &adapter : m_vAdapters )
    {
        adapter->Release();
        adapter = nullptr;
    }
}

bool D3D11DeviceState::Init()
{
    rh::debug::DebugLogger::Log( "D3D11DeviceState initialization..." );

    HRESULT hr = S_OK;

    // return if something is wrong, e.g. we have set some wrong parameters.
    if ( m_vDisplayModes.empty() ||
         m_uiCurrentDisplayMode >= m_vDisplayModes.size() )
        return false;

    // auto currentAdapterMode = m_vDisplayModes[m_uiCurrentDisplayMode];
    auto currentAdapter = m_vAdapters[m_uiCurrentAdapter];

    // initialize device creation flags
    // TODO: add ability to set some custom flags
    UINT createDeviceFlags = 0;
    if constexpr ( gDebugEnabled )
        createDeviceFlags |= D3D11_CREATE_DEVICE_DEBUG;
    // createDeviceFlags |= D3D11_CREATE_DEVICE_BGRA_SUPPORT;

    size_t numFeatureLevels = m_vFeatureLevels.size();

    // loop over each driver type to find supported one
    for ( const auto &driverType : m_vDriverTypes )
    {
        m_driverType = driverType;
        hr           = D3D11CreateDevice(
            m_driverType == D3D_DRIVER_TYPE_HARDWARE ? nullptr : currentAdapter,
            m_driverType, nullptr, createDeviceFlags, m_vFeatureLevels.data(),
            static_cast<UINT>( numFeatureLevels ), D3D11_SDK_VERSION,
            &m_pd3dDevice, &m_featureLevel, &m_pImmediateContext );

        // if we failed to create device with invalid arg error,
        // probably it's because current feature level is not supported by GPU,
        // so we will try to find supported feature level set
        if ( hr == E_INVALIDARG )
        {
            // try to find supported feature level by iterating over whole set
            // and removing one feature level after another until success
            for ( size_t i = 1; i < numFeatureLevels - 1; i++ )
            {
                hr = D3D11CreateDevice(
                    m_driverType == D3D_DRIVER_TYPE_HARDWARE ? nullptr
                                                             : currentAdapter,
                    m_driverType, nullptr, createDeviceFlags,
                    &m_vFeatureLevels[i],
                    static_cast<UINT>( numFeatureLevels - i ),
                    D3D11_SDK_VERSION, &m_pd3dDevice, &m_featureLevel,
                    &m_pImmediateContext );
                if ( SUCCEEDED( hr ) )
                    break;
            }
        }

        if ( SUCCEEDED( hr ) )
            break;
    }

    rh::debug::DebugLogger::Log( TEXT( "D3D11CreateDevice params:" ) );
    rh::debug::DebugLogger::Log( TEXT( "\tDriverType:" ) +
                                 ToRHString( std::to_string( m_driverType ) ) );
    rh::debug::DebugLogger::Log(
        TEXT( "\tFeatureLevel:" ) +
        ToRHString( std::to_string( m_featureLevel ) ) );

    if ( !CALL_D3D_API(
             hr, TEXT( "Failed to create device, invalid input arguments!" ) ) )
        return false;

    rh::debug::DebugLogger::Log( TEXT( "D3D11 Device created" ) );

    // Query debug interface
    m_pd3dDevice->QueryInterface( __uuidof( ID3D11Debug ),
                                  reinterpret_cast<void **>( &m_pDebug ) );

    D3D11CommandBufferCreateParams create_params{};
    create_params.mDevice = m_pd3dDevice;
    mMainCmdBuffer        = new D3D11CommandBuffer( create_params );
    return true;
}

bool D3D11DeviceState::Shutdown()
{
    delete mMainCmdBuffer;
    mMainCmdBuffer = nullptr;
    if ( m_pImmediateContext )
    {
        m_pImmediateContext->ClearState();
        m_pImmediateContext->Flush();
        m_pImmediateContext = nullptr;
    }

    if ( m_pd3dDevice )
    {
        m_pd3dDevice->Release();
        m_pd3dDevice = nullptr;
    }

    if ( m_pDebug )
    {
        m_pDebug->ReportLiveDeviceObjects( D3D11_RLDO_DETAIL |
                                           D3D11_RLDO_SUMMARY );
        m_pDebug->Release();
        m_pDebug = nullptr;
    }

    return true;
}

bool D3D11DeviceState::GetAdaptersCount( unsigned int &count )
{
    if ( !m_vAdapters.empty() )
    {
        assert( m_vAdapters.size() < UINT_MAX );

        count = static_cast<unsigned int>( m_vAdapters.size() );

        return true;
    }

    return false;
}

bool D3D11DeviceState::GetAdapterInfo( unsigned int        id,
                                       rh::engine::String &info )
{
    if ( id >= m_vAdapters.size() )
        return false;

    DXGI_ADAPTER_DESC desc;

    if ( !CALL_D3D_API( m_vAdapters[id]->GetDesc( &desc ),
                        TEXT( "Failed to get adapter description!" ) ) )
        return false;

    info = ToRHString( desc.Description );

    return true;
}

bool D3D11DeviceState::GetCurrentAdapter( unsigned int &id )
{
    if ( m_vAdapters.empty() || m_uiCurrentAdapter >= m_vAdapters.size() )
        return false;

    id = m_uiCurrentAdapter;

    return true;
}

bool D3D11DeviceState::SetCurrentAdapter( unsigned int id )
{
    IDXGIOutput *output;

    if ( id >= m_vAdapters.size() )
        return false;

    m_uiCurrentAdapter = id;
    m_uiCurrentOutput  = 0;

    // Clear last output list
    for ( auto outputPtr : m_vOutputs )
        outputPtr->Release();

    m_vOutputs.clear();

    // Init output list.
    for ( UINT i = 0; m_vAdapters[m_uiCurrentAdapter]->EnumOutputs(
                          i, &output ) != DXGI_ERROR_NOT_FOUND;
          ++i )
        m_vOutputs.push_back( output );

    m_vDisplayModes.clear();

    // If no outputs found - something is wrong
    if ( m_vOutputs.empty() )
        return false;

    // FIX: после очистки ОБЯЗАТЕЛЬНО перезаполнить список режимов,
    // иначе GET_MODE_INFO вернёт пустоту и игра не выберет видеорежим.
    return SetCurrentOutput( 0 );
}

bool D3D11DeviceState::GetOutputCount( unsigned int /*adapterId*/,
                                       unsigned int &count )
{
    // TODO: Consider adapterId
    count = static_cast<unsigned int>( m_vOutputs.size() );

    return true;
}

bool D3D11DeviceState::GetOutputInfo( unsigned int id, String &info )
{
    if ( id >= m_vOutputs.size() )
        return false;

    DXGI_OUTPUT_DESC desc;

    if ( !CALL_D3D_API( m_vOutputs[id]->GetDesc( &desc ),
                        TEXT( "Failed to get output description!" ) ) )
        return false;

    info = ToRHString( desc.DeviceName );

    return true;
}

bool D3D11DeviceState::GetCurrentOutput( unsigned int &id )
{
    if ( m_vOutputs.empty() || m_uiCurrentOutput >= m_vOutputs.size() )
        return false;

    id = m_uiCurrentOutput;

    return true;
}

bool D3D11DeviceState::SetCurrentOutput( unsigned int id )
{
    if ( id >= m_vOutputs.size() )
        return false;

    m_uiCurrentOutput = id;

    DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM;

    // retrieve avaliable display mode count.
    UINT modeCount = 0;

    HRESULT countHr = m_vOutputs[m_uiCurrentOutput]->GetDisplayModeList(
        format, 0, &modeCount, nullptr );
    rh::debug::DebugLogger::Log(
        "GetDisplayModeList count hr=0x" +
        std::to_string( static_cast<unsigned>( countHr ) ) +
        " modeCount=" + std::to_string( modeCount ) );
    if ( FAILED( countHr ) )
        return false;

    std::vector<DXGI_MODE_DESC> modeDescriptions{ modeCount };

    // get display mode list
    if ( !CALL_D3D_API( m_vOutputs[m_uiCurrentOutput]->GetDisplayModeList(
                            format, 0, &modeCount, modeDescriptions.data() ),
                        TEXT( "Failed to retrieve display mode list." ) ) )
    {
        return false;
    }

    m_vDisplayModes.reserve( modeCount );
    // populate adapter mode list
    for ( auto &modeDescription : modeDescriptions )
        if ( modeDescription.RefreshRate.Denominator != 0 )
            m_vDisplayModes.emplace_back( modeDescription );

    // FIX: Windows 10/11 + DXGI: GetDisplayModeList для R8G8B8A8_UNORM
    // часто возвращает 0 режимов. Фолбэк на Win32 EnumDisplaySettingsW.
    if ( m_vDisplayModes.empty() )
    {
        rh::debug::DebugLogger::Log(
            "DXGI returned 0 display modes, falling back to EnumDisplaySettingsW" );

        DEVMODEW devmode{};
        devmode.dmSize = sizeof( DEVMODEW );

        for ( DWORD i = 0; EnumDisplaySettingsW( nullptr, i, &devmode );
              ++i )
        {
            if ( devmode.dmBitsPerPel != 32 )
                continue;

            DXGI_MODE_DESC desc{};
            desc.Width            = devmode.dmPelsWidth;
            desc.Height           = devmode.dmPelsHeight;
            desc.RefreshRate.Numerator   = devmode.dmDisplayFrequency;
            desc.RefreshRate.Denominator = 1;
            desc.Format           = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;
            desc.Scaling          = DXGI_MODE_SCALING_UNSPECIFIED;

            bool dup = false;
            for ( const auto &m : m_vDisplayModes )
                if ( m.Width == desc.Width && m.Height == desc.Height &&
                     m.RefreshRate.Numerator == desc.RefreshRate.Numerator )
                {
                    dup = true;
                    break;
                }
            if ( !dup )
                m_vDisplayModes.emplace_back( desc );
        }
        rh::debug::DebugLogger::Log(
            "EnumDisplaySettingsW modes: " +
            std::to_string( m_vDisplayModes.size() ) );
    }

    return true;
}

bool D3D11DeviceState::GetDisplayModeCount( unsigned int  outputId,
                                            unsigned int &count )
{
    if ( outputId >= m_vOutputs.size() )
        return false;

    DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM;

    // retrieve avaliable display mode count.
    UINT modeCount = 0;

    if ( !CALL_D3D_API( m_vOutputs[outputId]->GetDisplayModeList(
                            format, 0, &modeCount, nullptr ),
                        TEXT( "Failed to get display mode count." ) ) )
    {
        return false;
    }

    count = modeCount;

    return true;
}

bool D3D11DeviceState::GetDisplayModeInfo( unsigned int     id,
                                           DisplayModeInfo &info )
{
    rh::debug::DebugLogger::Log(
        "GetDisplayModeInfo id=" + std::to_string( id ) +
        " size=" + std::to_string( m_vDisplayModes.size() ) );

    if ( id >= m_vDisplayModes.size() )
        return false;

    info.width       = m_vDisplayModes[id].Width;
    info.height      = m_vDisplayModes[id].Height;
    info.refreshRate = m_vDisplayModes[id].RefreshRate.Denominator == 0
                           ? 0
                           : m_vDisplayModes[id].RefreshRate.Numerator /
                                 m_vDisplayModes[id].RefreshRate.Denominator;

    return true;
}

bool D3D11DeviceState::GetCurrentDisplayMode( unsigned int &id )
{
    if ( m_vDisplayModes.empty() ||
         m_uiCurrentDisplayMode >= m_vDisplayModes.size() )
        return false;

    id = m_uiCurrentDisplayMode;

    return true;
}

bool D3D11DeviceState::SetCurrentDisplayMode( unsigned int id )
{
    if ( m_vDisplayModes.empty() || id >= m_vDisplayModes.size() )
        return false;

    m_uiCurrentDisplayMode = id;
    return true;
}

D3D_FEATURE_LEVEL rh::engine::D3D11DeviceState::GetFeatureLevel() const
{
    return m_featureLevel;
}

ICommandBuffer *rh::engine::D3D11DeviceState::GetMainCommandBuffer()
{
    return mMainCmdBuffer;
}

IWindow *D3D11DeviceState::CreateDeviceWindow( HWND              hwnd,
                                               const OutputInfo &info )
{
    auto     display_mode = m_vDisplayModes[info.displayModeId];
    uint32_t window_flags{ 0 };
    if ( IsHdrAvailableForOutput( m_vOutputs[m_uiCurrentOutput] ) )
        window_flags |= static_cast<uint32_t>( WindowFlags::HDR_OUTPUT );
    if ( !info.windowed )
        window_flags |= static_cast<uint32_t>( WindowFlags::FULLSCREEN );
    D3D11WindowCreateParams create_params{};
    create_params.mWindowParams.mWidth  = display_mode.Width;
    create_params.mWindowParams.mHeight = display_mode.Height;
    create_params.mWindowParams.mFlags  = window_flags;
    create_params.mWndHandle            = hwnd;
    create_params.mDevice               = m_pd3dDevice;
    create_params.mDXGIFactory          = m_pdxgiFactory;
    return new D3D11Window( create_params );
}

ISyncPrimitive *D3D11DeviceState::CreateSyncPrimitive( SyncPrimitiveType )
{
    return nullptr;
}

IFrameBuffer *D3D11DeviceState::CreateFrameBuffer(
    const FrameBufferCreateParams &create_params )
{
    return new D3D11Framebuffer( create_params );
}

IRenderPass *D3D11DeviceState::CreateRenderPass(
    const RenderPassCreateParams &create_params )
{
    return new D3D11RenderPass( create_params );
}

IPipeline *D3D11DeviceState::CreateRasterPipeline(
    const RasterPipelineCreateParams &params )
{
    D3D11GraphicsPipelineCreateInfo ci{ params, m_pd3dDevice };
    return new D3D11Pipeline( ci );
}

void D3D11DeviceState::ExecuteCommandBuffer( ICommandBuffer *cmdBuffer,
                                             ISyncPrimitive *,
                                             ISyncPrimitive * )
{
    auto cmd_buffer = dynamic_cast<D3D11CommandBuffer *>( cmdBuffer );
    m_pImmediateContext->ExecuteCommandList( cmd_buffer->GetCmdList(), false );
}

void D3D11DeviceState::Wait( const ArrayProxy<ISyncPrimitive *> & ) {}

IDescriptorSetLayout *rh::engine::D3D11DeviceState::CreateDescriptorSetLayout(
    const DescriptorSetLayoutCreateParams &params )
{
    return new D3D11DescriptorSetLayout( params );
}

IPipelineLayout *rh::engine::D3D11DeviceState::CreatePipelineLayout(
    const PipelineLayoutCreateParams & /*params*/ )
{
    // FIX: раньше возвращался nullptr. В D3D11 layout не используется
    // напрямую, но null-значение ломало проверки и привязки.
    return new D3D11PipelineLayout();
}

void rh::engine::D3D11DeviceState::WaitForGPU() {}

IDescriptorSetAllocator *
rh::engine::D3D11DeviceState::CreateDescriptorSetAllocator(
    const DescriptorSetAllocatorCreateParams &params )
{
    return new D3D11DescriptorSetAllocator( params );
}

void rh::engine::D3D11DeviceState::UpdateDescriptorSets(
    const DescriptorSetUpdateInfo &params )
{
    // FIX: ни один из указателей не проверялся -> Access violation.
    if ( params.mSet == nullptr )
    {
        rh::debug::DebugLogger::Error(
            "UpdateDescriptorSets: mSet is null" );
        return;
    }

    if ( params.mDescriptorType == DescriptorType::ROBuffer )
    {
        if ( params.mBufferUpdateInfo.Size() == 0 ||
             params.mBufferUpdateInfo[0].mBuffer == nullptr )
        {
            rh::debug::DebugLogger::Error(
                "UpdateDescriptorSets: null RO buffer binding=" +
                std::to_string( params.mBinding ) );
            return;
        }
        auto *buffer =
            dynamic_cast<D3D11Buffer *>( params.mBufferUpdateInfo[0].mBuffer );
        if ( buffer == nullptr || buffer->GetImpl() == nullptr )
        {
            rh::debug::DebugLogger::Error(
                "UpdateDescriptorSets: invalid D3D11Buffer binding=" +
                std::to_string( params.mBinding ) );
            return;
        }
        static_cast<D3D11DescriptorSet *>( params.mSet )
            ->UpdateDescriptorBinding( params.mBinding, buffer->GetImpl() );
    }
    else if ( params.mDescriptorType == DescriptorType::Sampler )
    {
        if ( params.mImageUpdateInfo.Size() == 0 ||
             params.mImageUpdateInfo[0].mSampler == nullptr )
        {
            rh::debug::DebugLogger::Error(
                "UpdateDescriptorSets: null sampler binding=" +
                std::to_string( params.mBinding ) );
            return;
        }
        auto *sampler = dynamic_cast<D3D11Sampler *>(
            params.mImageUpdateInfo[0].mSampler );
        if ( sampler == nullptr || sampler->GetImpl() == nullptr )
        {
            rh::debug::DebugLogger::Error(
                "UpdateDescriptorSets: invalid D3D11Sampler binding=" +
                std::to_string( params.mBinding ) );
            return;
        }
        static_cast<D3D11DescriptorSet *>( params.mSet )
            ->UpdateDescriptorBinding( params.mBinding, sampler->GetImpl() );
    }
    else if ( params.mDescriptorType == DescriptorType::ROTexture )
    {
        if ( params.mImageUpdateInfo.Size() == 0 ||
             params.mImageUpdateInfo[0].mView == nullptr )
        {
            rh::debug::DebugLogger::Error(
                "UpdateDescriptorSets: null texture view binding=" +
                std::to_string( params.mBinding ) );
            return;
        }
        auto *view =
            dynamic_cast<D3D11ImageView *>( params.mImageUpdateInfo[0].mView );
        if ( view == nullptr )
        {
            rh::debug::DebugLogger::Error(
                "UpdateDescriptorSets: invalid D3D11ImageView binding=" +
                std::to_string( params.mBinding ) );
            return;
        }
        static_cast<D3D11DescriptorSet *>( params.mSet )
            ->UpdateDescriptorBinding( params.mBinding, view->GetSRV() );
    }
}

ISampler *
rh::engine::D3D11DeviceState::CreateSampler( const SamplerDesc &params )
{
    D3D11SamplerCreateParams create_params{ params, m_pd3dDevice };
    return new D3D11Sampler( create_params );
}

IImageView *rh::engine::D3D11DeviceState::CreateImageView(
    const ImageViewCreateInfo &params )
{
    D3D11ImageViewCreateInfo create_params{ params, m_pd3dDevice };
    return new D3D11ImageView( create_params );
}

ICommandBuffer *rh::engine::D3D11DeviceState::CreateCommandBuffer()
{
    D3D11CommandBufferCreateParams cmd_buff_cparams{};
    cmd_buff_cparams.mDevice = m_pd3dDevice;
    return new D3D11CommandBuffer( cmd_buff_cparams );
}

IShader *D3D11DeviceState::CreateShader( const ShaderDesc &params )
{
    D3D11ShaderDesc shader_desc{};
    shader_desc.mDevice = m_pd3dDevice;
    // TODO: FIX
    shader_desc.mShaderModel = "5_0";
    shader_desc.mDesc        = params;

    return new D3D11Shader( shader_desc );
}

IBuffer *D3D11DeviceState::CreateBuffer( const BufferCreateInfo &params )
{
    D3D11BufferCreateInfo create_info{ params, m_pd3dDevice,
                                       m_pImmediateContext };

    return new D3D11Buffer( create_info );
}

IImageBuffer *rh::engine::D3D11DeviceState::CreateImageBuffer(
    const ImageBufferCreateParams &params )
{
    D3D11ImageBufferCreateParams create_params{ params, m_pd3dDevice };
    return new D3D11ImageBuffer( create_params );
}
void D3D11DeviceState::DispatchToGPU(
    const ArrayProxy<CommandBufferSubmitInfo> &buffers )
{
    for ( auto &dispatch : buffers )
    {
        auto cmd_buffer =
            dynamic_cast<D3D11CommandBuffer *>( dispatch.mCmdBuffer );
        m_pImmediateContext->ExecuteCommandList( cmd_buffer->GetCmdList(),
                                                 false );
    }
}
const DeviceLimitsInfo &D3D11DeviceState::GetLimits()
{
    static DeviceLimitsInfo limits{};
    limits.BufferOffsetMinAlign = 256;
    return limits;
}
} // namespace rh::engine