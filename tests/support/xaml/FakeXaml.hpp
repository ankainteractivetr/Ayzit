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

#ifndef AYZIT_TESTS_FAKE_XAML_HPP
#define AYZIT_TESTS_FAKE_XAML_HPP

// Umbrella of the fake XAML. The headers under winrt/ next to this file carry the names of the
// real projection headers and only include this one, so production's own #include lines pick up
// the fakes: this folder stands first in the include path.

#include "XamlDialog.hpp"
#include "XamlElements.hpp"
#include "XamlInput.hpp"
#include "XamlMedia.hpp"
#include "XamlObject.hpp"

#include "support/FakeDispatcherTimer.hpp"

#endif // !AYZIT_TESTS_FAKE_XAML_HPP
