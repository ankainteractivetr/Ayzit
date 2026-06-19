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

#ifndef ANKA_GRAPHICS_D3D12_OROOTSIGBUILDER_HPP
#define ANKA_GRAPHICS_D3D12_OROOTSIGBUILDER_HPP

#include <d3d12.h>
#include <winrt/base.h>

#include <cstddef>
#include <vector>

namespace anka::Graphics::D3D12
{
   // Fluent builder for a graphics root signature: accumulate CBV roots, single-range
   // SRV descriptor-table roots and static samplers in binding order, then build().
   // It exists so a pass declares its bindings in a few readable lines instead of the
   // verbose D3D12 descriptor structs, and so the descriptor ranges a table points at
   // outlive serialization -- build() fixes the table pointers into a stable store.
   // The IA-input-layout flag is always set (every pass here feeds an input layout).
   class ORootSigBuilder
   {
      public:

         ORootSigBuilder& addCbv(UINT shaderRegister, D3D12_SHADER_VISIBILITY visibility);
         ORootSigBuilder& addSrvTable(UINT baseRegister, UINT count, D3D12_SHADER_VISIBILITY visibility);

         // Inline root constants (a small per-draw cbuffer the shader reads at this
         // register) -- cheaper than a CBV for a few values like a blur direction.
         ORootSigBuilder& addRootConstants(UINT shaderRegister, UINT num32BitValues, D3D12_SHADER_VISIBILITY visibility);

         ORootSigBuilder& addStaticSampler(const D3D12_STATIC_SAMPLER_DESC& sampler);

         winrt::com_ptr<ID3D12RootSignature> build(ID3D12Device* device) const;

      private:

         // A table param and the single range it owns; paramIndex ties them together
         // so build() can repoint the (relocated) param at this stable range.
         struct TableRange
         {
            D3D12_DESCRIPTOR_RANGE range {};
            std::size_t            paramIndex {0};
         };

         static D3D12_DESCRIPTOR_RANGE makeSrvRange(UINT baseRegister, UINT count);

         D3D12_ROOT_SIGNATURE_DESC describe(std::vector<D3D12_ROOT_PARAMETER>& params) const;
         winrt::com_ptr<ID3D12RootSignature> serialize(ID3D12Device* device, const D3D12_ROOT_SIGNATURE_DESC& desc) const;

         std::vector<D3D12_ROOT_PARAMETER>      m_params;
         std::vector<TableRange>                m_tables;
         std::vector<D3D12_STATIC_SAMPLER_DESC> m_samplers;
   };
}

#endif // ANKA_GRAPHICS_D3D12_OROOTSIGBUILDER_HPP
