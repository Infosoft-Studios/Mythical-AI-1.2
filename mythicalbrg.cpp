// ============================================================================
// Mythical AI Global Connector
// mythicalbrg.cpp
//
// Windows-only connector for Mythical AI 1.2.
//
// Primary routes:
//
//   Freyku -> Claude Fable 5.2
//   Xire   -> Claude Opus 5.5
//
// Fallback route:
//
//   Primary Claude model
//          |
//          v
//   mythicalfallback.exe
//          |
//          +--> Claude Haiku 5.5
//          |
//          +--> Big Pickle through OpenCode
//
// Local server:
//
//   http://127.0.0.1:17841
//
// Endpoints:
//
//   GET  /
//   GET  /index.html
//   GET  /status
//   POST /message
//   OPTIONS *
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <array>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "Ws2_32.lib")

namespace fs = std::filesystem;


// ============================================================================
// CONFIGURATION
// ============================================================================

namespace MythicalConfig
{
    constexpr const char* VERSION =
        "1.2";

    constexpr const char* HOST =
        "127.0.0.1";

    constexpr unsigned short PORT =
        17841;

    constexpr const char* FREYKU_MODEL =
        "claude-fable-5-2";

    constexpr const char* XIRE_MODEL =
        "claude-opus-5-5";

    constexpr const char* FALLBACK_EXECUTABLE =
        "mythicalfallback.exe";

    constexpr std::size_t MAX_REQUEST_SIZE =
        1024 * 1024;
}


// ============================================================================
// RESULTS
// ============================================================================

struct ProcessResult
{
    int exitCode = -1;
    std::string output;

    bool success() const
    {
        return exitCode == 0;
    }
};


struct RoutingResult
{
    bool succeeded = false;
    bool usedFallback = false;

    std::string requestedModel;
    std::string backend;
    std::string content;
    std::string error;
};


// ============================================================================
// STRING HELPERS
// ============================================================================

std::string trim(
    const std::string& value
)
{
    const std::size_t first =
        value.find_first_not_of(
            " \t\r\n"
        );

    if (first == std::string::npos)
    {
        return {};
    }

    const std::size_t last =
        value.find_last_not_of(
            " \t\r\n"
        );

    return value.substr(
        first,
        last - first + 1
    );
}


std::string toLower(
    std::string value
)
{
    for (char& character : value)
    {
        character =
            static_cast<char>(
                std::tolower(
                    static_cast<unsigned char>(
                        character
                    )
                )
            );
    }

    return value;
}


// ============================================================================
// APPLICATION PATHS
// ============================================================================

fs::path getExecutableDirectory()
{
    std::vector<char> buffer(
        32768
    );

    const DWORD length =
        GetModuleFileNameA(
            nullptr,
            buffer.data(),
            static_cast<DWORD>(
                buffer.size()
            )
        );

    if (
        length == 0 ||
        length >= buffer.size()
    )
    {
        return {};
    }

    return fs::path(
        std::string(
            buffer.data(),
            length
        )
    ).parent_path();
}


fs::path getInterfacePath()
{
    const fs::path root =
        getExecutableDirectory();

    if (root.empty())
    {
        return {};
    }

    return root /
        "interface" /
        "interface.html";
}


fs::path getFallbackPath()
{
    const fs::path root =
        getExecutableDirectory();

    if (root.empty())
    {
        return {};
    }

    return root /
        MythicalConfig::FALLBACK_EXECUTABLE;
}


std::string loadTextFile(
    const fs::path& path
)
{
    std::ifstream file(
        path,
        std::ios::binary
    );

    if (!file)
    {
        return {};
    }

    std::ostringstream contents;

    contents << file.rdbuf();

    return contents.str();
}


// ============================================================================
// JSON HELPERS
// ============================================================================

