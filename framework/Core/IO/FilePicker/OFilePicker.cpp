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
#include "framework/Core/Object/ObjectIdentity.hpp"
#include "OFilePicker.hpp"

// The classic Common Item Dialog (IFileOpenDialog) backs the Open picker so it
// can start at an arbitrary remembered folder (SetFolder) — something the WinRT
// FileOpenPicker cannot do. This header also declares IInitializeWithWindow (the
// anchor the WinRT pickers still use). It is included BEFORE the winrt `using`
// directives so every unqualified IUnknown inside it binds to the global
// ::IUnknown, not winrt::IUnknown — which is the ambiguity (C2872) that an
// after-the-usings include would have triggered. Function bodies below use
// explicit IIDs (no IID_PPV_ARGS), so no shell template deduces IUnknown.
#include <shobjidl_core.h>

#include <filesystem>

#pragma comment(lib, "Ole32.lib")
#pragma comment(lib, "Shell32.lib")

using namespace anka::Core::Object;
using namespace anka::Core::IO;
using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Storage::Pickers;

// -----------------------------------------------------------------------------
// Classic Common-Item-Dialog helpers (the Open picker) — small Win32/COM steps,
// each one job, so the modal dialog can start at an arbitrary remembered folder.
// -----------------------------------------------------------------------------
namespace
{
	// Join the valid dotted extensions into a dialog pattern, e.g.
	// {L".obj", L".fbx"} -> L"*.obj;*.fbx". Anything not a ".ext" is skipped.
	std::wstring buildSpecPattern(const std::vector<std::wstring>& formats)
	{
		std::wstring pattern;

		for (const std::wstring& extension : formats)
			if (extension.size() >= 2 && extension.front() == L'.')
				pattern += (pattern.empty() ? L"*" : L";*") + extension;

		return pattern;
	}

	void applyFileTypes(const winrt::com_ptr<IFileOpenDialog>& dialog, const std::wstring& pattern)
	{
		const COMDLG_FILTERSPEC specs[] {
			{L"3D Models", pattern.empty() ? L"*.*" : pattern.c_str()},
			{L"All Files", L"*.*"}};

		dialog->SetFileTypes(ARRAYSIZE(specs), specs);
	}

	// Point the dialog at 'directory' when it names a real folder; a missing or
	// bad path is left to the dialog's own default. Best-effort, never throws.
	void applyInitialFolder(const winrt::com_ptr<IFileOpenDialog>& dialog, const std::wstring& directory)
	{
		if (directory.empty() || !std::filesystem::is_directory(directory))
			return;

		winrt::com_ptr<IShellItem> folder;
		if (SUCCEEDED(SHCreateItemFromParsingName(directory.c_str(), nullptr, IID_IShellItem, folder.put_void())))
			dialog->SetFolder(folder.get());
	}

	std::wstring chosenPath(const winrt::com_ptr<IFileOpenDialog>& dialog)
	{
		winrt::com_ptr<IShellItem> item;
		if (FAILED(dialog->GetResult(item.put())))
			return {};

		PWSTR raw {nullptr};
		if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw)) || !raw)
			return {};

		std::wstring path {raw};
		CoTaskMemFree(raw);
		return path;
	}

	// Modal Open dialog parented to 'owner', started at 'initialDirectory'.
	// Returns the chosen path, empty on cancel. Synchronous: Show pumps its own
	// message loop, so the owner thread stays responsive while it is open.
	std::wstring showOpenDialog(HWND owner, const std::vector<std::wstring>& formats, const std::wstring& initialDirectory)
	{
		winrt::com_ptr<IFileOpenDialog> dialog;
		if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, dialog.put_void())))
			return {};

		FILEOPENDIALOGOPTIONS options {};
		dialog->GetOptions(&options);
		dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST);

		applyFileTypes(dialog, buildSpecPattern(formats));
		applyInitialFolder(dialog, initialDirectory);

		return SUCCEEDED(dialog->Show(owner)) ? chosenPath(dialog) : std::wstring {};
	}
}

// -----------------------------------------------------------------------------
// OFilePicker::Impl Definition
// -----------------------------------------------------------------------------
struct OFilePicker::Impl
{
	ObjectIdentity m_identity {L"FilePickerObject"};
	HWND           m_owner {NULL};

	const std::wstring& getObjectName(void) const
	{
		return m_identity.name();
	}

	void setObjectName(const std::wstring& name)
	{
		m_identity.setName(name);
	}

	std::uint64_t getObjectId(void) const
	{
		return m_identity.id();
	}

	void setOwner(HWND owner)
	{
		m_owner = owner;
	}

	// On desktop the pickers have no implicit window to anchor to, so each must
	// be associated with the owner HWND or its PickAsync call throws. Taking
	// IInspectable lets one anchor serve both the open and the save picker.
	void anchorToOwner(const winrt::Windows::Foundation::IInspectable& picker) const
	{
		check_hresult(picker.as<::IInitializeWithWindow>()->Initialize(m_owner));
	}

	// A FileTypeFilter entry must be "*" or a single ".ext": one leading dot then
	// a run of characters legal in an extension (no second dot, no wildcard, no
	// path/reserved characters). WinRT throws E_INVALIDARG on anything else.
	static bool isValidFilter(const std::wstring& extension)
	{
		if (extension == L"*")
			return true;

		if (extension.size() < 2 || extension.front() != L'.')
			return false;

		return extension.find_first_of(L"\\/:*?\"<>|.", 1) == std::wstring::npos;
	}

