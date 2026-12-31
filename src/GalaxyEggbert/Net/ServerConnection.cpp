#include <GalaxyEggbert/Net/ServerConnection.hpp>

#include <curl/curl.h>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <utility>

namespace GalaxyEggbert::Net::Server
{
    namespace
    {
        constexpr std::size_t kLongestAnswer = 65536; // the protocol's
        constexpr long kConnectMilliseconds = 5000;
        constexpr long kAnswerMilliseconds = 10000;

        struct EasyDeleter
        {
            void operator()(CURL* curl) const { curl_easy_cleanup(curl); }
        };
        using CurlPointer = std::unique_ptr<CURL, EasyDeleter>;

        // A file with the certificates of the authorities to trust; empty: libcurl knows itself (Windows).
        std::string Certificates()
        {
            if (const char* file = std::getenv("GALAXY_NET_CERTIFICATES"); file != nullptr && *file != '\0')
            {
                return file;
            }
#if !defined(_WIN32)
            // Every distribution has it elsewhere.
            for (const char* file : {"/etc/ssl/certs/ca-certificates.crt",                // Debian, Ubuntu, Arch, Gentoo
                                     "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem", // Fedora, Red Hat
                                     "/etc/pki/tls/certs/ca-bundle.crt",                  // the older ones of them
                                     "/etc/ssl/ca-bundle.pem",                            // openSUSE
                                     "/etc/ssl/cert.pem"})                                // Alpine
            {
                std::error_code error;
                if (std::filesystem::exists(file, error))
                {
                    return file;
                }
            }
#endif
            return {};
        }

