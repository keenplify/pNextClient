#include "local_previews.h"

#include <string_view>

#include <windows.h>

namespace competitive16
{
    bool LoadLocalPreview(const std::string& map_id, int max_side, Image& out)
    {
        HMODULE module = nullptr;

        // The pictures are resources of the module this code is in, named by map id.
        if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                (LPCSTR)&LoadLocalPreview, &module))
        {
            return false;
        }

        HRSRC resource = FindResourceA(module, map_id.c_str(), (LPCSTR)RT_RCDATA);

        if (resource == nullptr)
        {
            return false;
        }

        HGLOBAL loaded = LoadResource(module, resource);
        const char* data = loaded != nullptr ? (const char*)LockResource(loaded) : nullptr;

        if (data == nullptr)
        {
            return false;
        }

        return DecodeImage(std::string_view(data, SizeofResource(module, resource)), max_side, out);
    }

    bool LoadRankSheet(int max_side, Image& out)
    {
        return LoadLocalPreview("competitive16_ranks", max_side, out);
    }
} // namespace competitive16
