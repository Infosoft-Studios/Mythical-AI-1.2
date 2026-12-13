// ============================================================================
// Mythical AI Global Connector
// mythicalbrg.cpp
//
// Mythical AI 1.2
//
// Primary:
//
// Freyku -> Claude Fable 5.2
// Xire   -> Claude Opus 5.5
//
// Fallback:
//
// Primary unavailable
//      |
//      v
// mythicalfallback.exe
//      |
//      +-> Claude Haiku 5.5
//      |
//      +-> Big Pickle
//
// Speed optimisation:
//
// If Claude reports a billing/auth/provider failure during this Mythical
// session, subsequent requests skip the known-broken primary Claude route
// and go directly to the fallback system.
//
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "Ws2_32.lib")

namespace fs = std::filesystem;


// ============================================================================
// CONFIG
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

    constexpr const char* OLLAMA_RECOMMENDED_MODEL =
        "qwen3:8b";

    constexpr const char* OLLAMA_HOST =
        "127.0.0.1";

    constexpr unsigned short OLLAMA_PORT =
        11434;

    constexpr const char* FALLBACK_EXE =
        "mythicalfallback.exe";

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
// ROUTING RESULT
// ============================================================================

struct RoutingResult
{
    bool success = false;

    bool fallback = false;

    std::string requestedModel;

    std::string backend;

    std::string content;

    std::string error;
};


// ============================================================================
// GLOBAL PROVIDER STATE
// ============================================================================

class ProviderState
{
private:

    std::atomic<bool> claudeUnavailable{
        false
    };


public:

    bool shouldSkipClaude() const
    {
        return claudeUnavailable.load();
    }


    void markClaudeUnavailable()
    {
        claudeUnavailable.store(
            true
        );
    }


    void resetClaude()
    {
        claudeUnavailable.store(
            false
        );
    }
};


ProviderState gProviderState;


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


