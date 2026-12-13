// ============================================================================
// Mythical AI Global Connector
// mythicalbrg.cpp
//
// Windows-only connector for Mythical AI 1.2.
//
// Features:
//   - Serves interface/interface.html on localhost.
//   - Provides a JSON status endpoint.
//   - Routes prompts to Freyku and Xire.
//   - Preserves direct terminal/command-line usage.
//
// Server:
//   http://127.0.0.1:17841
//
// Endpoints:
//   GET  /
//   GET  /index.html
//   GET  /status
//   POST /message
//   OPTIONS *
//
// Model routing:
//   Freyku -> claude-fable-5-2
//   Xire   -> claude-opus-5-5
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

    constexpr std::size_t MAX_REQUEST_SIZE =
        1024 * 1024;
}


// ============================================================================
// PROCESS RESULT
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


// ============================================================================
// COMMAND ARGUMENT ESCAPING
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
    const std::string& command
)
{
    ProcessResult result;

    const std::string finalCommand =
        command + " 2>&1";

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
// CLAUDE CODE CONNECTOR
// ============================================================================

class ClaudeConnector
{
public:

    bool installed() const
    {
        return std::system(
            "where claude >nul 2>nul"
        ) == 0;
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
            std::cerr
                << "[Mythical] Claude Code is not installed."
                << std::endl;

            return false;
        }

        std::cout
            << "[Mythical] Starting Claude authentication..."
            << std::endl;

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
                "Claude Code is not installed. "
                "Install Claude Code before using Mythical."
            };
        }

        if (!authenticated())
        {
            return {
                1,
                "Claude Code is not authenticated. "
                "Open a terminal and run: claude auth login"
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
// MODEL ROUTER
// ============================================================================

class MythicalRouter
{
private:

    ClaudeConnector claude;


public:

    ProcessResult generate(
        const std::string& requestedModel,
        std::string effort,
        const std::string& userMessage
    )
    {
        if (trim(userMessage).empty())
        {
            return {
                1,
                "Message cannot be empty."
            };
        }

        if (requestedModel == "freyku")
        {
            if (effort.empty())
            {
                effort =
                    "high";
            }

            const std::string prompt =
                "You are Freyku, a model interface in the "
                "Mythical AI family created by Infosoft. "
                "Be precise, practical and capable at reasoning, "
                "software engineering, Roblox development, "
                "game development and debugging.\n\n"
                "User message:\n"
                + userMessage;

            return claude.generate(
                MythicalConfig::FREYKU_MODEL,
                effort,
                prompt
            );
        }

        if (requestedModel == "xire")
        {
            if (effort.empty())
            {
                effort =
                    "medium";
            }

            const std::string prompt =
                "You are Xire, a model interface in the "
                "Mythical AI family created by Infosoft. "
                "Focus on deep reasoning, complex programming, "
                "debugging, architecture and technical work.\n\n"
                "User message:\n"
                + userMessage;

            return claude.generate(
                MythicalConfig::XIRE_MODEL,
                effort,
                prompt
            );
        }

        return {
            1,
            "Unknown Mythical model: "
            + requestedModel
        };
    }


    bool claudeInstalled() const
    {
        return claude.installed();
    }


    bool claudeAuthenticated() const
    {
        return claude.authenticated();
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
        const int remaining =
            static_cast<int>(
                response.size() -
                totalSent
            );

        const int sent =
            send(
                client,
                response.data() + totalSent,
                remaining,
                0
            );

        if (sent == SOCKET_ERROR || sent == 0)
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
// LOCAL HTTP SERVER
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
            std::cerr
                << "[Mythical] The server socket could not be created."
                << std::endl;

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
            std::cerr
                << "[Mythical] Invalid binding address."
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
                << "[Mythical] Could not bind to "
                << MythicalConfig::HOST
                << ':'
                << MythicalConfig::PORT
                << ". Mythical may already be running."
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
            std::cerr
                << "[Mythical] The connector could not listen."
                << std::endl;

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
            << "[Mythical] Global connector running."
            << std::endl;

        std::cout
            << "[Mythical] Interface: http://"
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
                if (running)
                {
                    std::cerr
                        << "[Mythical] A connection could not be accepted."
                        << std::endl;
                }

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

    void sendResponse(
        SOCKET client,
        int status,
        const std::string& statusText,
        const std::string& body,
        const std::string& contentType
    )
    {
        const std::string response =
            createHttpResponse(
                status,
                statusText,
                body,
                contentType
            );

        sendAll(
            client,
            response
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

        if (
            contentLength >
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

        const std::string requestLine =
            headers.substr(
                0,
                requestLineEnd
            );

        std::istringstream parser(
            requestLine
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

        // ========================================================
        // OPTIONS
        // ========================================================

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

        // ========================================================
        // GET /
        // GET /index.html
        // ========================================================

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
                const std::string error =
                    "Mythical could not load its interface.\n\n"
                    "Expected file:\n"
                    + interfacePath.string();

                sendResponse(
                    client,
                    500,
                    "Internal Server Error",
                    error,
                    "text/plain; charset=utf-8"
                );

                closeClient(
                    client
                );

                return;
            }

            sendResponse(
                client,
                200,
                "OK",
                html,
                "text/html; charset=utf-8"
            );

            closeClient(
                client
            );

            return;
        }

        // ========================================================
        // GET /status
        // ========================================================

        if (
            method == "GET" &&
            path == "/status"
        )
        {
            const bool installed =
                router.claudeInstalled();

            const bool authenticated =
                router.claudeAuthenticated();

            const std::string response =
                std::string("{")
                + "\"connected\":true,"
                + "\"version\":\""
                + MythicalConfig::VERSION
                + "\","
                + "\"claudeInstalled\":"
                + (
                    installed
                        ? "true"
                        : "false"
                )
                + ","
                + "\"claudeAuthenticated\":"
                + (
                    authenticated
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

        // ========================================================
        // POST /message
        // ========================================================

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

            ProcessResult result =
                router.generate(
                    selectedModel,
                    selectedEffort,
                    userMessage
                );

            if (!result.success())
            {
                const std::string response =
                    "{\"error\":\""
                    + jsonEscape(
                        result.output
                    )
                    + "\"}";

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
                    result.output
                )
                + "\","
                + "\"model\":\""
                + jsonEscape(
                    selectedModel
                )
                + "\"}";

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

        // ========================================================
        // 404
        // ========================================================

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

        << "Freyku backend: "
        << MythicalConfig::FREYKU_MODEL
        << '\n'

        << "Xire backend: "
        << MythicalConfig::XIRE_MODEL
        << '\n'

        << "Local connector: http://"
        << MythicalConfig::HOST
        << ':'
        << MythicalConfig::PORT
        << "\n\n";
}


// ============================================================================
// INTERACTIVE TERMINAL MODE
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

        const std::string freykuPrefix =
            "freyku ";

        if (
            input.rfind(
                freykuPrefix,
                0
            ) == 0
        )
        {
            ProcessResult result =
                router.generate(
                    "freyku",
                    "high",
                    input.substr(
                        freykuPrefix.size()
                    )
                );

            std::cout
                << "\nFreyku > "
                << result.output
                << "\n\n";

            continue;
        }

        const std::string xirePrefix =
            "xire ";

        if (
            input.rfind(
                xirePrefix,
                0
            ) == 0
        )
        {
            ProcessResult result =
                router.generate(
                    "xire",
                    "medium",
                    input.substr(
                        xirePrefix.size()
                    )
                );

            std::cout
                << "\nXire > "
                << result.output
                << "\n\n";

            continue;
        }

        std::cout
            << "Unknown command."
            << std::endl;
    }

    return 0;
}


// ============================================================================
// DIRECT COMMAND-LINE MODE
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

    const ProcessResult result =
        router.generate(
            selectedModel,
            selectedModel == "freyku"
                ? "high"
                : "medium",
            message.str()
        );

    std::cout
        << result.output
        << std::endl;

    return result.success()
        ? 0
        : 1;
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