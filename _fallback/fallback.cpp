// ============================================================================
// Mythical AI Fallback Engine
// _fallback/fallback.cpp
//
// Mythical AI 1.2
//
// Fallback order:
//
//   Claude Haiku 5.5
//          |
//          | unavailable
//          v
//   Big Pickle through OpenCode
//
// Big Pickle uses OpenCode's structured JSON output so that terminal UI
// decorations are not returned to Mythical.
// ============================================================================

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>

#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>


// ============================================================================
// CONFIG
// ============================================================================

namespace FallbackConfig
{
    constexpr const char* HAIKU_MODEL =
        "claude-haiku-5-5";

    constexpr const char* BIG_PICKLE_MODEL =
        "opencode/big-pickle";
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
// FALLBACK RESULT
// ============================================================================

struct FallbackResult
{
    bool success = false;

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


// ============================================================================
// JSON ESCAPE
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
                        << hex[
                            (character >> 4)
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
// WINDOWS ARGUMENT QUOTING
// ============================================================================

std::string quoteWindowsArgument(
    const std::string& input
)
{
    std::string result =
        "\"";


    unsigned int backslashes =
        0;


    for (
        char character :
        input
    )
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


            result +=
                '"';


            backslashes =
                0;


            continue;
        }


        result.append(
            backslashes,
            '\\'
        );


        backslashes =
            0;


        result +=
            character;
    }


    result.append(
        backslashes * 2,
        '\\'
    );


    result +=
        '"';


