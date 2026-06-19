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
#include "ORenderPassChain.hpp"
#include "IRenderPass.hpp"

#include <cwchar>
#include <vector>

using namespace anka::Graphics::Renderer;


// -----------------------------------------------------------------------------
// ORenderPassChain::Impl Definition
// -----------------------------------------------------------------------------
struct ORenderPassChain::Impl
{
   std::vector<std::unique_ptr<IRenderPass>> passes;
};


// -----------------------------------------------------------------------------
// ORenderPassChain Implementation
// -----------------------------------------------------------------------------
ORenderPassChain::ORenderPassChain() :
   m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
ORenderPassChain::~ORenderPassChain() noexcept = default;
// -----------------------------------------------------------------------------
void ORenderPassChain::add(std::unique_ptr<IRenderPass> pass)
{
   if (pass)
      m_pImpl->passes.push_back(std::move(pass));
}
// -----------------------------------------------------------------------------
bool ORenderPassChain::build(OPassContext& context)
{
   for (auto& pass : m_pImpl->passes)
      if (!pass->build(context))
         return false;

   return true;
}
// -----------------------------------------------------------------------------
void ORenderPassChain::onResize(OPassContext& context, std::uint32_t widthPx, std::uint32_t heightPx)
{
   for (auto& pass : m_pImpl->passes)
      pass->onResize(context, widthPx, heightPx);
}
// -----------------------------------------------------------------------------
void ORenderPassChain::execute(OPassContext& context)
{
   for (auto& pass : m_pImpl->passes)
      if (pass->isEnabled())
         pass->execute(context);
}
// -----------------------------------------------------------------------------
void ORenderPassChain::releaseDevice(void)
{
   for (auto& pass : m_pImpl->passes)
      pass->releaseDevice();
}
// -----------------------------------------------------------------------------
IRenderPass* ORenderPassChain::find(const wchar_t* name) const
{
   for (auto& pass : m_pImpl->passes)
      if (std::wcscmp(pass->name(), name) == 0)
         return pass.get();

   return nullptr;
}
// -----------------------------------------------------------------------------