        // libcurl asks now and then whether to go on.
        int GoesOn(void* stop, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
        {
            return static_cast<const std::stop_token*>(stop)->stop_requested() ? 1 : 0;
        }

        // What both kinds of connection have in common. @p stop has to live as long as the connection.
        CurlPointer Open(const std::string& url, const char* protocols, const std::stop_token& stop)
        {
            static const CURLcode started = curl_global_init(CURL_GLOBAL_DEFAULT);
            CurlPointer curl(started == CURLE_OK ? curl_easy_init() : nullptr);
            if (curl == nullptr)
            {
                throw Error(kNoConnection);
            }
            CURL* c = curl.get();
            curl_easy_setopt(c, CURLOPT_URL, url.c_str());
            curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, protocols);
            curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 0L);
            curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
            curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
            curl_easy_setopt(c, CURLOPT_SSLVERSION, static_cast<long>(CURL_SSLVERSION_TLSv1_2)); // or newer
            // Windows asks whether a certificate was called back; when that cannot be found out, it counts.
            curl_easy_setopt(c, CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_REVOKE_BEST_EFFORT));
            if (const std::string certificates = Certificates(); !certificates.empty())
            {
                curl_easy_setopt(c, CURLOPT_CAINFO, certificates.c_str());
            }
            curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
            curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, kConnectMilliseconds);
            curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
            curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, &GoesOn);
            curl_easy_setopt(c, CURLOPT_XFERINFODATA, &stop);
            return curl;
        }

        [[noreturn]] void Throw(CURLcode code)
        {
            switch (code)
            {
            case CURLE_PEER_FAILED_VERIFICATION:
            case CURLE_SSL_CACERT_BADFILE:
                throw Error(kNotTrusted);
            case CURLE_SEND_ERROR:
            case CURLE_RECV_ERROR:
            case CURLE_GOT_NOTHING:
            case CURLE_PARTIAL_FILE:
                throw Error(kConnectionLost);
            case CURLE_WRITE_ERROR: // longer than any answer is
                throw Error(kBadAnswer);
            default:
                throw Error(kNoConnection);
            }
        }

        std::size_t Append(char* data, std::size_t, std::size_t size, void* answer)
        {
            auto& text = *static_cast<std::string*>(answer);
            if (text.size() + size > kLongestAnswer)
            {
                return 0; // ends the request
            }
            text.append(data, size);
            return size;
        }
    }

    // --- HTTPS ------------------------------------------------------------------------------------
    struct HttpsConnection::Impl
    {
        std::stop_token stop;
        CurlPointer curl;
        curl_slist* headers = nullptr;
        std::string answer;

        ~Impl() { curl_slist_free_all(headers); }
    };

    HttpsConnection::HttpsConnection(const Address& server, std::stop_token stop) : impl_(std::make_unique<Impl>())
    {
        impl_->stop = std::move(stop);
        impl_->curl = Open(server.control, server.encrypted ? "https" : "http", impl_->stop);
        impl_->headers = curl_slist_append(nullptr, "Content-Type: application/json");
        CURL* curl = impl_->curl.get();
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, impl_->headers);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &Append);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &impl_->answer);
    }

    HttpsConnection::~HttpsConnection() = default;

    std::string HttpsConnection::Post(const std::string& request)
    {
        CURL* curl = impl_->curl.get();
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, request.c_str());
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(request.size()));
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, kAnswerMilliseconds);
        impl_->answer.clear();
        if (const CURLcode code = curl_easy_perform(curl); code != CURLE_OK)
        {
            Throw(code);
        }
        // A refusal comes with another status than 200 and says why in the same way.
        return std::exchange(impl_->answer, {});
    }

    // --- WebSocket --------------------------------------------------------------------------------
    struct WebSocket::Impl
    {
        std::stop_token stop;
        CurlPointer curl;
        Message partial; // of the message now coming
    };

    WebSocket::WebSocket(const Address& server, std::stop_token stop) : impl_(std::make_unique<Impl>())
    {
        impl_->stop = std::move(stop);
        impl_->curl = Open(server.relay, server.encrypted ? "wss" : "ws", impl_->stop);
        CURL* curl = impl_->curl.get();
        curl_easy_setopt(curl, CURLOPT_CONNECT_ONLY, 2L); // up to the WebSocket's own greeting; the rest is ours
        curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, static_cast<long>(CURL_HTTP_VERSION_1_1));
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, kConnectMilliseconds);
        if (const CURLcode code = curl_easy_perform(curl); code != CURLE_OK)
        {
            Throw(code);
        }
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        if (status != 101)
        {
            throw Error(kBadAnswer);
        }
    }

    WebSocket::~WebSocket() = default;

    bool WebSocket::Send(std::span<const std::uint8_t> message, std::size_t& sent, bool text)
    {
        std::size_t now = 0;
        const CURLcode code = curl_ws_send(impl_->curl.get(), message.data() + sent, message.size() - sent, &now, 0,
                                           text ? CURLWS_TEXT : CURLWS_BINARY);
        if (code != CURLE_OK && code != CURLE_AGAIN)
        {
            Throw(code);
        }
        sent += now;
        return sent == message.size();
    }

    std::optional<WebSocket::Message> WebSocket::Receive()
    {
        while (true)
        {
            std::array<std::uint8_t, 4096> part;
            std::size_t size = 0;
            const curl_ws_frame* frame = nullptr;
            const CURLcode code = curl_ws_recv(impl_->curl.get(), part.data(), part.size(), &size, &frame);
            if (code == CURLE_AGAIN)
            {
                return std::nullopt;
            }
            if (code != CURLE_OK)
            {
                Throw(code);
            }
            if (frame == nullptr || (frame->flags & CURLWS_CLOSE) != 0)
            {
                throw Error(kConnectionLost);
            }
            if ((frame->flags & (CURLWS_TEXT | CURLWS_BINARY)) == 0)
            {
                continue; // a ping, which libcurl answers itself
            }
            Message& message = impl_->partial;
            message.text = (frame->flags & CURLWS_TEXT) != 0;
            message.bytes.insert(message.bytes.end(), part.begin(), part.begin() + static_cast<std::ptrdiff_t>(size));
            if (message.bytes.size() > kLongestAnswer)
            {
                throw Error(kBadAnswer);
            }
            if (frame->bytesleft == 0 && (frame->flags & CURLWS_CONT) == 0)
            {
                return std::exchange(message, {});
            }
        }
    }

    std::uintptr_t WebSocket::Socket() const
    {
        curl_socket_t socket = CURL_SOCKET_BAD;
        curl_easy_getinfo(impl_->curl.get(), CURLINFO_ACTIVESOCKET, &socket);
        return static_cast<std::uintptr_t>(socket);
    }
}
