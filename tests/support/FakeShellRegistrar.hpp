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

#ifndef AYZIT_TESTS_FAKE_SHELL_REGISTRAR_HPP
#define AYZIT_TESTS_FAKE_SHELL_REGISTRAR_HPP

#include "framework/Core/Object/ObjectIdentity.hpp"
#include "framework/System/Shell/IShellRegistrar.hpp"

namespace ayzit::Tests
{
   // A shell registrar that only remembers what it was asked to write. The flags answer the
   // queries, the log keeps the writes in order (test spy, no registry involved).
   class FakeShellRegistrar final : public anka::System::Shell::IShellRegistrar
   {
      public:
         using AssociationSpec = anka::System::Shell::AssociationSpec;
         using VerbSpec        = anka::System::Shell::VerbSpec;

         const std::wstring& getName(void) const override { return m_identity.name(); }
         void setName(const std::wstring& name) override { m_identity.setName(name); }
         std::uint64_t getId(void) const override { return m_identity.id(); }

         bool registerOpenWith(const AssociationSpec& spec) override { return note("+open", spec); }
         bool unregisterOpenWith(const AssociationSpec& spec) override { return note("-open", spec); }
         bool isOpenWithRegistered(const AssociationSpec&) const override { return m_openRegistered; }
         bool isOpenWithCurrent(const AssociationSpec&) const override { return m_openCurrent; }

         bool registerVerb(const VerbSpec& spec) override { return note("+verb", spec); }
         bool unregisterVerb(const VerbSpec& spec) override { return note("-verb", spec); }
         bool isVerbRegistered(const VerbSpec&) const override { return m_verbCurrent; }
         bool isVerbCurrent(const VerbSpec&) const override { return m_verbCurrent; }
         bool isVerbPresent(const VerbSpec&) const override { return m_verbPresent; }

         bool m_openRegistered {false};
         bool m_openCurrent {false};
         bool m_verbCurrent {false};
         bool m_verbPresent {false};

         std::vector<std::string>     m_log;
         std::vector<AssociationSpec> m_associations;
         std::vector<VerbSpec>        m_verbs;

      private:
         bool note(const char* call, const AssociationSpec& spec) { m_log.push_back(call); m_associations.push_back(spec); return true; }
         bool note(const char* call, const VerbSpec& spec) { m_log.push_back(call); m_verbs.push_back(spec); return true; }

         anka::Core::Object::ObjectIdentity m_identity {L"FakeShellRegistrar"};
   };
}

#endif // !AYZIT_TESTS_FAKE_SHELL_REGISTRAR_HPP