std::string lower(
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


bool requiresLiveStudioTools(
    const std::string& message
)
{
    const std::string normalized =
        lower(
            message
        );

    if (
        normalized.find(
            "studio"
        )
        == std::string::npos
    )
    {
        return false;
    }

    const char* actionWords[] = {
        "connect",
        "connected",
        "connection",
        "status",
        "check",
        "inspect",
        "read",
        "search",
        "find",
        "edit",
        "change",
        "modify",
        "update",
        "create",
        "delete",
        "remove",
        "run",
        "execute",
        "test",
        "play",
        "start",
        "stop",
        "fix",
        "make",
        "add",
        "move",
        "set",
        "open",
        "access",
        "launch",
        "build",
        "insert",
        "rename"
    };

    for (const char* action : actionWords)
    {
        if (
            normalized.find(
                action
            )
            != std::string::npos
        )
        {
            return true;
        }
    }

    return false;
}

bool isStudioConnectionStatusRequest(
    const std::string& message
)
{
    const std::string normalized =
        lower(message);

    if (normalized.find("studio") == std::string::npos)
    {
        return false;
    }

    const char* connectionWords[] = {
        "connect",
        "connected",
        "connection",
        "status",
        "available",
        "online"
    };

    bool asksForConnectionStatus = false;
    for (const char* word : connectionWords)
    {
        if (normalized.find(word) != std::string::npos)
        {
            asksForConnectionStatus = true;
            break;
        }
    }

    if (!asksForConnectionStatus)
    {
        return false;
    }

    const char* studioActions[] = {
        "script",
        "edit",
        "change",
        "modify",
        "update",
        "create",
        "delete",
        "remove",
        "run",
        "execute",
        "test",
        "play",
        "start",
        "stop",
        "fix",
        "make",
        "add",
        "move",
        "set",
        "open",
        "build",
        "insert",
        "rename",
        "search",
        "find",
        "read",
        "write"
    };

    for (const char* action : studioActions)
    {
        if (normalized.find(action) != std::string::npos)
        {
            return false;
        }
    }

    return true;
}


// ============================================================================
// DETECT A PROVIDER-LEVEL CLAUDE FAILURE
// ============================================================================

bool isClaudeProviderFailure(
    const std::string& output
)
{
    const std::string value =
        lower(
            output
        );


    return

        value.find(
            "credit balance is too low"
        )
        != std::string::npos

        ||

        value.find(
            "authentication"
        )
        != std::string::npos

        ||

        value.find(
            "not authenticated"
        )
        != std::string::npos

        ||

        value.find(
            "unauthorized"
        )
        != std::string::npos

        ||

        value.find(
            "model unavailable"
        )
        != std::string::npos

        ||

        value.find(
            "model not available"
        )
        != std::string::npos;
}


// ============================================================================
// PATHS
// ============================================================================

fs::path executableDirectory()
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
        length == 0
        ||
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


fs::path interfacePath()
{
    return

        executableDirectory()

        /

        "interface"

        /

        "interface.html";
}


fs::path fallbackPath()
{
    return

        executableDirectory()

        /

        MythicalConfig::FALLBACK_EXE;
}


std::string readFile(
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


    std::ostringstream output;


    output
        << file.rdbuf();


    return output.str();
}


// ============================================================================
// JSON
// ============================================================================

std::string jsonEscape(
    const std::string& input
)
{
    std::ostringstream output;


    const char* hex =
        "0123456789abcdef";


    for (
        unsigned char character :
        input
    )
    {
        switch (character)
        {
            case '"':
                output
                    << "\\\"";

                break;


            case '\\':
                output
                    << "\\\\";

                break;


            case '\b':
                output
                    << "\\b";

                break;


            case '\f':
                output
                    << "\\f";

                break;


            case '\n':
                output
                    << "\\n";

                break;


            case '\r':
                output
                    << "\\r";

                break;


            case '\t':
                output
                    << "\\t";

                break;


            default:
            {
                if (character < 0x20)
                {
                    output
                        << "\\u00"

                        << hex[
                            (
                                character
                                >> 4
                            )
                            & 0x0F
                        ]

                        << hex[
                            character
                            & 0x0F
                        ];
                }

                else
                {
                    output
                        << static_cast<char>(
                            character
                        );
                }


                break;
            }
        }
    }


    return output.str();
}


// ============================================================================
// GET JSON STRING
// ============================================================================

std::string jsonString(
    const std::string& json,
    const std::string& key
)
{
    const std::string marker =
        "\""
        + key
        + "\"";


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
            position
            + marker.size()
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


    bool escaped =
        false;

    const auto readHexQuad =
        [&json, &position](std::uint32_t& result)
    {
        if (position + 4 > json.size())
        {
            return false;
        }


        result = 0;


        for (int index = 0; index < 4; ++index)
        {
            const char digit =
                json[position++];


            result <<= 4;


            if (digit >= '0' && digit <= '9')
            {
                result |=
                    static_cast<std::uint32_t>(
                        digit - '0'
                    );
            }

            else if (digit >= 'a' && digit <= 'f')
            {
                result |=
                    static_cast<std::uint32_t>(
                        digit - 'a' + 10
                    );
            }

            else if (digit >= 'A' && digit <= 'F')
            {
                result |=
                    static_cast<std::uint32_t>(
                        digit - 'A' + 10
                    );
            }

            else
            {
                return false;
            }
        }


        return true;
    };


    const auto appendUtf8 =
        [&value](std::uint32_t codepoint)
    {
        if (codepoint <= 0x7F)
        {
            value +=
                static_cast<char>(
                    codepoint
                );
        }

        else if (codepoint <= 0x7FF)
        {
            value +=
                static_cast<char>(
                    0xC0 | (codepoint >> 6)
                );

            value +=
                static_cast<char>(
                    0x80 | (codepoint & 0x3F)
                );
        }

        else if (codepoint <= 0xFFFF)
        {
            value +=
                static_cast<char>(
                    0xE0 | (codepoint >> 12)
                );

            value +=
                static_cast<char>(
                    0x80 | ((codepoint >> 6) & 0x3F)
                );

            value +=
                static_cast<char>(
                    0x80 | (codepoint & 0x3F)
                );
        }

        else
        {
            value +=
                static_cast<char>(
                    0xF0 | (codepoint >> 18)
                );

            value +=
                static_cast<char>(
                    0x80 | ((codepoint >> 12) & 0x3F)
                );

            value +=
                static_cast<char>(
                    0x80 | ((codepoint >> 6) & 0x3F)
                );

            value +=
                static_cast<char>(
                    0x80 | (codepoint & 0x3F)
                );
        }
    };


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


                case 'u':
                {
                    std::uint32_t codepoint = 0;


                    if (!readHexQuad(codepoint))
                    {
                        return {};
                    }


                    if (
                        codepoint >= 0xD800
                        &&
                        codepoint <= 0xDBFF
                    )
                    {
                        if (
                            position + 2 > json.size()
                            ||
                            json[position] != '\\'
                            ||
                            json[position + 1] != 'u'
                        )
                        {
                            return {};
                        }


                        position += 2;


                        std::uint32_t lowSurrogate = 0;


                        if (
                            !readHexQuad(lowSurrogate)
                            ||
                            lowSurrogate < 0xDC00
                            ||
                            lowSurrogate > 0xDFFF
                        )
                        {
                            return {};
                        }


                        codepoint =
                            0x10000
                            +
                            ((codepoint - 0xD800) << 10)
                            +
                            (lowSurrogate - 0xDC00);
                    }

                    else if (
                        codepoint >= 0xDC00
                        &&
                        codepoint <= 0xDFFF
                    )
                    {
                        return {};
                    }


                    appendUtf8(
                        codepoint
                    );


                    break;
                }


                default:
                    value += character;
                    break;
            }


            escaped =
                false;


            continue;
        }


        if (character == '\\')
        {
            escaped =
                true;


            continue;
        }


        if (character == '"')
        {
            return value;
        }


        value +=
            character;
    }


    return {};
}


// ============================================================================
// GET JSON BOOLEAN
// ============================================================================

bool jsonBoolean(
    const std::string& json,
    const std::string& key,
    bool defaultValue = false
)
{
    const std::string marker =
        "\""
        + key
        + "\"";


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
            position
            + marker.size()
        );


    if (position == std::string::npos)
    {
        return defaultValue;
    }


    ++position;


    while (
        position < json.size()
        &&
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
        )
        == 0
    )
    {
        return true;
    }


    if (
        json.compare(
            position,
            5,
            "false"
        )
        == 0
    )
    {
        return false;
    }


    return defaultValue;
}


// ============================================================================
// WINDOWS ARGUMENT QUOTING
// ============================================================================

std::string quoteArgument(
    const std::string& input
)
{
    std::string output =
        "\"";


    unsigned int slashCount =
        0;


    for (
        char character :
        input
    )
    {
        if (character == '\\')
        {
            ++slashCount;


            continue;
        }


        if (character == '"')
        {
            output.append(
                slashCount * 2 + 1,
                '\\'
            );


            output +=
                '"';


            slashCount =
                0;


            continue;
        }


        output.append(
            slashCount,
            '\\'
        );


        slashCount =
            0;


        output +=
            character;
    }


    output.append(
        slashCount * 2,
        '\\'
    );


    output +=
        '"';


    return output;
}


// ============================================================================
// RUN COMMAND
// ============================================================================

