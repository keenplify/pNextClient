#include <competitive16/BackendConnection.h>

#include <cstdint>
#include <mutex>
#include <thread>
#include <utility>

#include <windows.h>
#include <winhttp.h>

namespace competitive16
{
    namespace
    {
        constexpr wchar_t kUserAgent[] = L"pNextClient";
        constexpr INTERNET_PORT kPort = 443;

        constexpr int kResolveTimeoutMs = 10000;
        constexpr int kConnectTimeoutMs = 10000;
        constexpr int kSendTimeoutMs = 10000;
        constexpr int kReceiveTimeoutMs = 15000;

        // The largest answer is the map catalog.
        constexpr size_t kMaxHttpBodySize = 1024 * 1024;

        // The backend accepts map pictures of up to 5 MiB.
        constexpr size_t kMaxImageBodySize = 6 * 1024 * 1024;

        // The largest message the tab reads is a finished match's score table.
        constexpr size_t kMaxSocketMessageSize = 1024 * 1024;
        constexpr size_t kSocketReadSize = 16 * 1024;

        // A poller that stopped collecting must not let the backend fill memory.
        constexpr size_t kMaxPendingSocketEvents = 512;

        // Hosts and paths are ASCII by contract.
        std::wstring Widen(std::string_view text)
        {
            return std::wstring(text.begin(), text.end());
        }

        void CloseInternetHandle(HINTERNET& handle)
        {
            if (handle != nullptr)
            {
                WinHttpCloseHandle(handle);
                handle = nullptr;
            }
        }

        // The handles of one request, closed in the order WinHTTP requires. A member set to null
        // was closed by someone else.
        struct Request
        {
            HINTERNET session{};
            HINTERNET connect{};
            HINTERNET request{};

            ~Request()
            {
                CloseInternetHandle(request);
                CloseInternetHandle(connect);
                CloseInternetHandle(session);
            }
        };

        bool OpenRequest(const std::wstring& host, const wchar_t* verb, const std::wstring& path, Request& out)
        {
            out.session = WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                WINHTTP_NO_PROXY_BYPASS, 0);

            if (out.session == nullptr)
            {
                return false;
            }

            WinHttpSetTimeouts(out.session, kResolveTimeoutMs, kConnectTimeoutMs, kSendTimeoutMs, kReceiveTimeoutMs);

            out.connect = WinHttpConnect(out.session, host.c_str(), kPort, 0);

            if (out.connect == nullptr)
            {
                return false;
            }

            out.request = WinHttpOpenRequest(out.connect, verb, path.c_str(), nullptr, WINHTTP_NO_REFERER,
                WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);

