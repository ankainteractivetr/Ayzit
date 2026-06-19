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

#ifndef AYZIT_SHELL_ISHELLINTEGRATION_HPP
#define AYZIT_SHELL_ISHELLINTEGRATION_HPP

#include "framework/Core/Object/IObject.hpp"

namespace ayzit::Shell
{
   /*
   * Abstract Shell Integration Interface
   *
   * The lifecycle of Ayzit's Windows shell footprint behind one facade, so every
   * caller speaks intent ("install", "reconcile this toggle") and no caller
   * re-derives the registry specs. Both footprints are user-toggleable here:
   *
   *   - the "Open with" / Default-Apps file-type associations;
   *   - the "Convert with Ayzit" context-menu verb.
   *
   * A thin coordinator over the framework's application-agnostic registrar: it
   * owns only WHICH specs and WHEN; the registrar owns the registry layout.
   * Every call is best-effort and throw-free.
   *
   */
   class IShellIntegration : public anka::Core::Object::IObject
   {
      public:

         virtual ~IShellIntegration() noexcept override = default;

         // First install (the installer hook): add both footprints in one step.
         virtual void install(void) = 0;

         // Uninstall: remove the verb (current-user and the machine-wide one an
         // older build may have written) and the file-type associations, leaving
         // the shell as Ayzit found it.
         virtual void uninstall(void) = 0;

         // Reconcile the file-type associations to 'registered', touching the
         // registry only on a real change (register when on and not yet present,
         // remove when off and present), so a steady-state launch is a no-op and
         // never needlessly ripples SHChangeNotify. Safe to call every launch.
         virtual void applyFileTypes(bool registered) = 0;

         // Reconcile the "Convert with Ayzit" verb to 'registered'. On: register
         // only when not already current (so a moved executable self-heals). Off:
         // remove whenever the key is present, clearing even a stale verb.
         virtual void applyConvertVerb(bool registered) = 0;
   };
}

#endif // AYZIT_SHELL_ISHELLINTEGRATION_HPP
