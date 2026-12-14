#include "D3D11Pipeline.h"
#include "D3D11Common.h"
#include <string>
#include "D3D11Convert.h"
#include "D3D11Shader.h"
#include "DebugUtils/DebugLogger.h"
#include <cassert>
#include <d3d11.h>

namespace rh::engine
{
constexpr D3D11_PRIMITIVE_TOPOLOGY Convert( PrimitiveType el_type )
{
    switch ( el_type )
    {
    case PrimitiveType::TriangleStrip:
        return D3D11_PRIMITIVE_TOPOLOGY::D3D10_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
    case PrimitiveType::TriangleList:
        return D3D11_PRIMITIVE_TOPOLOGY::D3D10_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    case PrimitiveType::LineStrip:
        return D3D11_PRIMITIVE_TOPOLOGY::D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
    case PrimitiveType::LineList:
        return D3D11_PRIMITIVE_TOPOLOGY::D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
    case PrimitiveType::PointList:
        return D3D11_PRIMITIVE_TOPOLOGY::D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
    default:
        return D3D11_PRIMITIVE_TOPOLOGY::D3D10_PRIMITIVE_TOPOLOGY_UNDEFINED;
    }
}

D3D11Pipeline::D3D11Pipeline(
    const D3D11GraphicsPipelineCreateInfo &create_info )
{
    ID3DBlob *vs_blob = nullptr;
    
    // Заполняем таблицу шейдеров с полной защитой от nullptr
    for ( const auto &shader_stage : create_info.mShaderStages )
    {
        if ( shader_stage.mShader == nullptr )
        {
            debug::DebugLogger::Error(
                "D3D11Pipeline: NULL shader for entry point '" +
                shader_stage.mEntryPoint + "' stage=" +
                std::to_string( static_cast<int>( shader_stage.mStage ) ) );
            return;
        }
        
        auto *d3d_shader = dynamic_cast<D3D11Shader *>( shader_stage.mShader );
        if ( d3d_shader == nullptr )
        {
            debug::DebugLogger::Error(
                "D3D11Pipeline: shader is not D3D11Shader for entry '" +
                shader_stage.mEntryPoint + "'" );
            return;
        }
        
        auto shader = static_cast<ID3D11DeviceChild *>( *d3d_shader );
        if ( shader == nullptr )
        {
            debug::DebugLogger::Error(
                "D3D11Pipeline: shader compiled to NULL for entry '" +
                shader_stage.mEntryPoint + "' stage=" +
                std::to_string( static_cast<int>( shader_stage.mStage ) ) +
                " (check shaders/d3d11/engine/*.hlsl and CWD)" );
            return;
        }
        
        if ( shader_stage.mStage == ShaderStage::Vertex )
        {
            mShaderBindTable.mVertexShader =
                dynamic_cast<ID3D11VertexShader *>( shader );
            if ( mShaderBindTable.mVertexShader == nullptr )
            {
                debug::DebugLogger::Error(
                    "D3D11Pipeline: vertex shader cast failed" );
                return;
            }
            mShaderBindTable.mVertexShader->AddRef();
            
            vs_blob = static_cast<ID3DBlob *>(
                *dynamic_cast<D3D11Shader *>( shader_stage.mShader ) );
        }
        else if ( shader_stage.mStage == ShaderStage::Pixel )
        {
            mShaderBindTable.mPixelShader =
                dynamic_cast<ID3D11PixelShader *>( shader );
            if ( mShaderBindTable.mPixelShader == nullptr )
            {
                debug::DebugLogger::Error(
                    "D3D11Pipeline: pixel shader cast failed" );
                return;
            }
            mShaderBindTable.mPixelShader->AddRef();
        }
    }
    
    if ( vs_blob == nullptr )
    {
        debug::DebugLogger::Error(
            "Incorrect pipeline: vertex shader module is missing!" );
        return;
    }

    // Создаем Input Layout
    std::vector<D3D11_INPUT_ELEMENT_DESC> input_elements;
    for ( const auto &desc :
          create_info.mVertexInputStateDesc.mVertexInputLayout )
    {
        const auto &bindings =
            create_info.mVertexInputStateDesc.mVertexBindingLayout;
        if ( desc.mBinding >= bindings.Size() )
        {
            debug::DebugLogger::Error(
                "D3D11Pipeline: input element '" + desc.mSemantics +
                "' references binding " + std::to_string( desc.mBinding ) +
                " but only " + std::to_string( bindings.Size() ) +
                " bindings declared" );
            return;
        }
        auto binding = bindings[desc.mBinding];

        D3D11_INPUT_ELEMENT_DESC impl_desc{};
        impl_desc.Format = GetVertexFormat( desc.mFormat ).first;
        
        if ( impl_desc.Format == DXGI_FORMAT_UNKNOWN )
        {
            debug::DebugLogger::Error(
                "D3D11Pipeline: unknown vertex format for element '" +
                desc.mSemantics + "'" );
            return;
        }

        impl_desc.InputSlotClass =
            binding.mInputRate == VertexBindingRate::PerInstance
                ? D3D11_INPUT_CLASSIFICATION::D3D11_INPUT_PER_INSTANCE_DATA
                : D3D11_INPUT_CLASSIFICATION::D3D11_INPUT_PER_VERTEX_DATA;
        impl_desc.InputSlot         = desc.mBinding;
        impl_desc.AlignedByteOffset = desc.mOffset;
        impl_desc.SemanticName      = desc.mSemantics.c_str();
        impl_desc.SemanticIndex     = desc.mSemanticsId;
        input_elements.push_back( impl_desc );
    }

    rh::debug::DebugLogger::Log( "PIPE: input elements done n=" + std::to_string( input_elements.size() ) );
    
    HRESULT il_hr = create_info.mDevice->CreateInputLayout(
        input_elements.data(), static_cast<UINT>( input_elements.size() ),
        vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), &mInputLayout );
        