std::string jsonEscape(
    const std::string& input
)
{
    std::ostringstream output;

    const char* hexadecimal =
        "0123456789abcdef";

    for (unsigned char character : input)
    {
        switch (character)
        {
            case '"':
                output << "\\\"";
                break;

            case '\\':
                output << "\\\\";
                break;

            case '\b':
                output << "\\b";
                break;

            case '\f':
                output << "\\f";
                break;

            case '\n':
                output << "\\n";
                break;

            case '\r':
                output << "\\r";
                break;

            case '\t':
                output << "\\t";
                break;

            default:
            {
                if (character < 0x20)
                {
                    output
                        << "\\u00"
                        << hexadecimal[
                            (character >> 4) & 0x0F
                        ]
                        << hexadecimal[
                            character & 0x0F
                        ];
                }
                else
                {
                    output <<
                        static_cast<char>(
                            character
                        );
                }

                break;
            }
        }
    }

    return output.str();
}


std::string jsonStringValue(
    const std::string& json,
    const std::string& key
)
{
    const std::string marker =
        "\"" + key + "\"";

    std::size_t position =
        json.find(
            marker
        );

    if (position == std::string::npos)
    {
        return {};
    }

    position =
        json.find(
            ':',
            position + marker.size()
        );

    if (position == std::string::npos)
    {
        return {};
    }

    position =
        json.find(
            '"',
            position + 1
        );

    if (position == std::string::npos)
    {
        return {};
    }

    ++position;

    std::string value;
    bool escaped = false;

    while (position < json.size())
    {
        const char character =
            json[position++];

        if (escaped)
        {
            switch (character)
            {
                case '"':
                    value += '"';
                    break;

                case '\\':
                    value += '\\';
                    break;

                case '/':
                    value += '/';
                    break;

                case 'b':
                    value += '\b';
                    break;

                case 'f':
                    value += '\f';
                    break;

                case 'n':
                    value += '\n';
                    break;

                case 'r':
                    value += '\r';
                    break;

                case 't':
                    value += '\t';
                    break;

                default:
                    value += character;
                    break;
            }

            escaped = false;

            continue;
        }

        if (character == '\\')
        {
            escaped = true;

            continue;
        }

        if (character == '"')
        {
            return value;
        }

        value += character;
    }

    return {};
}


bool jsonBooleanValue(
    const std::string& json,
    const std::string& key,
    bool defaultValue = false
)
{
    const std::string marker =
        "\"" + key + "\"";

    std::size_t position =
        json.find(
            marker
        );

    if (position == std::string::npos)
    {
        return defaultValue;
    }

    position =
        json.find(
            ':',
            position + marker.size()
        );

    if (position == std::string::npos)
    {
        return defaultValue;
    }

    ++position;

    while (
        position < json.size() &&
        std::isspace(
            static_cast<unsigned char>(
                json[position]
            )
        )
    )
    {
        ++position;
    }

    if (
        json.compare(
            position,
            4,
            "true"
        ) == 0
    )
    {
        return true;
    }

    if (
        json.compare(
            position,
            5,
            "false"
        ) == 0
    )
    {
        return false;
    }

    return defaultValue;
}


// ============================================================================
// WINDOWS COMMAND ARGUMENT
// ============================================================================

std::string quoteWindowsArgument(
    const std::string& input
)
{
    std::string result =
        "\"";

    unsigned int backslashes =
        0;

    for (char character : input)
    {
        if (character == '\\')
        {
            ++backslashes;

            continue;
        }

        if (character == '"')
        {
            result.append(
                backslashes * 2 + 1,
                '\\'
            );

            result += '"';

            backslashes = 0;

            continue;
        }

        result.append(
            backslashes,
            '\\'
        );

        backslashes = 0;

        result += character;
    }

    result.append(
        backslashes * 2,
        '\\'
    );

    result += '"';

    return result;
}


// ============================================================================
// PROCESS EXECUTION
// ============================================================================

