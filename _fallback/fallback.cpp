// ============================================================================
// Mythical AI Fallback Manager
// _fallback/fallback.cpp
//
// Fallback chain:
//
// Primary Mythical model fails
//          |
//          v
// Claude Haiku 5.5
//          |
//          | fails
//          v
// Big Pickle via OpenCode
//          |
//          | fails
//          v
// No backend available
//
// This executable is invoked by mythicalbrg.exe.
//
// Usage:
//
//   mythicalfallback.exe "prompt"
//
// Optional:
//
//   mythicalfallback.exe --status
//
// Output:
//   JSON
// ============================================================================

#define WIN32_LEAN_AND_MEAN

#include <windows.h>

#include <array>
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

    bool fallback = true;

    std::string backend;

    std::string output;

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


// ============================================================================
// JSON ESCAPING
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


    return output.str();
}


// ============================================================================
// WINDOWS ARGUMENT ESCAPING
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


            result += '"';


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
            "Process could not be started.";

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
// PROGRAM CHECK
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
// CLAUDE CHECK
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


    return std::system(
        "claude auth status >nul 2>nul"
    ) == 0;
}


// ============================================================================
// OPENCODE CHECK
// ============================================================================

bool openCodeAvailable()
{
    return commandExists(
        "opencode"
    );
}


// ============================================================================
// TRY HAIKU
// ============================================================================

ProcessResult runHaiku(
    const std::string& prompt
)
{
    if (!claudeAvailable())
    {
        return {
            1,

            "Claude Code is unavailable "
            "or is not authenticated."
        };
    }


    std::string command =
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
// TRY BIG PICKLE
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


    // Big Pickle's model identifier inside OpenCode.
    //
    // OpenCode must already be configured/authenticated
    // by the user. Mythical never stores provider keys.


    std::string command =
        "opencode run "

        + quoteWindowsArgument(
            prompt
        )

        + " --model "

        + quoteWindowsArgument(
            FallbackConfig::BIG_PICKLE_MODEL
        );


    return runCommand(
        command
    );
}


// ============================================================================
// DETECT BILLING / AUTH FAILURE
// ============================================================================

bool looksLikeUnavailableProvider(
    const std::string& output
)
{
    const std::string lower =
        [&output]()
        {
            std::string result =
                output;


            for (char& character : result)
            {
                if (
                    character >= 'A'
                    &&
                    character <= 'Z'
                )
                {
                    character =
                        static_cast<char>(
                            character
                            - 'A'
                            + 'a'
                        );
                }
            }


            return result;
        }();


    return
        lower.find(
            "credit balance is too low"
        )
        != std::string::npos

        ||

        lower.find(
            "not authenticated"
        )
        != std::string::npos

        ||

        lower.find(
            "authentication"
        )
        != std::string::npos

        ||

        lower.find(
            "unauthorized"
        )
        != std::string::npos

        ||

        lower.find(
            "model not available"
        )
        != std::string::npos

        ||

        lower.find(
            "model unavailable"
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
    // 1. HAIKU
    // ========================================================================

    ProcessResult haiku =
        runHaiku(
            prompt
        );


    if (haiku.success())
    {
        return {

            true,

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
        looksLikeUnavailableProvider(
            haiku.output
        )
    )
    {
        std::cerr
            << "[Fallback] Claude provider "
            << "cannot complete the request."
            << std::endl;
    }


    // ========================================================================
    // 2. BIG PICKLE
    // ========================================================================

    ProcessResult pickle =
        runBigPickle(
            prompt
        );


    if (pickle.success())
    {
        return {

            true,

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
    // ALL BACKENDS FAILED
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

        true,

        "none",

        {},

        error

    };
}


// ============================================================================
// JSON OUTPUT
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
                result.output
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
        // PROMPT REQUIRED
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
        // BUILD PROMPT FROM ALL ARGUMENTS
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
                prompt << ' ';
            }


            prompt
                << argv[index];
        }


        // --------------------------------------------------------------------
        // RUN FALLBACK
        // --------------------------------------------------------------------

        const FallbackResult result =
            runFallback(
                prompt.str()
            );


        printResult(
            result
        );


        return result.success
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