    rh::debug::DebugLogger::Log( "PIPE: CreateInputLayout hr=" + std::to_string( static_cast<unsigned>( il_hr ) ) + " layout=" + std::to_string( mInputLayout != nullptr ) );
    
    if ( FAILED( il_hr ) || mInputLayout == nullptr )
    {
        debug::DebugLogger::Error(
            "D3D11Pipeline: CreateInputLayout failed hr=0x" +
            std::to_string( static_cast<unsigned>( il_hr ) ) + " elements=" +
            std::to_string( input_elements.size() ) );
        // Явно обнуляем, чтобы избежать мусора в deferred context
        mInputLayout = nullptr; 
    }
    
    mTopology = Convert( create_info.mTopology );

    // Rasterizer State
    CD3D11_RASTERIZER_DESC rasterizer_desc( CD3D11_DEFAULT{} );
    rasterizer_desc.FrontCounterClockwise = true;
    rasterizer_desc.CullMode              = D3D11_CULL_NONE;

    auto result = create_info.mDevice->CreateRasterizerState(
        &rasterizer_desc, &mRasterizerState );
    assert( result == S_OK );

    // Blend State - ФИКС АЛЬФА-КАНАЛА
    D3D11_BLEND_DESC blend_desc{};
    blend_desc.RenderTarget[0].BlendOp        = D3D11_BLEND_OP_ADD;
    blend_desc.RenderTarget[0].BlendOpAlpha   = D3D11_BLEND_OP_ADD;
    blend_desc.RenderTarget[0].SrcBlend       = D3D11_BLEND_SRC_ALPHA;
    blend_desc.RenderTarget[0].SrcBlendAlpha  = D3D11_BLEND_ONE; // ✅ FIX: было SRC_ALPHA
    blend_desc.RenderTarget[0].DestBlend      = D3D11_BLEND_INV_SRC_ALPHA;
    blend_desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blend_desc.RenderTarget[0].BlendEnable    = true;
    
    result = create_info.mDevice->CreateBlendState( &blend_desc, &mBlendState );
    assert( result == S_OK );
}

D3D11Pipeline::~D3D11Pipeline() = default;

void D3D11Pipeline::BindToContext( ID3D11DeviceContext *context )
{
    if ( context == nullptr )
        return;

    // БЕЗОПАСНАЯ ПРИВЯЗКА INPUT LAYOUT
    // Для deferred context лучше явно проверять nullptr, 
    // чтобы избежать записи мусора в command list
    if ( mInputLayout )
    {
        context->IASetInputLayout( mInputLayout );
    }
    else
    {
        // Явный сброс состояния IA, если layout не создан
        context->IASetInputLayout( nullptr );
        debug::DebugLogger::Warn("D3D11Pipeline: Binding with null InputLayout");
    }

    context->IASetPrimitiveTopology( mTopology );
    context->VSSetShader( mShaderBindTable.mVertexShader, nullptr, 0 );
    context->PSSetShader( mShaderBindTable.mPixelShader, nullptr, 0 );
    context->RSSetState( mRasterizerState );
    
    // SampleMask=0 отбрасывает ВСЕ пиксели -> экран пустой.
    // Используем 0xFFFFFFFF (все каналы включены)
    context->OMSetBlendState( mBlendState, nullptr, 0xFFFFFFFF );
}

} // namespace rh::engine