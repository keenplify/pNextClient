#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <competitive16/image.h>

namespace competitive16
{
    struct HttpRequest
    {
        // "GET" or "POST".
        std::string method;
        std::string path;

        // Sent as JSON when not empty.
        std::string body;

        // The session token for an account request; empty for none.
        std::string bearer;

        // Not 0 for a picture: the answer is decoded and scaled to fit this many pixels a side.
        int image_max_side{};
    };

    struct HttpResult
    {
        // False when no answer arrived: no network, a timeout, an answer over the size limit.
        bool completed{};
        int status{};

        // Empty for a picture request.
        std::string body;

        // The decoded picture of a picture request; empty when it could not be decoded.
        Image image;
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
        bool Send(HttpRequest request);
        bool is_requesting() const;
        std::optional<HttpResult> TakeHttpResult();

        // Opening an open socket closes it first.
        void OpenSocket(std::string_view path);
        void CloseSocket();
        bool SendText(std::string_view text);
        std::vector<SocketEvent> TakeSocketEvents();
    };
} // namespace competitive16