ProcessResult runCommand(
    const std::string& command,
    bool captureStandardError = true
)
{
    ProcessResult result;

    const std::string finalCommand =
        command +
        (
            captureStandardError
                ? " 2>&1"
                : " 2>nul"
        );

    FILE* pipe =
        _popen(
            finalCommand.c_str(),
            "r"
        );

    if (!pipe)
    {
        result.output =
            "The process could not be started.";

        return result;
    }

    std::array<char, 4096> buffer{};

    while (
        std::fgets(
            buffer.data(),
            static_cast<int>(
                buffer.size()
            ),
            pipe
        ) != nullptr
    )
    {
        result.output +=
            buffer.data();
    }

    result.exitCode =
        _pclose(
            pipe
        );

    result.output =
        trim(
            result.output
        );

    return result;
}


// ============================================================================
// COMMAND AVAILABILITY
// ============================================================================

bool commandExists(
    const std::string& command
)
{
    const std::string check =
        "where "
        + command
        + " >nul 2>nul";

    return std::system(
        check.c_str()
    ) == 0;
}


// ============================================================================
// CLAUDE CONNECTOR
// ============================================================================

class ClaudeConnector
{
public:

    bool installed() const
    {
        return commandExists(
            "claude"
        );
    }


    bool authenticated() const
    {
        if (!installed())
        {
            return false;
        }

        return std::system(
            "claude auth status >nul 2>nul"
        ) == 0;
    }


    bool login() const
    {
        if (!installed())
        {
            return false;
        }

        const int result =
            std::system(
                "claude auth login"
            );

        return (
            result == 0 &&
            authenticated()
        );
    }


    ProcessResult generate(
        const std::string& model,
        const std::string& effort,
        const std::string& message
    ) const
    {
        if (!installed())
        {
            return {
                1,
                "Claude Code is not installed."
            };
        }

        if (!authenticated())
        {
            return {
                1,
                "Claude Code is not authenticated. "
                "Run: claude auth login"
            };
        }

        std::string command =
            "claude -p "
            + quoteWindowsArgument(
                message
            )
            + " --model "
            + quoteWindowsArgument(
                model
            );

        if (!effort.empty())
        {
            command +=
                " --effort "
                + quoteWindowsArgument(
                    effort
                );
        }

        return runCommand(
            command
        );
    }
};


// ============================================================================
// FALLBACK CONNECTOR
// ============================================================================

class FallbackConnector
{
public:

    bool installed() const
    {
        const fs::path executable =
            getFallbackPath();

        return (
            !executable.empty() &&
            fs::exists(executable)
        );
    }


    RoutingResult generate(
        const std::string& requestedModel,
        const std::string& prompt
    ) const
    {
        RoutingResult result;

        result.requestedModel =
            requestedModel;

        result.usedFallback =
            true;

        if (!installed())
        {
            result.error =
                "Mythical's fallback executable is missing.";

            return result;
        }

        const fs::path executable =
            getFallbackPath();

        const std::string command =
            quoteWindowsArgument(
                executable.string()
            )
            + " "
            + quoteWindowsArgument(
                prompt
            );

        // fallback.cpp writes JSON to stdout and diagnostic
        // text to stderr. Suppress stderr here so the JSON
        // result remains parseable.

        const ProcessResult process =
            runCommand(
                command,
                false
            );

        const bool succeeded =
            jsonBooleanValue(
                process.output,
                "success",
                false
            );

        result.succeeded =
            succeeded;

        result.backend =
            jsonStringValue(
                process.output,
                "backend"
            );

        if (succeeded)
        {
            result.content =
                jsonStringValue(
                    process.output,
                    "content"
                );

            if (result.backend.empty())
            {
                result.backend =
                    "Fallback backend";
            }

            if (result.content.empty())
            {
                result.succeeded =
                    false;

                result.error =
                    "The fallback backend returned no content.";
            }

            return result;
        }

        result.error =
            jsonStringValue(
                process.output,
                "error"
            );

        if (result.error.empty())
        {
            result.error =
                process.output.empty()
                    ? "The Mythical fallback system failed."
                    : process.output;
        }

        return result;
    }
};


// ============================================================================
// MYTHICAL ROUTER
// ============================================================================

class MythicalRouter
{
private:

    ClaudeConnector claude;
    FallbackConnector fallback;