	// Keep only valid entries; a malformed one (e.g. a backend's ".mesh.xml")
	// would otherwise make PickSingleFileAsync throw. An empty or all-invalid
	// list falls back to "*", since the filter needs at least one entry.
	static void applyFilters(const FileOpenPicker& picker, const std::vector<std::wstring>& formats)
	{
		auto filter = picker.FileTypeFilter();

		for (const auto& format : formats)
			if (isValidFilter(format))
				filter.Append(hstring {format});

		if (filter.Size() == 0)
			filter.Append(L"*");
	}

	FileOpenPicker makePicker(const std::vector<std::wstring>& formats)
	{
		FileOpenPicker picker;
		anchorToOwner(picker);
		picker.SuggestedStartLocation(PickerLocationId::Desktop);
		picker.ViewMode(PickerViewMode::Thumbnail);
		applyFilters(picker, formats);
		return picker;
	}

	// The Open picker runs through the classic IFileOpenDialog (not the WinRT
	// FileOpenPicker) so it can honor a remembered start folder. Synchronous on
	// the caller's thread; co_return keeps the existing IAsyncOperation contract.
	IAsyncOperation<hstring> pickFile(const std::vector<std::wstring>& formats, const std::wstring& initialDirectory)
	{
		co_return hstring {showOpenDialog(m_owner, formats, initialDirectory)};
	}

	// FileTypeChoices must contain at least one labeled type, or the picker
	// throws E_INVALIDARG — hence one mandatory typeName/extension pair.
	FileSavePicker makeSavePicker(const std::wstring& typeName,
	                              const std::wstring& extension,
	                              const std::wstring& suggestedName)
	{
		FileSavePicker picker;
		anchorToOwner(picker);
		picker.SuggestedStartLocation(PickerLocationId::DocumentsLibrary);
		picker.SuggestedFileName(hstring {suggestedName});
		picker.FileTypeChoices().Insert(hstring {typeName},
		                                winrt::single_threaded_vector<hstring>({hstring {extension}}));
		return picker;
	}

	IAsyncOperation<hstring> pickSaveFile(const std::wstring& typeName,
	                                      const std::wstring& extension,
	                                      const std::wstring& suggestedName)
	{
		FileSavePicker picker {makeSavePicker(typeName, extension, suggestedName)};

		StorageFile file {co_await picker.PickSaveFileAsync()};

		// Return the full path, or an empty string if the user canceled.
		co_return (file != nullptr) ? file.Path() : hstring{};
	}

	// FileTypeChoices preserves insertion order, so the caller's first type is
	// the dialog's default.
	static void applyTypeChoices(const FileSavePicker& picker, const std::vector<SaveFileType>& types)
	{
		for (const auto& type : types) {
			picker.FileTypeChoices().Insert(hstring {type.typeName},
			                                winrt::single_threaded_vector<hstring>({hstring {type.extension}}));
		}
	}

	FileSavePicker makeMultiTypeSavePicker(const std::vector<SaveFileType>& types,
	                                       const std::wstring& suggestedName)
	{
		FileSavePicker picker;
		anchorToOwner(picker);
		picker.SuggestedStartLocation(PickerLocationId::Desktop);
		picker.SuggestedFileName(hstring {suggestedName});
		applyTypeChoices(picker, types);
		return picker;
	}

	IAsyncOperation<hstring> pickSaveFileAs(const std::vector<SaveFileType>& types,
	                                        const std::wstring& suggestedName)
	{
		// No offerable type = nothing the dialog could enforce; treat as cancel
		// (an empty FileTypeChoices would throw E_INVALIDARG).
		if (types.empty())
			co_return hstring {};

		FileSavePicker picker {makeMultiTypeSavePicker(types, suggestedName)};

		StorageFile file {co_await picker.PickSaveFileAsync()};

		co_return (file != nullptr) ? file.Path() : hstring{};
	}
};

// -----------------------------------------------------------------------------
// OFilePicker Implementation
// -----------------------------------------------------------------------------
OFilePicker::OFilePicker() :
	m_pImpl {std::make_unique<Impl>()}
{}
// -----------------------------------------------------------------------------
OFilePicker::~OFilePicker() noexcept = default;
// -----------------------------------------------------------------------------
OFilePicker& OFilePicker::getInstance()
{
	static OFilePicker s_instance;
	return s_instance;
}
// -----------------------------------------------------------------------------
const std::wstring& OFilePicker::getName(void) const
{
	return m_pImpl->getObjectName();
}
// -----------------------------------------------------------------------------
void OFilePicker::setName(const std::wstring& name)
{
	m_pImpl->setObjectName(name);
}
// -----------------------------------------------------------------------------
std::uint64_t OFilePicker::getId(void) const
{
	return m_pImpl->getObjectId();
}
// -----------------------------------------------------------------------------
void OFilePicker::setOwner(HWND owner)
{
	m_pImpl->setOwner(owner);
}
// -----------------------------------------------------------------------------
FileOpenPicker OFilePicker::makePicker(const std::vector<std::wstring>& formats)
{
	return m_pImpl->makePicker(formats);
}
// -----------------------------------------------------------------------------
IAsyncOperation<hstring> OFilePicker::pickFile(const std::vector<std::wstring>& formats,
                                               const std::wstring& initialDirectory)
{
	return m_pImpl->pickFile(formats, initialDirectory);
}
// -----------------------------------------------------------------------------
IAsyncOperation<hstring> OFilePicker::pickSaveFile(const std::wstring& typeName,
                                                   const std::wstring& extension,
                                                   const std::wstring& suggestedName)
{
	return m_pImpl->pickSaveFile(typeName, extension, suggestedName);
}
// -----------------------------------------------------------------------------
IAsyncOperation<hstring> OFilePicker::pickSaveFileAs(const std::vector<SaveFileType>& types,
                                                     const std::wstring& suggestedName)
{
	return m_pImpl->pickSaveFileAs(types, suggestedName);
}
// -----------------------------------------------------------------------------