            return out.request != nullptr;
        }
    } // namespace

    // Shared with the worker threads. A worker publishes the handle it is blocked on; the owner
    // cancels the worker by closing that handle, and whoever clears the field closes the handle.
    struct BackendConnection::State
    {
        std::wstring host;
        std::mutex mutex;
        bool cancelled{};

        std::thread http_thread;
        bool requesting{};
        HINTERNET http_request{};
        std::optional<HttpResult> http_result;

        std::thread socket_thread;
        uint64_t socket_generation{};
        HINTERNET socket_upgrade{};
        HINTERNET socket{};
        std::vector<SocketEvent> socket_events;
    };

    namespace
    {
        // Publishes the request so the owner can cancel it; false when the owner already gave up.
        bool Publish(BackendConnection::State& state, HINTERNET BackendConnection::State::* slot, HINTERNET handle)
        {
            std::lock_guard lock(state.mutex);

            if (state.cancelled)
            {
                return false;
            }

            state.*slot = handle;

            return true;
        }

        // True when the handle is still this worker's to close.
        bool Withdraw(BackendConnection::State& state, HINTERNET BackendConnection::State::* slot, HINTERNET handle)
        {
            std::lock_guard lock(state.mutex);

            if (state.*slot != handle)
            {
                return false;
            }

            state.*slot = nullptr;

            return true;
        }

        bool ReadBody(HINTERNET request, size_t max_size, std::string& body)
        {
            char buffer[4096];

            for (;;)
            {
                DWORD read = 0;

                if (!WinHttpReadData(request, buffer, sizeof(buffer), &read))
                {
                    return false;
                }

                if (read == 0)
                {
                    return true;
                }

                if (body.size() + read > max_size)
                {
                    return false;
                }

                body.append(buffer, read);
            }
        }

        HttpResult Perform(BackendConnection::State& state, const HttpRequest& sent)
        {
            Request handles;
            HttpResult result;
            std::wstring headers;
            const std::string& body = sent.body;

            if (!body.empty())
            {
                headers += L"Content-Type: application/json\r\n";
            }

            if (!sent.bearer.empty())
            {
                headers += L"Authorization: Bearer " + Widen(sent.bearer) + L"\r\n";
            }

            if (!OpenRequest(state.host, Widen(sent.method).c_str(), Widen(sent.path), handles))
            {
                return result;
            }

            HINTERNET request = handles.request;

            if (!Publish(state, &BackendConnection::State::http_request, request))
            {
                return result;
            }

            DWORD status = 0;
            DWORD status_size = sizeof(status);
            bool answered =
                WinHttpSendRequest(request, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(),
                    (DWORD)headers.size(), body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)body.data(),
                    (DWORD)body.size(), (DWORD)body.size(), 0) &&
                WinHttpReceiveResponse(request, nullptr) &&
                WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                    WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX) &&
                ReadBody(request, sent.image_max_side > 0 ? kMaxImageBodySize : kMaxHttpBodySize, result.body);

            // A request the owner cancelled is already closed.
            if (!Withdraw(state, &BackendConnection::State::http_request, request))
            {
                handles.request = nullptr;

                return HttpResult{};
            }

            if (!answered)
            {
                return HttpResult{};
            }

            result.completed = true;
            result.status = (int)status;

            if (sent.image_max_side > 0)
            {
                if (status == 200)
                {
                    DecodeImage(result.body, sent.image_max_side, result.image);
                }

                result.body.clear();
            }

            return result;
        }

        void PushSocketEvent(BackendConnection::State& state, uint64_t generation, SocketEvent::Kind kind,
            std::string text)
        {
            std::lock_guard lock(state.mutex);

            if (state.socket_generation == generation)
            {
                state.socket_events.push_back(SocketEvent{kind, std::move(text)});
            }
        }

        bool HasRoomForSocketEvents(BackendConnection::State& state)
        {
            std::lock_guard lock(state.mutex);

            return state.socket_events.size() < kMaxPendingSocketEvents;
        }

        HINTERNET UpgradeToSocket(BackendConnection::State& state, const std::wstring& path)
        {
            Request handles;

            if (!OpenRequest(state.host, L"GET", path, handles))
            {
                return nullptr;
            }

            HINTERNET request = handles.request;

            if (!WinHttpSetOption(request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0) ||
                !Publish(state, &BackendConnection::State::socket_upgrade, request))
            {
                return nullptr;
            }

            bool upgraded = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0,
                                0) &&
                            WinHttpReceiveResponse(request, nullptr);

            if (!Withdraw(state, &BackendConnection::State::socket_upgrade, request))
            {
                handles.request = nullptr;

                return nullptr;
            }

            if (!upgraded)
            {
                return nullptr;
            }

            return WinHttpWebSocketCompleteUpgrade(request, 0);
        }

        void ReadSocket(BackendConnection::State& state, uint64_t generation, HINTERNET socket)
        {
            std::string buffer(kSocketReadSize, '\0');
            std::string message;

            for (;;)
            {
                DWORD read = 0;
                WINHTTP_WEB_SOCKET_BUFFER_TYPE type{};

                if (WinHttpWebSocketReceive(socket, buffer.data(), (DWORD)buffer.size(), &read, &type) != NO_ERROR)
                {
                    return;
                }

                if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE)
                {
                    return;
                }

                bool text = type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE ||
                            type == WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE;
                bool complete = type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE ||
                                type == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE;

                if (text)
                {
                    if (message.size() + read > kMaxSocketMessageSize)
                    {
                        return;
                    }

                    message.append(buffer.data(), read);
                }

                if (!complete)
                {
                    continue;
                }

                // The backend sends text only; a binary message is dropped.
                if (text)
                {
                    if (!HasRoomForSocketEvents(state))
                    {
                        return;
                    }

                    PushSocketEvent(state, generation, SocketEvent::Kind::Message, std::move(message));
                }

                message.clear();
            }
        }

        void RunSocket(std::shared_ptr<BackendConnection::State> state, std::wstring path, uint64_t generation)
        {
            HINTERNET socket = UpgradeToSocket(*state, path);

            if (socket != nullptr && !Publish(*state, &BackendConnection::State::socket, socket))
            {
                WinHttpCloseHandle(socket);
                socket = nullptr;
            }

            if (socket != nullptr)
            {
                PushSocketEvent(*state, generation, SocketEvent::Kind::Opened, {});
                ReadSocket(*state, generation, socket);

                if (Withdraw(*state, &BackendConnection::State::socket, socket))
                {
                    WinHttpCloseHandle(socket);
                }
            }

            PushSocketEvent(*state, generation, SocketEvent::Kind::Closed, {});
        }
    } // namespace

    BackendConnection::BackendConnection(std::string_view host) :
        state_(std::make_shared<State>())
    {
        state_->host = Widen(host);
    }

    BackendConnection::~BackendConnection()
    {
        {
            std::lock_guard lock(state_->mutex);

            state_->cancelled = true;
            CloseInternetHandle(state_->http_request);
            CloseInternetHandle(state_->socket_upgrade);
            CloseInternetHandle(state_->socket);
        }

        if (state_->http_thread.joinable())
        {
            state_->http_thread.join();
        }

        if (state_->socket_thread.joinable())
        {
            state_->socket_thread.join();
        }
    }

    bool BackendConnection::Send(HttpRequest request)
    {
        {
            std::lock_guard lock(state_->mutex);

            if (state_->requesting)
            {
                return false;
            }

            state_->requesting = true;
            state_->http_result.reset();
        }

        // The earlier request has delivered its result, so this returns at once.
        if (state_->http_thread.joinable())
        {
            state_->http_thread.join();
        }

        state_->http_thread = std::thread([state = state_, request = std::move(request)] {
            HttpResult result = Perform(*state, request);
            std::lock_guard lock(state->mutex);

            state->http_result = std::move(result);
        });

        return true;
    }

    bool BackendConnection::is_requesting() const
    {
        std::lock_guard lock(state_->mutex);

        return state_->requesting;
    }

    std::optional<HttpResult> BackendConnection::TakeHttpResult()
    {
        std::lock_guard lock(state_->mutex);

        if (!state_->http_result.has_value())
        {
            return std::nullopt;
        }

        state_->requesting = false;

        return std::exchange(state_->http_result, std::nullopt);
    }

    void BackendConnection::OpenSocket(std::string_view path)
    {
        CloseSocket();

        uint64_t generation;

        {
            std::lock_guard lock(state_->mutex);

            generation = state_->socket_generation;
        }

        state_->socket_thread = std::thread(RunSocket, state_, Widen(path), generation);
    }

    void BackendConnection::CloseSocket()
    {
        {
            std::lock_guard lock(state_->mutex);

            // Events of the socket being closed are no longer of interest.
            state_->socket_generation++;
            state_->socket_events.clear();
            CloseInternetHandle(state_->socket_upgrade);
            CloseInternetHandle(state_->socket);
        }

        if (state_->socket_thread.joinable())
        {
            state_->socket_thread.join();
        }
    }

    bool BackendConnection::SendText(std::string_view text)
    {
        std::lock_guard lock(state_->mutex);

        if (state_->socket == nullptr)
        {
            return false;
        }

        return WinHttpWebSocketSend(state_->socket, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, (PVOID)text.data(),
                   (DWORD)text.size()) == NO_ERROR;
    }

    std::vector<SocketEvent> BackendConnection::TakeSocketEvents()
    {
        std::lock_guard lock(state_->mutex);

        return std::exchange(state_->socket_events, {});
    }
} // namespace competitive16
