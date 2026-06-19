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

#ifndef AYZIT_SHELL_AYZITSHELL_HPP
#define AYZIT_SHELL_AYZITSHELL_HPP

#include "framework/System/Shell/IShellRegistrar.hpp"

namespace ayzit::Shell
{
   // Ayzit's two shell footprints described as framework specs, in one place so
   // no caller carries a registry magic string. Both point at THIS executable
   // and list the curated 3D-model formats (ayzit::Formats), registered per-user
   // (HKCU) so a dev build or an unelevated install registers and self-heals.

   // The "Open with" / Default-Apps association — Ayzit opens a model directly.
   anka::System::Shell::AssociationSpec makeOpenWithSpec(void);

   // The "Convert with Ayzit" context-menu verb — passes the clicked file behind
   // --convert so the app knows to head straight for conversion.
   anka::System::Shell::VerbSpec makeConvertVerbSpec(void);
}

#endif // AYZIT_SHELL_AYZITSHELL_HPP
