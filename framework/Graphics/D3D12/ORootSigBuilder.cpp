/*

MIT License

Copyright (c) 2026 AnkA Interactive

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

*/


#include "pch.h"
#include "ORootSigBuilder.hpp"

using namespace anka::Graphics::D3D12;


// -----------------------------------------------------------------------------
// ORootSigBuilder Implementation
// -----------------------------------------------------------------------------
ORootSigBuilder& ORootSigBuilder::addCbv(UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility)
{
   D3D12_ROOT_PARAMETER param {};
   param.ParameterType             = D3D12_ROOT_PARAMETER_TYPE_CBV;
   param.Descriptor.ShaderRegister = shaderRegister;
   param.ShaderVisibility          = visibility;

   m_params.push_back(param);
   return *this;
}
// -----------------------------------------------------------------------------
D3D12_DESCRIPTOR_RANGE ORootSigBuilder::makeSrvRange(UINT baseRegister, UINT count)
{
   D3D12_DESCRIPTOR_RANGE range {};
   range.RangeType                         = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
   range.NumDescriptors                    = count;
   range.BaseShaderRegister                = baseRegister;
   range.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

   return range;
}
// -----------------------------------------------------------------------------
ORootSigBuilder& ORootSigBuilder::addSrvTable(UINT baseRegister, UINT count, D3D12_SHADER_VISIBILITY visibility)
{
   const TableRange table {makeSrvRange(baseRegister, count), m_params.size()};

   D3D12_ROOT_PARAMETER param {};
   param.ParameterType                       = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
   param.DescriptorTable.NumDescriptorRanges = 1;
   param.ShaderVisibility                    = visibility;

   m_tables.push_back(table);
   m_params.push_back(param);
   return *this;
}
// -----------------------------------------------------------------------------
ORootSigBuilder& ORootSigBuilder::addRootConstants(UINT shaderRegister, UINT num32BitValues, D3D12_SHADER_VISIBILITY visibility)
{
   D3D12_ROOT_PARAMETER param {};
   param.ParameterType            = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
   param.Constants.ShaderRegister = shaderRegister;
   param.Constants.Num32BitValues = num32BitValues;
   param.ShaderVisibility         = visibility;

   m_params.push_back(param);
   return *this;
}
// -----------------------------------------------------------------------------
ORootSigBuilder& ORootSigBuilder::addStaticSampler(const D3D12_STATIC_SAMPLER_DESC& sampler)
{
   m_samplers.push_back(sampler);
   return *this;
}
// -----------------------------------------------------------------------------
D3D12_ROOT_SIGNATURE_DESC ORootSigBuilder::describe(std::vector<D3D12_ROOT_PARAMETER>& params) const
{
   D3D12_ROOT_SIGNATURE_DESC desc {};
   desc.NumParameters     = static_cast<UINT>(params.size());
   desc.pParameters       = params.empty() ? nullptr : params.data();
   desc.NumStaticSamplers = static_cast<UINT>(m_samplers.size());
   desc.pStaticSamplers   = m_samplers.empty() ? nullptr : m_samplers.data();
   desc.Flags             = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

   return desc;
}
// -----------------------------------------------------------------------------
winrt::com_ptr<ID3D12RootSignature> ORootSigBuilder::serialize(ID3D12Device* device, const D3D12_ROOT_SIGNATURE_DESC& desc) const
{
   winrt::com_ptr<ID3DBlob> blob;
   winrt::com_ptr<ID3DBlob> error;
   winrt::check_hresult(D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, blob.put(), error.put()));

   winrt::com_ptr<ID3D12RootSignature> rootSignature;
   winrt::check_hresult(device->CreateRootSignature(
      0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(rootSignature.put())));
   return rootSignature;
}
// -----------------------------------------------------------------------------
winrt::com_ptr<ID3D12RootSignature> ORootSigBuilder::build(ID3D12Device* device) const
{
   // Copy the params so build() stays const, then point each table param at its
   // stable range (the param vector relocated; the m_tables ranges did not).
   std::vector<D3D12_ROOT_PARAMETER> params = m_params;
   for (const TableRange& table : m_tables)
      params[table.paramIndex].DescriptorTable.pDescriptorRanges = &table.range;

   return serialize(device, describe(params));
}
// -----------------------------------------------------------------------------
