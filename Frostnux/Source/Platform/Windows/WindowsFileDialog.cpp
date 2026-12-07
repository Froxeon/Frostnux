#include "fxpch.h"

#ifdef FX_PLATFORM_WINDOWS

#include "Frostnux/Core/FileDialog.h"
#include <windows.h>
#include <commdlg.h>
#include <shobjidl.h>
#include <vector>

namespace Frostnux {

	namespace {

		std::wstring Utf8ToWide(const std::string& s)
		{
			if (s.empty()) return {};
			const int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
			if (len <= 0) return {};
			std::wstring out(static_cast<size_t>(len), L'\0');
			MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), len);
			return out;
		}

		std::string WideToUtf8(const wchar_t* s)
		{
			if (!s) return {};
			const int wlen = static_cast<int>(wcslen(s));
			if (wlen <= 0) return {};
			const int len = WideCharToMultiByte(CP_UTF8, 0, s, wlen, nullptr, 0, nullptr, nullptr);
			if (len <= 0) return {};
			std::string out(static_cast<size_t>(len), '\0');
			WideCharToMultiByte(CP_UTF8, 0, s, wlen, out.data(), len, nullptr, nullptr);
			return out;
		}

		std::wstring BuildFilter(const std::string& filter)
		{
			std::wstring out = Utf8ToWide(filter);
			for (wchar_t& c : out)
				if (c == L'|') c = L'\0';
			out += L'\0';
			out += L'\0';
			return out;
		}

		constexpr DWORD kMaxDialogPath = 32768;

	}

	std::string SaveFileDialog(const std::string& defaultName, const std::string& filter)
	{
		std::vector<wchar_t> buffer(kMaxDialogPath, L'\0');
		const std::wstring wName = Utf8ToWide(defaultName);
		if (!wName.empty())
			wcsncpy_s(buffer.data(), buffer.size(), wName.c_str(), _TRUNCATE);

		const std::wstring wFilter = BuildFilter(filter);

		OPENFILENAMEW ofn = {};
		ofn.lStructSize = sizeof(ofn);
		ofn.hwndOwner = nullptr;
		ofn.lpstrFilter = wFilter.c_str();
		ofn.lpstrFile = buffer.data();
		ofn.nMaxFile = static_cast<DWORD>(buffer.size());
		ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

		if (!GetSaveFileNameW(&ofn)) return {};
		return WideToUtf8(buffer.data());
	}

	std::string OpenFileDialog(const std::string& filter)
	{
		std::vector<wchar_t> buffer(kMaxDialogPath, L'\0');
		const std::wstring wFilter = BuildFilter(filter);

		OPENFILENAMEW ofn = {};
		ofn.lStructSize = sizeof(ofn);
		ofn.hwndOwner = nullptr;
		ofn.lpstrFilter = wFilter.c_str();
		ofn.lpstrFile = buffer.data();
		ofn.nMaxFile = static_cast<DWORD>(buffer.size());
		ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

		if (!GetOpenFileNameW(&ofn)) return {};
		return WideToUtf8(buffer.data());
	}

	std::string SelectFolderDialog()
	{
		HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
		bool bNeedUninitialize = SUCCEEDED(hr);

		std::string result = {};

		IFileOpenDialog* pFileOpen = nullptr;
		hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_IFileOpenDialog, reinterpret_cast<void**>(&pFileOpen));

		if (SUCCEEDED(hr))
		{
			DWORD dwOptions;
			if (SUCCEEDED(pFileOpen->GetOptions(&dwOptions)))
			{
				pFileOpen->SetOptions(dwOptions | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
			}

			pFileOpen->SetTitle(L"Select Folder");

			hr = pFileOpen->Show(nullptr);

			if (SUCCEEDED(hr))
			{
				IShellItem* pItem;
				hr = pFileOpen->GetResult(&pItem);
				if (SUCCEEDED(hr))
				{
					PWSTR pszFilePath;
					hr = pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszFilePath);
					if (SUCCEEDED(hr))
					{
						result = WideToUtf8(pszFilePath);
						CoTaskMemFree(pszFilePath);
					}
					pItem->Release();
				}
			}
			pFileOpen->Release();
		}

		if (bNeedUninitialize)
		{
			CoUninitialize();
		}

		return result;
	}

}

#endif
