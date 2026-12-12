#pragma once

#include <string>
#include <string_view>

// The player's session token between game runs, in the operating system's credential store.
namespace competitive16
{
    // Empty when nothing is saved or the store cannot be read.
    std::string LoadSessionToken();
    bool SaveSessionToken(std::string_view token);
    void ClearSessionToken();
} // namespace competitive16
