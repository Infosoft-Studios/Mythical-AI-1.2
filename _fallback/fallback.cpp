// ============================================================================
// Mythical AI Fallback Engine
// _fallback/fallback.cpp
//
// Mythical AI 1.2
//
// Fallback chain:
//
//      Primary Claude model failed
//                  |
//                  v
//          Claude Haiku 5.5
//                  |
//                  | failure
//                  v
//             Big Pickle
//              OpenCode
//
// Big Pickle uses OpenCode's normal "run" output, which is then cleaned
// before being returned to mythicalbrg.exe.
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
// RUN COMMAND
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
// COMMAND EXISTS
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
// REMOVE ANSI TERMINAL ESCAPES
//
// OpenCode can output terminal colour/control escape sequences such as:
//
// ESC [ 0 m
//
// These do not belong in Mythical's HTML interface.
// ============================================================================

std::string stripAnsi(
    const std::string& input
)
{
    std::string output;


    for (
        std::size_t index = 0;
        index < input.size();
        ++index
    )
    {
        const unsigned char character =
            static_cast<unsigned char>(
                input[index]
            );


        if (
            character == 0x1B
            &&
            index + 1 < input.size()
            &&
            input[index + 1] == '['
        )
        {
            index += 2;


            while (index < input.size())
            {
                const unsigned char current =
                    static_cast<unsigned char>(
                        input[index]
                    );


                // End of ANSI CSI sequence.

                if (
                    current >= 0x40
                    &&
                    current <= 0x7E
                )
                {
                    break;
                }


                ++index;
            }


            continue;
        }


        output +=
            static_cast<char>(
                character
            );
    }


    return output;
}


// ============================================================================
// REMOVE OPENCODE DECORATION
//
// The working OpenCode plain output previously looked similar to:
//
// > build · big-pickle
// actual response
//
// We remove only a leading OpenCode Big Pickle status/header line.
// Everything after it remains intact, including Markdown.
// ============================================================================

std::string cleanOpenCodeOutput(
    const std::string& input
)
{
    const std::string cleaned =
        stripAnsi(
            input
        );


    std::istringstream stream(
        cleaned
    );


    std::ostringstream answer;


    std::string line;


    bool contentStarted =
        false;


    while (
        std::getline(
            stream,
            line
        )
    )
    {
        const std::string current =
            trim(
                line
            );


        // --------------------------------------------------------
        // Empty line
        // --------------------------------------------------------

        if (current.empty())
        {
            if (contentStarted)
            {
                answer << '\n';
            }


            continue;
        }


        // --------------------------------------------------------
        // Known OpenCode Big Pickle header
        // --------------------------------------------------------

        if (!contentStarted)
        {
            const std::string lowered =
                lower(
                    current
                );


            if (
                current.front() == '>'
                &&
                lowered.find(
                    "big-pickle"
                )
                != std::string::npos
            )
            {
                continue;
            }
        }


        // --------------------------------------------------------
        // Actual answer
        // --------------------------------------------------------

        if (contentStarted)
        {
            answer << '\n';
        }


        answer << line;


        contentStarted =
            true;
    }


    return trim(
        answer.str()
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


    // ------------------------------------------------------------------------
    // This is the OpenCode invocation that already worked successfully
    // on the user's Windows machine.
    //
    // OpenCode:
    //
    //     opencode run --model opencode/big-pickle "prompt"
    //
    // ------------------------------------------------------------------------

    const std::string command =

        "opencode run "

        "--model "

        + quoteWindowsArgument(
            FallbackConfig::BIG_PICKLE_MODEL
        )

        + " "

        + quoteWindowsArgument(
            prompt
        );


    ProcessResult result =
        runCommand(
            command
        );


    if (!result.success())
    {
        return result;
    }


    // ------------------------------------------------------------------------
    // Remove terminal control sequences and OpenCode's header.
    //
    // IMPORTANT:
    // Keep Markdown untouched.
    // ------------------------------------------------------------------------

    result.output =
        cleanOpenCodeOutput(
            result.output
        );


    if (result.output.empty())
    {
        return {
            1,
            "Big Pickle returned no answer."
        };
    }


    return result;
}


// ============================================================================
// CLAUDE PROVIDER FAILURE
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
// FALLBACK ENGINE
// ============================================================================

FallbackResult runFallback(
    const std::string& prompt
)
{
    // ========================================================================
    // 1. CLAUDE HAIKU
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
        isClaudeProviderFailure(
            haiku.output
        )
    )
    {
        std::cerr
            << "[Fallback] Claude provider cannot complete "
            << "the request."
            << std::endl;
    }


    // ========================================================================
    // 2. BIG PICKLE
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
    // NOTHING AVAILABLE
    // ========================================================================

    std::string error =
        "No Mythical fallback backend is currently available.";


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
// JSON RESULT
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
        // ====================================================================
        // STATUS
        // ====================================================================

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


        // ====================================================================
        // PROMPT REQUIRED
        // ====================================================================

        if (argc < 2)
        {
            std::cerr

                << "Usage:\n"

                << "  mythicalfallback.exe \"prompt\"\n"

                << "  mythicalfallback.exe --status\n";


            return 1;
        }


        // ====================================================================
        // COMBINE PROMPT ARGUMENTS
        // ====================================================================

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


        // ====================================================================
        // RUN FALLBACK
        // ====================================================================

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