    std::string createPrompt(
        const std::string& requestedModel,
        const std::string& userMessage
    ) const
    {
        if (requestedModel == "freyku")
        {
            return
                "You are Freyku, a model interface in the "
                "Mythical AI family created by Infosoft. "
                "Be precise, practical and strong at reasoning, "
                "software engineering, Roblox development, game "
                "development and debugging.\n\n"
                "User message:\n"
                + userMessage;
        }

        return
            "You are Xire, a model interface in the "
            "Mythical AI family created by Infosoft. "
            "Focus on deep reasoning, complex programming, "
            "debugging, architecture and technical work.\n\n"
            "User message:\n"
            + userMessage;
    }


public:

    RoutingResult generate(
        const std::string& requestedModel,
        std::string effort,
        const std::string& userMessage
    )
    {
        RoutingResult result;

        result.requestedModel =
            requestedModel;

        if (trim(userMessage).empty())
        {
            result.error =
                "Message cannot be empty.";

            return result;
        }

        std::string primaryModel;

        if (requestedModel == "freyku")
        {
            primaryModel =
                MythicalConfig::FREYKU_MODEL;

            if (effort.empty())
            {
                effort =
                    "high";
            }
        }
        else if (requestedModel == "xire")
        {
            primaryModel =
                MythicalConfig::XIRE_MODEL;

            if (effort.empty())
            {
                effort =
                    "medium";
            }
        }
        else
        {
            result.error =
                "Unknown Mythical model: "
                + requestedModel;

            return result;
        }

        const std::string prompt =
            createPrompt(
                requestedModel,
                userMessage
            );

        // --------------------------------------------------------------------
        // PRIMARY CLAUDE MODEL
        // --------------------------------------------------------------------

        const ProcessResult primary =
            claude.generate(
                primaryModel,
                effort,
                prompt
            );

        if (primary.success())
        {
            result.succeeded =
                true;

            result.usedFallback =
                false;

            result.backend =
                primaryModel;

            result.content =
                primary.output;

            return result;
        }

        // --------------------------------------------------------------------
        // FALLBACK CHAIN
        //
        // mythicalfallback.exe:
        //   1. Haiku 5.5
        //   2. Big Pickle
        // --------------------------------------------------------------------

        RoutingResult fallbackResult =
            fallback.generate(
                requestedModel,
                prompt
            );

        if (fallbackResult.succeeded)
        {
            return fallbackResult;
        }

        result.error =
            "The primary model failed:\n"
            + primary.output
            + "\n\nThe fallback system failed:\n"
            + fallbackResult.error;

        return result;
    }


    bool claudeInstalled() const
    {
        return claude.installed();
    }


    bool claudeAuthenticated() const
    {
        return claude.authenticated();
    }


    bool fallbackInstalled() const
    {
        return fallback.installed();
    }


    bool login() const
    {
        return claude.login();
    }
};


// ============================================================================
// HTTP HELPERS
// ============================================================================

std::string createHttpResponse(
    int status,
    const std::string& statusText,
    const std::string& body,
    const std::string& contentType
)
{
    std::ostringstream response;

    response
        << "HTTP/1.1 "
        << status
        << ' '
        << statusText
        << "\r\n"

        << "Content-Type: "
        << contentType
        << "\r\n"

        << "Content-Length: "
        << body.size()
        << "\r\n"

        << "Cache-Control: no-store\r\n"
        << "X-Content-Type-Options: nosniff\r\n"

        << "Access-Control-Allow-Origin: "
        << "http://127.0.0.1:"
        << MythicalConfig::PORT
        << "\r\n"

        << "Access-Control-Allow-Methods: "
        << "GET, POST, OPTIONS\r\n"

        << "Access-Control-Allow-Headers: "
        << "Content-Type\r\n"

        << "Connection: close\r\n"
        << "\r\n"
        << body;

    return response.str();
}


