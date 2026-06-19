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
#include "LocalizedDialog.hpp"
#include "framework/Core/Localization/OLocalizationService.hpp"

using anka::Core::Localization::OLocalizationService;
using anka::GUI::Dialog::DialogSeverity;
using anka::GUI::Dialog::IDialogService;

// -----------------------------------------------------------------------------
void ayzit::GUI::showLocalizedMessage(IDialogService& service,
                                      std::wstring_view titleKey, std::wstring_view bodyKey,
                                      DialogSeverity severity)
{
   const OLocalizationService& loc {OLocalizationService::getInstance()};

   service.showMessage({.title    = loc.text(titleKey),
                        .message  = loc.text(bodyKey),
                        .severity = severity});
}
// -----------------------------------------------------------------------------