    return result;
}


// ============================================================================
// EXECUTE COMMAND
// ============================================================================

ProcessResult runCommand(
    const std::string& command
)
{
    ProcessResult result;


    const std::string finalCommand =
        command
        + " 2>&1";


    FILE* pipe =
        _popen(
            finalCommand.c_str(),
            "r"
        );


    if (!pipe)
    {
        result.output =
            "Could not start process.";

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
// SIMPLE JSON STRING PARSER
//
// This is deliberately small. It extracts a JSON string associated with
// a specific property and handles the common escape sequences OpenCode's
// JSON output can contain.
// ============================================================================

std::string jsonStringValue(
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

    bool escaped =
        false;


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
                    value +=
                        character;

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
// JSON LINE EVENT TYPE
// ============================================================================

std::string jsonEventType(
    const std::string& line
)
{
    return jsonStringValue(
        line,
        "type"
    );
}


// ============================================================================
// EXTRACT OPENCODE TEXT
//
// OpenCode's --format json output is newline-delimited JSON.
// We collect textual content from the structured events.
//
// Because CLI event schemas can evolve, this accepts several likely textual
// field names while ignoring metadata/path/tool records.
// ============================================================================

std::string extractOpenCodeText(
    const std::string& output
)
{
    std::istringstream lines(
        output
    );


    std::ostringstream collected;


    std::string line;


    while (
        std::getline(
            lines,
            line
        )
    )
    {
        line =
            trim(
                line
            );


        if (line.empty())
        {
            continue;
        }


        // Structured output should be JSON lines.
        //
        // Ignore any unexpected plain terminal/log line rather than
        // exposing it in the Mythical interface.

        if (
            line.front() != '{'
        )
        {
            continue;
        }


        const std::string type =
            lower(
                jsonEventType(
                    line
                )
            );


        // Ignore obvious tool/path/metadata events.

        if (
            type.find("tool")
            != std::string::npos

            ||

            type.find("file")
            != std::string::npos

            ||

            type.find("path")
            != std::string::npos

            ||

            type.find("step")
            != std::string::npos
        )
        {
            continue;
        }


        std::string text =
            jsonStringValue(
                line,
                "text"
            );


        if (text.empty())
        {
            text =
                jsonStringValue(
                    line,
                    "content"
                );
        }


        if (text.empty())
        {
            text =
                jsonStringValue(
                    line,
                    "message"
                );
        }


        if (text.empty())
        {
            continue;
        }


        if (
            collected.tellp() > 0
        )
        {
            collected
                << '\n';
        }


        collected
            << text;
    }


    return trim(
        collected.str()
    );
}


// ============================================================================
// CLAUDE STATUS
// ============================================================================

bool claudeAvailable()
{
    if (
        !commandExists(
            "claude"
        )
    )
    {
        return false;
    }


    return
        std::system(
            "claude auth status >nul 2>nul"
        )
        == 0;
}


// ============================================================================
// OPENCODE STATUS
// ============================================================================

bool openCodeAvailable()
{
    return commandExists(
        "opencode"
    );
}


// ============================================================================
// HAIKU
// ============================================================================

ProcessResult runHaiku(
    const std::string& prompt
)
{
    if (!claudeAvailable())
    {
        return {
            1,
            "Claude Code is unavailable or not authenticated."
        };
    }


    const std::string command =
        "claude -p "

        + quoteWindowsArgument(
            prompt
        )

        + " --model "

        + quoteWindowsArgument(
            FallbackConfig::HAIKU_MODEL
        )

        + " --effort medium";


    return runCommand(
        command
    );
}


// ============================================================================
// BIG PICKLE
// ============================================================================

ProcessResult runBigPickle(
    const std::string& prompt
)
{
    if (!openCodeAvailable())
    {
        return {
            1,
            "OpenCode is not installed."
        };
    }


    // OpenCode documents --format json for newline-delimited
    // structured output intended for scripts.

    const std::string command =
        "opencode run "

        "--format json "

        "--model "

        + quoteWindowsArgument(
            FallbackConfig::BIG_PICKLE_MODEL
        )

        + " "

        + quoteWindowsArgument(
            prompt
        );


    ProcessResult raw =
        runCommand(
            command
        );


    if (!raw.success())
    {
        return raw;
    }


    const std::string content =
        extractOpenCodeText(
            raw.output
        );


    if (content.empty())
    {
        return {
            1,
            "Big Pickle completed but no assistant text "
            "could be extracted from OpenCode."
        };
    }


    return {
        0,
        content
    };
}


// ============================================================================
// PROVIDER FAILURE DETECTION
// ============================================================================

bool looksLikeProviderFailure(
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
            "not authenticated"
        )
        != std::string::npos

        ||

        value.find(
            "authentication"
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
// FALLBACK ROUTING
// ============================================================================

FallbackResult runFallback(
    const std::string& prompt
)
{
    // ========================================================================
    // HAIKU 5.5
    // ========================================================================

    const ProcessResult haiku =
        runHaiku(
            prompt
        );


    if (haiku.success())
    {
        return {
            true,

            "Claude Haiku 5.5",

            haiku.output,

            {}
        };
    }


    std::cerr
        << "[Fallback] Haiku unavailable."
        << std::endl;


    if (
        looksLikeProviderFailure(
            haiku.output
        )
    )
    {
        std::cerr
            << "[Fallback] Claude provider cannot "
            << "complete the request."
            << std::endl;
    }


    // ========================================================================
    // BIG PICKLE
    // ========================================================================

    const ProcessResult pickle =
        runBigPickle(
            prompt
        );


    if (pickle.success())
    {
        return {
            true,

            "Big Pickle",

            pickle.output,

            {}
        };
    }


    std::cerr
        << "[Fallback] Big Pickle unavailable."
        << std::endl;


    // ========================================================================
    // NOTHING WORKED
    // ========================================================================

    std::string error =
        "No Mythical fallback backend is available.";


    if (!haiku.output.empty())
    {
        error +=
            "\n\nHaiku:\n"
            + haiku.output;
    }


    if (!pickle.output.empty())
    {
        error +=
            "\n\nBig Pickle:\n"
            + pickle.output;
    }


    return {
        false,

        "none",

        {},

        error
    };
}


// ============================================================================
// RETURN RESULT TO MYTHICALBRG
// ============================================================================

void printResult(
    const FallbackResult& result
)
{
    if (result.success)
    {
        std::cout

            << "{"

            << "\"success\":true,"

            << "\"fallback\":true,"

            << "\"backend\":\""
            << jsonEscape(
                result.backend
            )
            << "\","

            << "\"content\":\""
            << jsonEscape(
                result.content
            )
            << "\""

            << "}"

            << std::endl;


        return;
    }


    std::cout

        << "{"

        << "\"success\":false,"

        << "\"fallback\":true,"

        << "\"backend\":\""
        << jsonEscape(
            result.backend
        )
        << "\","

        << "\"error\":\""
        << jsonEscape(
            result.error
        )
        << "\""

        << "}"

        << std::endl;
}


// ============================================================================
// STATUS
// ============================================================================

void printStatus()
{
    std::cout

        << "{"

        << "\"haiku\":"
        << (
            claudeAvailable()
                ? "true"
                : "false"
        )

        << ","

        << "\"bigPickle\":"
        << (
            openCodeAvailable()
                ? "true"
                : "false"
        )

        << "}"

        << std::endl;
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
        // --------------------------------------------------------------------
        // STATUS
        // --------------------------------------------------------------------

        if (
            argc >= 2
            &&
            std::string(
                argv[1]
            )
            == "--status"
        )
        {
            printStatus();


            return 0;
        }


        // --------------------------------------------------------------------
        // REQUIRE PROMPT
        // --------------------------------------------------------------------

        if (argc < 2)
        {
            std::cerr
                << "Usage:\n"
                << "  mythicalfallback.exe \"prompt\"\n"
                << "  mythicalfallback.exe --status\n";


            return 1;
        }


        // --------------------------------------------------------------------
        // COMBINE ARGUMENTS
        // --------------------------------------------------------------------

        std::ostringstream prompt;


        for (
            int index = 1;
            index < argc;
            ++index
        )
        {
            if (index > 1)
            {
                prompt
                    << ' ';
            }


            prompt
                << argv[index];
        }


        // --------------------------------------------------------------------
        // FALLBACK
        // --------------------------------------------------------------------

        const FallbackResult result =
            runFallback(
                prompt.str()
            );


        printResult(
            result
        );


        return
            result.success
                ? 0
                : 1;
    }


    catch (
        const std::exception& error
    )
    {
        std::cout

            << "{"

            << "\"success\":false,"

            << "\"fallback\":true,"

            << "\"backend\":\"none\","

            << "\"error\":\""
            << jsonEscape(
                error.what()
            )
            << "\""

            << "}"

            << std::endl;


        return 1;
    }


    catch (...)
    {
        std::cout

            << "{"

            << "\"success\":false,"

            << "\"fallback\":true,"

            << "\"backend\":\"none\","

            << "\"error\":\"Unexpected fallback error.\""

            << "}"

            << std::endl;


        return 1;
    }
}