bool sendAll(
    SOCKET client,
    const std::string& response
)
{
    std::size_t totalSent =
        0;

    while (totalSent < response.size())
    {
        const int sent =
            send(
                client,
                response.data() + totalSent,
                static_cast<int>(
                    response.size() - totalSent
                ),
                0
            );

        if (
            sent == SOCKET_ERROR ||
            sent == 0
        )
        {
            return false;
        }

        totalSent +=
            static_cast<std::size_t>(
                sent
            );
    }

    return true;
}


std::size_t getContentLength(
    const std::string& headers
)
{
    const std::string lowerHeaders =
        toLower(
            headers
        );

    const std::string marker =
        "content-length:";

    const std::size_t markerPosition =
        lowerHeaders.find(
            marker
        );

    if (markerPosition == std::string::npos)
    {
        return 0;
    }

    const std::size_t valueStart =
        markerPosition +
        marker.size();

    const std::size_t valueEnd =
        lowerHeaders.find(
            "\r\n",
            valueStart
        );

    try
    {
        return static_cast<std::size_t>(
            std::stoull(
                trim(
                    headers.substr(
                        valueStart,
                        valueEnd == std::string::npos
                            ? std::string::npos
                            : valueEnd - valueStart
                    )
                )
            )
        );
    }
    catch (...)
    {
        return 0;
    }
}


// ============================================================================
// LOCAL SERVER
// ============================================================================

class LocalServer
{
private:

    SOCKET serverSocket =
        INVALID_SOCKET;

    std::atomic<bool> running =
        false;

    MythicalRouter router;


public:

    ~LocalServer()
    {
        stop();
    }


    bool start()
    {
        WSADATA socketData{};

        if (
            WSAStartup(
                MAKEWORD(2, 2),
                &socketData
            ) != 0
        )
        {
            std::cerr
                << "[Mythical] Winsock initialisation failed."
                << std::endl;

            return false;
        }

        serverSocket =
            socket(
                AF_INET,
                SOCK_STREAM,
                IPPROTO_TCP
            );

        if (serverSocket == INVALID_SOCKET)
        {
            WSACleanup();

            return false;
        }

        BOOL exclusiveAddress =
            TRUE;

        setsockopt(
            serverSocket,
            SOL_SOCKET,
            SO_EXCLUSIVEADDRUSE,
            reinterpret_cast<const char*>(
                &exclusiveAddress
            ),
            sizeof(exclusiveAddress)
        );

        sockaddr_in address{};

        address.sin_family =
            AF_INET;

        address.sin_port =
            htons(
                MythicalConfig::PORT
            );

        if (
            inet_pton(
                AF_INET,
                MythicalConfig::HOST,
                &address.sin_addr
            ) != 1
        )
        {
            closesocket(
                serverSocket
            );

            serverSocket =
                INVALID_SOCKET;

            WSACleanup();

            return false;
        }

        if (
            bind(
                serverSocket,
                reinterpret_cast<sockaddr*>(
                    &address
                ),
                sizeof(address)
            ) == SOCKET_ERROR
        )
        {
            std::cerr
                << "[Mythical] Port "
                << MythicalConfig::PORT
                << " is unavailable."
                << std::endl;

            closesocket(
                serverSocket
            );

            serverSocket =
                INVALID_SOCKET;

            WSACleanup();

            return false;
        }

        if (
            listen(
                serverSocket,
                SOMAXCONN
            ) == SOCKET_ERROR
        )
        {
            closesocket(
                serverSocket
            );

            serverSocket =
                INVALID_SOCKET;

            WSACleanup();

            return false;
        }

        running =
            true;

        std::cout
            << "[Mythical] Global connector running at http://"
            << MythicalConfig::HOST
            << ':'
            << MythicalConfig::PORT
            << '/'
            << std::endl;

        while (running)
        {
            SOCKET client =
                accept(
                    serverSocket,
                    nullptr,
                    nullptr
                );

            if (client == INVALID_SOCKET)
            {
                break;
            }

            std::thread(
                &LocalServer::handleClient,
                this,
                client
            ).detach();
        }

        return true;
    }


