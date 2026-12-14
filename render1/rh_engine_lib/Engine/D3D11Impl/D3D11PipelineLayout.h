#pragma once
#include <Engine/Common/IPipelineLayout.h>

namespace rh::engine
{
// D3D11 не использует pipeline layout напрямую (descriptor sets биндятся
// через D3D11DescriptorSet::BindToContext), поэтому это пустой маркер.
class D3D11PipelineLayout : public IPipelineLayout
{
  public:
    D3D11PipelineLayout()           = default;
    ~D3D11PipelineLayout() override = default;
};
} // namespace rh::engine