#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace competitive16
{
    struct HttpResult
    {
        // False when no answer arrived: no network, a timeout, an answer over the size limit.
        bool completed{};
        int status{};
        std::string body;
    };

    struct SocketEvent
    {
        enum class Kind
        {
            Opened,
            Message,
            Closed,
        };

        Kind kind{};
        std::string text;
    };

    // One HTTPS request at a time and one WebSocket to a backend host, both on port 443. The work
    // runs on its own threads; the owner collects the outcome with the Take functions, so every
    // callback into game code happens on the thread that polls.
    class BackendConnection
    {
    public:
        struct State;

    private:
        std::shared_ptr<State> state_;

    public:
        explicit BackendConnection(std::string_view host);
        ~BackendConnection();

        BackendConnection(const BackendConnection&) = delete;
        BackendConnection& operator=(const BackendConnection&) = delete;

        // False while an earlier request is still running.
        bool PostJson(std::string_view path, std::string body);
        bool is_requesting() const;
        std::optional<HttpResult> TakeHttpResult();

        // Opening an open socket closes it first.
        void OpenSocket(std::string_view path);
        void CloseSocket();
        bool SendText(std::string_view text);
        std::vector<SocketEvent> TakeSocketEvents();
    };
} // namespace competitive16