    void stop()
    {
        if (!running)
        {
            return;
        }

        running =
            false;

        if (serverSocket != INVALID_SOCKET)
        {
            shutdown(
                serverSocket,
                SD_BOTH
            );

            closesocket(
                serverSocket
            );

            serverSocket =
                INVALID_SOCKET;
        }

        WSACleanup();
    }


private:

    void closeClient(
        SOCKET client
    )
    {
        shutdown(
            client,
            SD_BOTH
        );

        closesocket(
            client
        );
    }


    void sendResponse(
        SOCKET client,
        int status,
        const std::string& statusText,
        const std::string& body,
        const std::string& contentType
    )
    {
        sendAll(
            client,
            createHttpResponse(
                status,
                statusText,
                body,
                contentType
            )
        );
    }


    void sendJson(
        SOCKET client,
        int status,
        const std::string& statusText,
        const std::string& body
    )
    {
        sendResponse(
            client,
            status,
            statusText,
            body,
            "application/json; charset=utf-8"
        );
    }


    void handleClient(
        SOCKET client
    )
    {
        std::string request;
        std::array<char, 8192> buffer{};

        while (
            request.find("\r\n\r\n") ==
            std::string::npos
        )
        {
            const int received =
                recv(
                    client,
                    buffer.data(),
                    static_cast<int>(
                        buffer.size()
                    ),
                    0
                );

            if (received <= 0)
            {
                closeClient(
                    client
                );

                return;
            }

            request.append(
                buffer.data(),
                received
            );

            if (
                request.size() >
                MythicalConfig::MAX_REQUEST_SIZE
            )
            {
                sendJson(
                    client,
                    413,
                    "Payload Too Large",
                    R"({"error":"Request is too large."})"
                );

                closeClient(
                    client
                );

                return;
            }
        }

        const std::size_t headerEnd =
            request.find(
                "\r\n\r\n"
            );

        const std::string headers =
            request.substr(
                0,
                headerEnd
            );

        std::string body =
            request.substr(
                headerEnd + 4
            );

        const std::size_t contentLength =
            getContentLength(
                headers
            );

        while (body.size() < contentLength)
        {
            const int received =
                recv(
                    client,
                    buffer.data(),
                    static_cast<int>(
                        buffer.size()
                    ),
                    0
                );

            if (received <= 0)
            {
                closeClient(
                    client
                );

                return;
            }

            body.append(
                buffer.data(),
                received
            );

            if (
                body.size() >
                MythicalConfig::MAX_REQUEST_SIZE
            )
            {
                sendJson(
                    client,
                    413,
                    "Payload Too Large",
                    R"({"error":"Request is too large."})"
                );

                closeClient(
                    client
                );

                return;
            }
        }

        const std::size_t requestLineEnd =
            headers.find(
                "\r\n"
            );

        std::istringstream parser(
            headers.substr(
                0,
                requestLineEnd
            )
        );

        std::string method;
        std::string path;
        std::string version;

        parser
            >> method
            >> path
            >> version;

        const std::size_t queryPosition =
            path.find(
                '?'
            );

        if (queryPosition != std::string::npos)
        {
            path =
                path.substr(
                    0,
                    queryPosition
                );
        }

        // OPTIONS

        if (method == "OPTIONS")
        {
            sendResponse(
                client,
                204,
                "No Content",
                "",
                "text/plain; charset=utf-8"
            );

            closeClient(
                client
            );

            return;
        }

        // INTERFACE

        if (
            method == "GET" &&
            (
                path == "/" ||
                path == "/index.html"
            )
        )
        {
            const fs::path interfacePath =
                getInterfacePath();

            const std::string html =
                loadTextFile(
                    interfacePath
                );

            if (html.empty())
            {
                sendResponse(
                    client,
                    500,
                    "Internal Server Error",
                    "Mythical could not load interface/interface.html.",
                    "text/plain; charset=utf-8"
                );
            }
            else
            {
                sendResponse(
                    client,
                    200,
                    "OK",
                    html,
                    "text/html; charset=utf-8"
                );
            }

            closeClient(
                client
            );

            return;
        }

        // STATUS

        if (
            method == "GET" &&
            path == "/status"
        )
        {
            const std::string response =
                std::string("{")
                + "\"connected\":true,"
                + "\"version\":\""
                + MythicalConfig::VERSION
                + "\","
                + "\"claudeInstalled\":"
                + (
                    router.claudeInstalled()
                        ? "true"
                        : "false"
                )
                + ","
                + "\"claudeAuthenticated\":"
                + (
                    router.claudeAuthenticated()
                        ? "true"
                        : "false"
                )
                + ","
                + "\"fallbackInstalled\":"
                + (
                    router.fallbackInstalled()
                        ? "true"
                        : "false"
                )
                + ","
                + "\"freykuModel\":\""
                + MythicalConfig::FREYKU_MODEL
                + "\","
                + "\"xireModel\":\""
                + MythicalConfig::XIRE_MODEL
                + "\""
                + "}";

            sendJson(
                client,
                200,
                "OK",
                response
            );

            closeClient(
                client
            );

            return;
        }

        // MESSAGE

        if (
            method == "POST" &&
            path == "/message"
        )
        {
            const std::string selectedModel =
                jsonStringValue(
                    body,
                    "model"
                );

            const std::string selectedEffort =
                jsonStringValue(
                    body,
                    "effort"
                );

            const std::string userMessage =
                jsonStringValue(
                    body,
                    "message"
                );

            if (
                selectedModel.empty() ||
                trim(userMessage).empty()
            )
            {
                sendJson(
                    client,
                    400,
                    "Bad Request",
                    R"({"error":"model and message are required."})"
                );

                closeClient(
                    client
                );

                return;
            }

            const RoutingResult result =
                router.generate(
                    selectedModel,
                    selectedEffort,
                    userMessage
                );

            if (!result.succeeded)
            {
                const std::string response =
                    "{\"error\":\""
                    + jsonEscape(
                        result.error
                    )
                    + "\","
                    + "\"model\":\""
                    + jsonEscape(
                        selectedModel
                    )
                    + "\","
                    + "\"fallbackAttempted\":true"
                    + "}";

                sendJson(
                    client,
                    503,
                    "Service Unavailable",
                    response
                );

                closeClient(
                    client
                );

                return;
            }

            const std::string response =
                "{\"content\":\""
                + jsonEscape(
                    result.content
                )
                + "\","
                + "\"model\":\""
                + jsonEscape(
                    selectedModel
                )
                + "\","
                + "\"backend\":\""
                + jsonEscape(
                    result.backend
                )
                + "\","
                + "\"fallback\":"
                + (
                    result.usedFallback
                        ? "true"
                        : "false"
                )
                + "}";

            sendJson(
                client,
                200,
                "OK",
                response
            );

            closeClient(
                client
            );

            return;
        }

        sendJson(
            client,
            404,
            "Not Found",
            R"({"error":"Endpoint not found."})"
        );

        closeClient(
            client
        );
    }
};


