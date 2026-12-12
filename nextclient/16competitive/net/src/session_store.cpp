#include <competitive16/session_store.h>

#include <windows.h>
#include <wincred.h>

namespace competitive16
{
    namespace
    {
        constexpr wchar_t kCredentialName[] = L"pNextClient/1.6 Competitive session";

        // The backend issues no token longer than this.
        constexpr size_t kMaxTokenLength = 200;
    } // namespace

    std::string LoadSessionToken()
    {
        PCREDENTIALW credential = nullptr;
        std::string token;

        if (!CredReadW(kCredentialName, CRED_TYPE_GENERIC, 0, &credential))
        {
            return token;
        }

        if (credential->CredentialBlobSize <= kMaxTokenLength)
        {
            token.assign((const char*)credential->CredentialBlob, credential->CredentialBlobSize);
        }

        CredFree(credential);

        return token;
    }

    bool SaveSessionToken(std::string_view token)
    {
        if (token.empty() || token.size() > kMaxTokenLength)
        {
            return false;
        }

        CREDENTIALW credential{};
        wchar_t name[] = L"pNextClient/1.6 Competitive session";
        wchar_t user[] = L"1.6 Competitive";

        credential.Type = CRED_TYPE_GENERIC;
        credential.TargetName = name;
        credential.UserName = user;
        credential.CredentialBlobSize = (DWORD)token.size();
        credential.CredentialBlob = (LPBYTE)token.data();
        credential.Persist = CRED_PERSIST_LOCAL_MACHINE;

        return CredWriteW(&credential, 0) != FALSE;
    }

    void ClearSessionToken()
    {
        CredDeleteW(kCredentialName, CRED_TYPE_GENERIC, 0);
    }
} // namespace competitive16