ProcessResult runCommand(
    const std::string& command,
    bool includeError = true
)
{
    ProcessResult result;


    std::string finalCommand =
        command;


    if (includeError)
    {
        finalCommand +=
            " 2>&1";
    }

    else
    {
        finalCommand +=
            " 2>nul";
    }


    FILE* pipe =
        _popen(
            finalCommand.c_str(),
            "r"
        );


    if (!pipe)
    {
        result.output =
            "Could not create process pipe.";


        return result;
    }


    std::array<char, 4096>
        buffer{};


    while (
        std::fgets(
            buffer.data(),
            static_cast<int>(
                buffer.size()
            ),
            pipe
        )
        != nullptr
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
// COMMAND DETECTION
// ============================================================================

bool commandExists(
    const std::string& command
)
{
    const std::string check =
        "where "
        + command
        + " >nul 2>nul";


    return

        std::system(
            check.c_str()
        )

        == 0;
}


// ============================================================================
// CLAUDE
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


        return

            std::system(
                "claude auth status >nul 2>nul"
            )

            == 0;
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


        if (
            result == 0
            &&
            authenticated()
        )
        {
            gProviderState
                .resetClaude();


            return true;
        }


        return false;
    }


    ProcessResult generate(
        const std::string& model,
        const std::string& effort,
        const std::string& prompt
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
                "Claude Code is not authenticated."
            };
        }


        std::string command =
            "claude -p "

            + quoteArgument(
                prompt
            )

            + " --model "

            + quoteArgument(
                model
            );


        if (!effort.empty())
        {
            command +=

                " --effort "

                + quoteArgument(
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
            fallbackPath();


        return

            !executable.empty()

            &&

            fs::exists(
                executable
            );
    }


    RoutingResult generate(
        const std::string& requestedModel,
        const std::string& prompt,
        const std::string& userMessage,
        bool studioTools
    ) const
    {
        RoutingResult result;


        result.requestedModel =
            requestedModel;


        result.fallback =
            true;


        if (!installed())
        {
            result.error =
                "mythicalfallback.exe is missing.";


            return result;
        }


        const fs::path executable =
            fallbackPath();


        // --------------------------------------------------------------------
        // The additional cmd.exe quoting is required because Mythical normally
        // lives somewhere containing spaces, e.g.:
        //
        // C:\Program Files\Infosoft\Mythical AI\
        // --------------------------------------------------------------------


        const std::string innerCommand =

            quoteArgument(
                executable.string()
            )

            + (
                studioTools
                    ? " --studio "
                    : " --chat "
            )

            + quoteArgument(
                prompt
            )

            + " "

            + quoteArgument(
                userMessage
            );


        const std::string command =

            "cmd.exe /d /s /c \""

            + innerCommand

            + "\"";


        const ProcessResult process =
            runCommand(
                command,
                false
            );


        result.success =
            jsonBoolean(
                process.output,
                "success",
                false
            );


        result.backend =
            jsonString(
                process.output,
                "backend"
            );


        if (result.success)
        {
            result.content =
                jsonString(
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
                result.success =
                    false;


                result.error =
                    "Fallback returned no content.";
            }


            return result;
        }


        result.error =
            jsonString(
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
// LOCAL OLLAMA CONNECTOR
// ============================================================================

struct OllamaHttpResponse
{
    bool success = false;

    int statusCode = 0;

    std::string body;

    std::string error;
};


class OllamaConnector
{
private:

    OllamaHttpResponse request(
        const std::string& method,
        const std::string& path,
        const std::string& body = {},
        DWORD timeoutMs = 300000
    ) const
    {
        OllamaHttpResponse result;


        WSADATA winsockData{};


        if (
            WSAStartup(
                MAKEWORD(2, 2),
                &winsockData
            )
            != 0
        )
        {
            result.error =
                "Could not initialise the local network client.";


            return result;
        }


        const SOCKET socketHandle =
            socket(
                AF_INET,
                SOCK_STREAM,
                IPPROTO_TCP
            );


        if (socketHandle == INVALID_SOCKET)
        {
            WSACleanup();


            result.error =
                "Could not create a connection to Ollama.";


            return result;
        }


        const DWORD timeout =
            timeoutMs;


        setsockopt(
            socketHandle,
            SOL_SOCKET,
            SO_RCVTIMEO,
            reinterpret_cast<const char*>(
                &timeout
            ),
            sizeof(timeout)
        );


        setsockopt(
            socketHandle,
            SOL_SOCKET,
            SO_SNDTIMEO,
            reinterpret_cast<const char*>(
                &timeout
            ),
            sizeof(timeout)
        );


        sockaddr_in address{};


        address.sin_family =
            AF_INET;


        address.sin_port =
            htons(
                MythicalConfig::OLLAMA_PORT
            );


        if (
            inet_pton(
                AF_INET,
                MythicalConfig::OLLAMA_HOST,
                &address.sin_addr
            )
            != 1
            ||
            connect(
                socketHandle,
                reinterpret_cast<sockaddr*>(
                    &address
                ),
                sizeof(address)
            )
            == SOCKET_ERROR
        )
        {
            closesocket(socketHandle);


            WSACleanup();


            result.error =
                "Ollama is not running at 127.0.0.1:11434. "
                "Install and start Ollama; no API key is required.";


            return result;
        }


        std::ostringstream requestText;


        requestText
            << method
            << " "
            << path
            << " HTTP/1.1\r\n"

            << "Host: "
            << MythicalConfig::OLLAMA_HOST
            << ":"
            << MythicalConfig::OLLAMA_PORT
            << "\r\n"

            << "Connection: close\r\n";


        if (!body.empty())
        {
            requestText
                << "Content-Type: application/json\r\n"

                << "Content-Length: "
                << body.size()
                << "\r\n";
        }


        requestText
            << "\r\n"
            << body;


        const std::string serializedRequest =
            requestText.str();


        std::size_t sentTotal =
            0;


        while (sentTotal < serializedRequest.size())
        {
            const int sent =
                send(
                    socketHandle,
                    serializedRequest.data() + sentTotal,
                    static_cast<int>(
                        serializedRequest.size() - sentTotal
                    ),
                    0
                );


            if (sent == SOCKET_ERROR || sent == 0)
            {
                closesocket(socketHandle);


                WSACleanup();


                result.error =
                    "Could not send the request to Ollama.";


                return result;
            }


            sentTotal +=
                static_cast<std::size_t>(
                    sent
                );
        }


        std::string response;


        std::array<char, 8192> buffer{};


        for (;;)
        {
            const int received =
                recv(
                    socketHandle,
                    buffer.data(),
                    static_cast<int>(
                        buffer.size()
                    ),
                    0
                );


            if (received == 0)
            {
                break;
            }


            if (received == SOCKET_ERROR)
            {
                closesocket(socketHandle);


                WSACleanup();


                result.error =
                    "Ollama timed out or failed while generating a response.";


                return result;
            }


            if (
                response.size()
                + static_cast<std::size_t>(received)
                > 64 * 1024 * 1024
            )
            {
                closesocket(socketHandle);


                WSACleanup();


                result.error =
                    "Ollama's response exceeded the size limit.";


                return result;
            }


            response.append(
                buffer.data(),
                static_cast<std::size_t>(received)
            );
        }


        closesocket(socketHandle);


        WSACleanup();


        const std::size_t headerEnd =
            response.find(
                "\r\n\r\n"
            );


        if (headerEnd == std::string::npos)
        {
            result.error =
                "Ollama returned an invalid HTTP response.";


            return result;
        }


        const std::size_t lineEnd =
            response.find(
                "\r\n"
            );


        const std::size_t firstSpace =
            response.find(
                ' '
            );


        if (
            lineEnd == std::string::npos
            ||
            firstSpace == std::string::npos
            ||
            firstSpace > lineEnd
        )
        {
            result.error =
                "Ollama returned an invalid HTTP status.";


            return result;
        }


        try
        {
            result.statusCode =
                std::stoi(
                    response.substr(
                        firstSpace + 1,
                        3
                    )
                );
        }

        catch (const std::exception&)
        {
            result.error =
                "Ollama returned an invalid HTTP status.";


            return result;
        }


        const std::string headers =
            lower(
                response.substr(
                    0,
                    headerEnd
                )
            );


        result.body =
            response.substr(
                headerEnd + 4
            );


        if (
            headers.find(
                "transfer-encoding: chunked"
            )
            != std::string::npos
        )
        {
            std::string decoded;


            std::size_t position =
                0;


            while (position < result.body.size())
            {
                const std::size_t chunkLineEnd =
                    result.body.find(
                        "\r\n",
                        position
                    );


                if (chunkLineEnd == std::string::npos)
                {
                    result.error =
                        "Ollama returned an invalid chunked response.";


                    return result;
                }


                std::size_t chunkSize =
                    0;


                try
                {
                    chunkSize =
                        static_cast<std::size_t>(
                            std::stoull(
                                result.body.substr(
                                    position,
                                    chunkLineEnd - position
                                ),
                                nullptr,
                                16
                            )
                        );
                }

                catch (const std::exception&)
                {
                    result.error =
                        "Ollama returned an invalid chunk size.";


                    return result;
                }


                position =
                    chunkLineEnd + 2;


                if (chunkSize == 0)
                {
                    break;
                }


                if (
                    chunkSize > result.body.size() - position
                    ||
                    position + chunkSize + 2 > result.body.size()
                    ||
                    result.body.compare(
                        position + chunkSize,
                        2,
                        "\r\n"
                    ) != 0
                )
                {
                    result.error =
                        "Ollama returned a truncated chunk.";


                    return result;
                }


                decoded.append(
                    result.body,
                    position,
                    chunkSize
                );


                position +=
                    chunkSize + 2;
            }


            result.body =
                std::move(decoded);
        }


        result.success =
            result.statusCode >= 200
            &&
            result.statusCode < 300;


        if (!result.success)
        {
            const std::string ollamaError =
                jsonString(
                    result.body,
                    "error"
                );


            result.error =
                ollamaError.empty()
                    ? "Ollama returned HTTP "
                        + std::to_string(result.statusCode)
                        + "."
                    : ollamaError;
        }


        return result;
    }


    static std::vector<std::string> modelNames(
        const std::string& response
    )
    {
        std::vector<std::string> names;


        const std::string marker =
            "\"name\"";


        std::size_t position =
            0;


        while (
            (position = response.find(marker, position))
            != std::string::npos
        )
        {
            position +=
                marker.size();


            position =
                response.find(
                    ':',
                    position
                );


            if (position == std::string::npos)
            {
                break;
            }


            ++position;


            while (
                position < response.size()
                &&
                std::isspace(
                    static_cast<unsigned char>(
                        response[position]
                    )
                )
            )
            {
                ++position;
            }


            if (
                position >= response.size()
                ||
                response[position] != '"'
            )
            {
                continue;
            }


            ++position;


            std::string name;


            while (position < response.size())
            {
                const char character =
                    response[position++];


                if (character == '"')
                {
                    break;
                }


                if (
                    character == '\\'
                    &&
                    position < response.size()
                )
                {
                    name +=
                        response[position++];
                }

                else
                {
                    name +=
                        character;
                }
            }


            if (!name.empty())
            {
                names.push_back(
                    std::move(name)
                );
            }
        }


        return names;
    }


public:

    bool available() const
    {
        return models().success;
    }


    OllamaHttpResponse models() const
    {
        return request(
            "GET",
            "/api/tags"
        );
    }


    OllamaHttpResponse pullRecommendedModel() const
    {
        const std::string body =
            "{\"model\":\""
            + std::string(
                MythicalConfig::OLLAMA_RECOMMENDED_MODEL
            )
            + "\",\"stream\":false}";


        return request(
            "POST",
            "/api/pull",
            body,
            30 * 60 * 1000
        );
    }


    RoutingResult generate(
        const std::string& requestedModel,
        const std::string& message
    ) const
    {
        RoutingResult result;


        result.requestedModel =
            "ollama";


        const std::string model =
            requestedModel.empty()
                ? MythicalConfig::OLLAMA_RECOMMENDED_MODEL
                : requestedModel;


        if (trim(message).empty())
        {
            result.error =
                "Message cannot be empty.";


            return result;
        }


        const OllamaHttpResponse availableModels =
            models();


        if (!availableModels.success)
        {
            result.error =
                availableModels.error;


            return result;
        }


        const std::vector<std::string> installedModels =
            modelNames(
                availableModels.body
            );


        if (
            std::find(
                installedModels.begin(),
                installedModels.end(),
                model
            )
            == installedModels.end()
        )
        {
            result.error =
                "Local model '"
                + model
                + "' is not downloaded. Open Settings and download "
                + MythicalConfig::OLLAMA_RECOMMENDED_MODEL
                + ", or install this model with Ollama.";


            return result;
        }


        const std::string systemPrompt =
            "You are Mythical AI, a helpful assistant. Answer the user's "
            "actual request directly and accurately. Do not greet, introduce "
            "yourself, or repeat your model name unless asked. For yes/no "
            "questions, answer yes or no first. If you are unsure, say so "
            "instead of inventing facts. You cannot inspect Roblox Studio or "
            "perform external actions in this chat; never claim that you did.";


        const std::string body =
            "{\"model\":\""
            + jsonEscape(model)
            + "\",\"stream\":false,\"messages\":[{\"role\":\"system\",\"content\":\""
            + jsonEscape(systemPrompt)
            + "\"},{\"role\":\"user\",\"content\":\""
            + jsonEscape(message)
            + "\"}]}";


        const OllamaHttpResponse response =
            request(
                "POST",
                "/api/chat",
                body
            );


        if (!response.success)
        {
            result.error =
                response.error;


            return result;
        }


        result.content =
            jsonString(
                response.body,
                "content"
            );


        if (trim(result.content).empty())
        {
            result.error =
                "Ollama returned an empty answer.";


            return result;
        }


        result.success =
            true;


        result.backend =
            "Ollama / "
            + model;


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

    OllamaConnector ollama;

    RoutingResult studioConnectionStatus(
        const std::string& message
    ) const
    {
        RoutingResult result;
        result.requestedModel = "roblox-studio";
        result.backend = "Roblox Studio MCP";

        const fs::path executable =
            executableDirectory() / "roblox_mcp.exe";

        std::error_code fileError;
        if (!fs::is_regular_file(executable, fileError))
        {
            result.error =
                "Roblox Studio status is unavailable because roblox_mcp.exe "
                "could not be found beside Mythical AI.";
            return result;
        }

        const ProcessResult process =
            runCommand(
                quoteArgument(executable.string()) + " --studio-status"
            );

        if (!process.success())
        {
            result.error =
                jsonString(process.output, "error");
            if (result.error.empty())
            {
                result.error =
                    "Could not query the Roblox Studio MCP server.";
            }
            return result;
        }

        if (!jsonBoolean(process.output, "success"))
        {
            result.error =
                jsonString(process.output, "error");
            if (result.error.empty())
            {
                result.error =
                    "Roblox Studio returned an invalid status response.";
            }
            return result;
        }

        const bool connected =
            jsonBoolean(process.output, "connected");

        const std::string normalized =
            lower(message);
        const bool requestsAffirmation =
            normalized.find("affirm") != std::string::npos;

        result.success = true;
        result.content = connected
            ? (requestsAffirmation
                ? "affirm"
                : "Yes, Roblox Studio is connected.")
            : "No, Roblox Studio is not connected.";

        return result;
    }


    std::string buildPrompt(
        const std::string& model,
        const std::string& message
    ) const
    {
        if (model == "roblox")
        {
            return

                "You are Mythical AI's Roblox development agent. "
                "Answer the user's actual request directly. Do not greet, "
                "introduce yourself, repeat your model name, or give generic "
                "capability descriptions unless the user asks. "
                "Give accurate, practical guidance for Roblox Studio, "
                "Luau, game design, debugging, and the Roblox APIs. "
                "When asked whether Studio is connected, answer only from "
                "verified connection information; never guess. "
                "This model request cannot call Studio tools; provide useful "
                "code or guidance when appropriate, but never claim to have "
                "edited or run anything in Studio.\n\n"
                "User message:\n"

                + message;
        }


        if (model == "freyku")
        {
            return

                "You are Freyku, part of the "
                "Mythical AI family created by Infosoft. "
                "Answer the user's actual request directly. Do not greet, "
                "introduce yourself, repeat your model name, or describe your "
                "personality unless asked. For greetings, reply briefly. "
                "For yes/no questions, answer yes or no first and explain "
                "briefly. Never claim access to Roblox Studio or say a task "
                "was completed unless a connected Studio tool verified it. "
                "This model completion cannot call Studio tools; when the "
                "user requests a live Studio action, provide a concrete "
                "implementation only if useful and state that the calling "
                "assistant must use the connected Studio tools to apply it. "
                "Be precise, practical and strong at reasoning, "
                "software engineering, Roblox development, "
                "game development and debugging.\n\n"
                "User message:\n"

                + message;
        }


        return

            "You are Xire, part of the "
            "Mythical AI family created by Infosoft. "
            "Answer the user's actual request directly. Do not greet, "
            "introduce yourself, repeat your model name, or describe your "
            "personality unless asked. For greetings, reply briefly. "
            "For yes/no questions, answer yes or no first and explain "
            "briefly. Never claim access to Roblox Studio or say a task "
            "was completed unless a connected Studio tool verified it. "
            "This model completion cannot call Studio tools; when the "
            "user requests a live Studio action, provide a concrete "
            "implementation only if useful and state that the calling "
            "assistant must use the connected Studio tools to apply it. "
            "Focus on deep reasoning, complex programming, "
            "debugging, architecture and technical work.\n\n"
            "User message:\n"

            + message;
    }


public:

    RoutingResult generate(
        const std::string& requestedModel,
        std::string effort,
        const std::string& message,
        const std::string& localModel = {}
    )
    {
        RoutingResult result;


        result.requestedModel =
            requestedModel;


        if (
            trim(
                message
            ).empty()
        )
        {
            result.error =
                "Message cannot be empty.";


            return result;
        }

        if (isStudioConnectionStatusRequest(message))
        {
            return studioConnectionStatus(message);
        }


        if (requestedModel == "ollama")
        {
            return ollama.generate(
                localModel,
                message
            );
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

        else if (requestedModel == "xire" || requestedModel == "roblox")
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
            buildPrompt(
                requestedModel,
                message
            );

        if (requiresLiveStudioTools(message))
        {
            return fallback.generate(
                requestedModel,
                prompt,
                message,
                true
            );
        }


        // ====================================================================
        // FAST FALLBACK MODE
        //
        // If Claude already produced a provider-level failure during this
        // Mythical session, don't waste another model request.
        // ====================================================================

        if (
            gProviderState
                .shouldSkipClaude()
        )
        {
            return fallback.generate(
                requestedModel,
                prompt,
                message,
                false
            );
        }


        // ====================================================================
        // PRIMARY CLAUDE MODEL
        // ====================================================================

        const ProcessResult primary =
            claude.generate(
                primaryModel,
                effort,
                prompt
            );


        if (primary.success())
        {
            result.success =
                true;


            result.fallback =
                false;


            result.backend =
                primaryModel;


            result.content =
                primary.output;


            return result;
        }


        // ====================================================================
        // DETECT PERSISTENT PROVIDER PROBLEM
        // ====================================================================

        if (
            isClaudeProviderFailure(
                primary.output
            )
        )
        {
            gProviderState
                .markClaudeUnavailable();
        }


        // ====================================================================
        // FALLBACK ENGINE
        // ====================================================================

        RoutingResult fallbackResult =
            fallback.generate(
                requestedModel,
                prompt,
                message,
                false
            );


        if (fallbackResult.success)
        {
            return fallbackResult;
        }


        result.error =

            "The primary model failed:\n"

            + primary.output

            + "\n\n"

            + "The fallback system failed:\n"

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


    bool ollamaAvailable() const
    {
        return ollama.available();
    }


    OllamaHttpResponse ollamaModels() const
    {
        return ollama.models();
    }


    OllamaHttpResponse pullOllamaModel() const
    {
        return ollama.pullRecommendedModel();
    }


    bool fastFallbackEnabled() const
    {
        return
            gProviderState
                .shouldSkipClaude();
    }


    bool login() const
    {
        return claude.login();
    }
};


// ============================================================================
// HTTP RESPONSE
// ============================================================================

std::string httpResponse(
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
        << " "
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


// ============================================================================
// SEND ALL
// ============================================================================

bool sendAll(
    SOCKET socket,
    const std::string& value
)
{
    std::size_t sentTotal =
        0;


    while (
        sentTotal
        <
        value.size()
    )
    {
        const int sent =
            send(
                socket,

                value.data()
                + sentTotal,

                static_cast<int>(
                    value.size()
                    - sentTotal
                ),

                0
            );


        if (
            sent == SOCKET_ERROR
            ||
            sent == 0
        )
        {
            return false;
        }


        sentTotal +=
            static_cast<std::size_t>(
                sent
            );
    }


    return true;
}


// ============================================================================
// CONTENT LENGTH
// ============================================================================

std::size_t getContentLength(
    const std::string& headers
)
{
    const std::string lowered =
        lower(
            headers
        );


    const std::string marker =
        "content-length:";


    const std::size_t position =
        lowered.find(
            marker
        );


    if (
        position
        ==
        std::string::npos
    )
    {
        return 0;
    }


    const std::size_t start =
        position
        + marker.size();


    const std::size_t end =
        lowered.find(
            "\r\n",
            start
        );


    try
    {
        return

            static_cast<std::size_t>(

                std::stoull(

                    trim(

                        headers.substr(

                            start,

                            end
                            ==
                            std::string::npos

                                ? std::string::npos

                                : end - start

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
// SERVER
// ============================================================================

class LocalServer
{
private:

    SOCKET server =
        INVALID_SOCKET;


    std::atomic<bool> running =
        false;


    MythicalRouter router;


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
        const std::string& type
    )
    {
        sendAll(
            client,

            httpResponse(
                status,
                statusText,
                body,
                type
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


        std::array<char, 8192>
            buffer{};


        // --------------------------------------------------------------------
        // READ HTTP HEADERS
        // --------------------------------------------------------------------

        while (
            request.find(
                "\r\n\r\n"
            )
            ==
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
                request.size()
                >
                MythicalConfig::MAX_REQUEST_SIZE
            )
            {
                sendJson(
                    client,
                    413,
                    "Payload Too Large",
                    R"({"error":"Request too large."})"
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


        const std::size_t requiredBody =
            getContentLength(
                headers
            );

        if (
            requiredBody > MythicalConfig::MAX_REQUEST_SIZE
            ||
            headerEnd + 4 > MythicalConfig::MAX_REQUEST_SIZE - requiredBody
        )
        {
            sendJson(
                client,
                413,
                "Payload Too Large",
                R"({"error":"Request too large."})"
            );


            closeClient(
                client
            );


            return;
        }


        // --------------------------------------------------------------------
        // READ HTTP BODY
        // --------------------------------------------------------------------

        while (
            body.size()
            <
            requiredBody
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


            body.append(
                buffer.data(),
                received
            );
        }


        // --------------------------------------------------------------------
        // REQUEST LINE
        // --------------------------------------------------------------------

        const std::size_t lineEnd =
            headers.find(
                "\r\n"
            );


        std::istringstream firstLine(
            headers.substr(
                0,
                lineEnd
            )
        );


        std::string method;

        std::string path;

        std::string version;


        firstLine
            >> method
            >> path
            >> version;


        const std::size_t query =
            path.find(
                '?'
            );


        if (
            query
            !=
            std::string::npos
        )
        {
            path =
                path.substr(
                    0,
                    query
                );
        }


        // ====================================================================
        // OPTIONS
        // ====================================================================

        if (
            method
            ==
            "OPTIONS"
        )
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


        // ====================================================================
        // GET /
        // ====================================================================

        if (
            method == "GET"
            &&
            (
                path == "/"
                ||
                path == "/index.html"
            )
        )
        {
            const std::string html =
                readFile(
                    interfacePath()
                );


            if (html.empty())
            {
                sendResponse(
                    client,
                    500,
                    "Internal Server Error",
                    "Mythical interface could not be loaded.",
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


        // ====================================================================
        // GET /ollama/models
        // ====================================================================

        if (
            method == "GET"
            &&
            path == "/ollama/models"
        )
        {
            const OllamaHttpResponse models =
                router.ollamaModels();


            if (!models.success)
            {
                sendJson(
                    client,
                    503,
                    "Service Unavailable",
                    "{\"error\":\""
                    + jsonEscape(models.error)
                    + "\"}"
                );
            }

            else
            {
                sendJson(
                    client,
                    200,
                    "OK",
                    models.body
                );
            }


            closeClient(
                client
            );


            return;
        }


        // ====================================================================
        // POST /ollama/pull
        // ====================================================================

        if (
            method == "POST"
            &&
            path == "/ollama/pull"
        )
        {
            const std::string requestedModel =
                jsonString(
                    body,
                    "model"
                );


            if (
                requestedModel
                !=
                MythicalConfig::OLLAMA_RECOMMENDED_MODEL
            )
            {
                sendJson(
                    client,
                    400,
                    "Bad Request",
                    "{\"error\":\"Only the recommended local model can be downloaded from this UI: "
                    + std::string(
                        MythicalConfig::OLLAMA_RECOMMENDED_MODEL
                    )
                    + ".\"}"
                );


                closeClient(
                    client
                );


                return;
            }


            const OllamaHttpResponse pull =
                router.pullOllamaModel();


            if (!pull.success)
            {
                sendJson(
                    client,
                    503,
                    "Service Unavailable",
                    "{\"error\":\""
                    + jsonEscape(pull.error)
                    + "\"}"
                );
            }

            else
            {
                sendJson(
                    client,
                    200,
                    "OK",
                    "{\"success\":true,\"model\":\""
                    + std::string(
                        MythicalConfig::OLLAMA_RECOMMENDED_MODEL
                    )
                    + "\"}"
                );
            }


            closeClient(
                client
            );


            return;
        }


        // ====================================================================
        // GET /status
        // ====================================================================

        if (
            method == "GET"
            &&
            path == "/status"
        )
        {
            const bool ollamaAvailable =
                router.ollamaAvailable();


            const std::string body =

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

                + "\"fastFallback\":"
                + (
                    router.fastFallbackEnabled()
                        ? "true"
                        : "false"
                )
                + ","

                + "\"freykuModel\":\""
                + MythicalConfig::FREYKU_MODEL
                + "\","

                + "\"xireModel\":\""
                + MythicalConfig::XIRE_MODEL
                + "\","

                + "\"robloxModel\":\""
                + MythicalConfig::XIRE_MODEL
                + "\","

                + "\"ollamaAvailable\":"
                + (
                    ollamaAvailable
                        ? "true"
                        : "false"
                )
                + ","

                + "\"ollamaRecommendedModel\":\""
                + MythicalConfig::OLLAMA_RECOMMENDED_MODEL
                + "\""

                + "}";


            sendJson(
                client,
                200,
                "OK",
                body
            );


            closeClient(
                client
            );


            return;
        }


        // ====================================================================
        // POST /message
        // ====================================================================

        if (
            method == "POST"
            &&
            path == "/message"
        )
        {
            const std::string selectedModel =
                jsonString(
                    body,
                    "model"
                );


            const std::string selectedEffort =
                jsonString(
                    body,
                    "effort"
                );


            const std::string message =
                jsonString(
                    body,
                    "message"
                );

            const std::string localModel =
                jsonString(
                    body,
                    "localModel"
                );


            if (
                selectedModel.empty()
                ||
                trim(
                    message
                ).empty()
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
                    message,
                    localModel
                );


            if (!result.success)
            {
                const std::string json =

                    "{\"error\":\""

                    + jsonEscape(
                        result.error
                    )

                    + "\"}";


                sendJson(
                    client,
                    503,
                    "Service Unavailable",
                    json
                );


                closeClient(
                    client
                );


                return;
            }


            const std::string json =

                "{\"content\":\""

                + jsonEscape(
                    result.content
                )

                + "\","

                + "\"model\":\""
                + jsonEscape(
                    result.requestedModel
                )

                + "\","

                + "\"backend\":\""
                + jsonEscape(
                    result.backend
                )

                + "\","

                + "\"fallback\":"
                + (
                    result.fallback
                        ? "true"
                        : "false"
                )

                + "}";


            sendJson(
                client,
                200,
                "OK",
                json
            );


            closeClient(
                client
            );


            return;
        }


        // ====================================================================
        // 404
        // ====================================================================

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


public:

    ~LocalServer()
    {
        stop();
    }


    bool start()
    {
        WSADATA data{};


        if (
            WSAStartup(
                MAKEWORD(2, 2),
                &data
            )
            != 0
        )
        {
            return false;
        }


        server =
            socket(
                AF_INET,
                SOCK_STREAM,
                IPPROTO_TCP
            );


        if (
            server
            ==
            INVALID_SOCKET
        )
        {
            WSACleanup();


            return false;
        }


        BOOL exclusive =
            TRUE;


        setsockopt(
            server,

            SOL_SOCKET,

            SO_EXCLUSIVEADDRUSE,

            reinterpret_cast<const char*>(
                &exclusive
            ),

            sizeof(
                exclusive
            )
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
            )
            != 1
        )
        {
            closesocket(
                server
            );


            server =
                INVALID_SOCKET;


            WSACleanup();


            return false;
        }


        if (
            bind(
                server,

                reinterpret_cast<sockaddr*>(
                    &address
                ),

                sizeof(
                    address
                )
            )
            ==
            SOCKET_ERROR
        )
        {
            closesocket(
                server
            );


            server =
                INVALID_SOCKET;


            WSACleanup();


            return false;
        }


        if (
            listen(
                server,
                SOMAXCONN
            )
            ==
            SOCKET_ERROR
        )
        {
            closesocket(
                server
            );


            server =
                INVALID_SOCKET;


            WSACleanup();


            return false;
        }


        running =
            true;


        std::cout
            << "[Mythical] Connector running at http://"
            << MythicalConfig::HOST
            << ":"
            << MythicalConfig::PORT
            << "/"
            << std::endl;


        while (running)
        {
            SOCKET client =
                accept(
                    server,
                    nullptr,
                    nullptr
                );


            if (
                client
                ==
                INVALID_SOCKET
            )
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


        if (
            server
            !=
            INVALID_SOCKET
        )
        {
            shutdown(
                server,
                SD_BOTH
            );


            closesocket(
                server
            );


            server =
                INVALID_SOCKET;
        }


        WSACleanup();
    }
};


// ============================================================================
// STATUS
// ============================================================================

void printStatus(
    MythicalRouter& router
)
{
    std::cout

        << "\nMythical AI "
        << MythicalConfig::VERSION
        << "\n\n"

        << "Claude: "
        << (
            router.claudeInstalled()
                ? "installed"
                : "missing"
        )
        << "\n"

        << "Claude auth: "
        << (
            router.claudeAuthenticated()
                ? "connected"
                : "disconnected"
        )
        << "\n"

        << "Fallback executable: "
        << (
            router.fallbackInstalled()
                ? "installed"
                : "missing"
        )
        << "\n"

        << "Fast fallback: "
        << (
            router.fastFallbackEnabled()
                ? "enabled"
                : "disabled"
        )
        << "\n"

        << "Ollama local backend: "
        << (
            router.ollamaAvailable()
                ? "available"
                : "not running"
        )
        << "\n"

        << "Recommended local model: "
        << MythicalConfig::OLLAMA_RECOMMENDED_MODEL
        << "\n"

        << "Freyku primary: "
        << MythicalConfig::FREYKU_MODEL
        << "\n"

        << "Xire primary: "
        << MythicalConfig::XIRE_MODEL
        << "\n\n";
}


// ============================================================================
// INTERACTIVE CONSOLE
// ============================================================================

int interactiveMode()
{
    MythicalRouter router;


    std::cout

        << "Mythical AI Global Connector "
        << MythicalConfig::VERSION
        << "\n\n"

        << "Commands:\n"
        << "status\n"
        << "login\n"
        << "server\n"
        << "freyku <message>\n"
        << "xire <message>\n"
        << "roblox <message>\n"
        << "ollama <message>\n"
        << "exit\n\n";


    while (true)
    {
        std::cout
            << "mythical> ";


        std::string input;


        if (
            !std::getline(
                std::cin,
                input
            )
        )
        {
            break;
        }


        input =
            trim(
                input
            );


        if (
            input == "exit"
            ||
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
                        ? "Login ready.\n"
                        : "Login failed.\n"
                );


            continue;
        }


        if (input == "server")
        {
            LocalServer server;


            return

                server.start()

                    ? 0

                    : 1;
        }


        std::string model;

        std::string message;


        if (
            input.rfind(
                "freyku ",
                0
            )
            == 0
        )
        {
            model =
                "freyku";


            message =
                input.substr(
                    7
                );
        }

        else if (
            input.rfind(
                "xire ",
                0
            )
            == 0
        )
        {
            model =
                "xire";


            message =
                input.substr(
                    5
                );
        }

        else if (
            input.rfind(
                "roblox ",
                0
            )
            == 0
        )
        {
            model =
                "roblox";


            message =
                input.substr(
                    7
                );
        }

        else if (
            input.rfind(
                "ollama ",
                0
            )
            == 0
        )
        {
            model =
                "ollama";


            message =
                input.substr(
                    7
                );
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
                model,

                model == "freyku"
                    ? "high"
                    : "medium",

                message
            );


        if (result.success)
        {
            std::cout
                << "\nBackend: "
                << result.backend;


            if (result.fallback)
            {
                std::cout
                    << " (fallback)";
            }


            std::cout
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
// DIRECT COMMAND
// ============================================================================

int directCommand(
    int argc,
    char* argv[]
)
{
    if (argc < 3)
    {
        return 1;
    }


    const std::string model =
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
            message
                << ' ';
        }


        message
            << argv[index];
    }


    MythicalRouter router;


    const RoutingResult result =
        router.generate(
            model,

            model == "freyku"
                ? "high"
                : "medium",

            message.str()
        );


    if (result.success)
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


                return

                    server.start()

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


                return

                    router.login()

                        ? 0

                        : 1;
            }


            if (
                command == "freyku"
                ||
                command == "xire"
                ||
                command == "roblox"
                ||
                command == "ollama"
            )
            {
                return directCommand(
                    argc,
                    argv
                );
            }


            return 1;
        }


        return interactiveMode();
    }


    catch (
        const std::exception& error
    )
    {
        std::cerr
            << "Mythical error: "
            << error.what()
            << std::endl;


        return 1;
    }


    catch (...)
    {
        std::cerr
            << "Unexpected Mythical error."
            << std::endl;


        return 1;
    }
}