// ============================================================================
// TERMINAL STATUS
// ============================================================================

void printStatus(
    MythicalRouter& router
)
{
    std::cout
        << "\nMythical AI "
        << MythicalConfig::VERSION
        << "\n\n"

        << "Claude Code: "
        << (
            router.claudeInstalled()
                ? "Installed"
                : "Not installed"
        )
        << '\n'

        << "Claude authentication: "
        << (
            router.claudeAuthenticated()
                ? "Connected"
                : "Disconnected"
        )
        << '\n'

        << "Fallback executable: "
        << (
            router.fallbackInstalled()
                ? "Installed"
                : "Missing"
        )
        << '\n'

        << "Freyku primary: "
        << MythicalConfig::FREYKU_MODEL
        << '\n'

        << "Xire primary: "
        << MythicalConfig::XIRE_MODEL
        << '\n'

        << "Local connector: http://"
        << MythicalConfig::HOST
        << ':'
        << MythicalConfig::PORT
        << "\n\n";
}


// ============================================================================
// TERMINAL MODE
// ============================================================================

int interactiveMode()
{
    MythicalRouter router;

    std::cout
        << "Mythical AI Global Connector "
        << MythicalConfig::VERSION
        << "\n\n"

        << "Commands:\n"
        << "  status\n"
        << "  login\n"
        << "  server\n"
        << "  freyku <message>\n"
        << "  xire <message>\n"
        << "  exit\n\n";

    while (true)
    {
        std::cout
            << "mythical> ";

        std::string input;

        if (!std::getline(std::cin, input))
        {
            break;
        }

        input =
            trim(
                input
            );

        if (input.empty())
        {
            continue;
        }

        if (
            input == "exit" ||
            input == "quit"
        )
        {
            break;
        }

        if (input == "status")
        {
            printStatus(
                router
            );

            continue;
        }

        if (input == "login")
        {
            std::cout
                << (
                    router.login()
                        ? "Claude authentication ready.\n"
                        : "Claude authentication failed.\n"
                );

            continue;
        }

        if (input == "server")
        {
            LocalServer server;

            return server.start()
                ? 0
                : 1;
        }

        std::string selectedModel;
        std::string message;

        if (
            input.rfind(
                "freyku ",
                0
            ) == 0
        )
        {
            selectedModel =
                "freyku";

            message =
                input.substr(7);
        }
        else if (
            input.rfind(
                "xire ",
                0
            ) == 0
        )
        {
            selectedModel =
                "xire";

            message =
                input.substr(5);
        }
        else
        {
            std::cout
                << "Unknown command."
                << std::endl;

            continue;
        }

        const RoutingResult result =
            router.generate(
                selectedModel,
                selectedModel == "freyku"
                    ? "high"
                    : "medium",
                message
            );

        if (result.succeeded)
        {
            std::cout
                << "\nBackend: "
                << result.backend
                << (
                    result.usedFallback
                        ? " (fallback)"
                        : ""
                )
                << "\n\n"
                << result.content
                << "\n\n";
        }
        else
        {
            std::cout
                << "\nError:\n"
                << result.error
                << "\n\n";
        }
    }

    return 0;
}


// ============================================================================
// DIRECT MODEL COMMAND
// ============================================================================

int directModelCommand(
    int argc,
    char* argv[]
)
{
    if (argc < 3)
    {
        std::cerr
            << "A message is required."
            << std::endl;

        return 1;
    }

    const std::string selectedModel =
        argv[1];

    std::ostringstream message;

    for (
        int index = 2;
        index < argc;
        ++index
    )
    {
        if (index > 2)
        {
            message << ' ';
        }

        message << argv[index];
    }

    MythicalRouter router;

    const RoutingResult result =
        router.generate(
            selectedModel,
            selectedModel == "freyku"
                ? "high"
                : "medium",
            message.str()
        );

    if (result.succeeded)
    {
        std::cout
            << result.content
            << std::endl;

        return 0;
    }

    std::cerr
        << result.error
        << std::endl;

    return 1;
}


// ============================================================================
// MAIN
// ============================================================================

int main(
    int argc,
    char* argv[]
)
{
    try
    {
        if (argc >= 2)
        {
            const std::string command =
                argv[1];

            if (command == "--server")
            {
                LocalServer server;

                return server.start()
                    ? 0
                    : 1;
            }

            if (command == "status")
            {
                MythicalRouter router;

                printStatus(
                    router
                );

                return 0;
            }

            if (command == "login")
            {
                MythicalRouter router;

                return router.login()
                    ? 0
                    : 1;
            }

            if (
                command == "freyku" ||
                command == "xire"
            )
            {
                return directModelCommand(
                    argc,
                    argv
                );
            }

            std::cerr
                << "Unknown command: "
                << command
                << std::endl;

            return 1;
        }

        return interactiveMode();
    }
    catch (
        const std::exception& error
    )
    {
        std::cerr
            << "Mythical connector error: "
            << error.what()
            << std::endl;

        return 1;
    }
    catch (...)
    {
        std::cerr
            << "Mythical connector encountered "
            << "an unexpected error."
            << std::endl;

        return 1;
    }
}