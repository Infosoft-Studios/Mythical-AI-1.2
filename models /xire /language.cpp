// language.cpp
//
// Mythical AI - Xire
//
// Xire language backend.
//
// Architecture:
//
// Mythical AI
//      |
//      v
//     Xire
//      |
//      v
// language.cpp
//      |
//      v
// Claude Code CLI
//      |
//      v
// Claude Opus 5.5
//
// Authentication is handled by Claude Code.
// No Anthropic API key is stored in this source file.

#include <array>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

#ifdef _WIN32
    #define XIRE_POPEN  _popen
    #define XIRE_PCLOSE _pclose
#else
    #define XIRE_POPEN  popen
    #define XIRE_PCLOSE pclose
#endif


namespace mythical::xire {

// ============================================================
// CONSTANTS
// ============================================================

constexpr const char* XIRE_NAME =
    "Xire";

constexpr const char* CLAUDE_MODEL =
    "claude-opus-5-5";

constexpr const char* MYTHICAL_VERSION =
    "1.2";


// ============================================================
// COMMAND RESULT
// ============================================================

struct CommandResult
{
    int exitCode = -1;

    std::string output;
};


// ============================================================
// SHELL ESCAPING
// ============================================================

std::string escapeShellArgument(
    const std::string& input
)
{
#ifdef _WIN32

    // Windows command-line quoting.

    std::string escaped = "\"";

    for (char c : input)
    {
        if (c == '"')
        {
            escaped += "\\\"";
        }
        else
        {
            escaped += c;
        }
    }

    escaped += "\"";

    return escaped;

#else

    // POSIX shell-safe single-quoted argument.

    std::string escaped = "'";

    for (char c : input)
    {
        if (c == '\'')
        {
            escaped += "'\\''";
        }
        else
        {
            escaped += c;
        }
    }

    escaped += "'";

    return escaped;

#endif
}


// ============================================================
// RUN COMMAND
// ============================================================

CommandResult runCommand(
    const std::string& command
)
{
    CommandResult result;

    FILE* pipe =
        XIRE_POPEN(
            command.c_str(),
            "r"
        );


    if (!pipe)
    {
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
        )
        != nullptr
    )
    {
        result.output +=
            buffer.data();
    }


    result.exitCode =
        XIRE_PCLOSE(pipe);


    return result;
}


// ============================================================
// CLAUDE CODE CONNECTION
// ============================================================

class ClaudeConnection
{
private:

    bool authenticated = false;


public:

    // ========================================================
    // CHECK WHETHER CLAUDE EXISTS
    // ========================================================

    bool isInstalled()
    {

#ifdef _WIN32

        const int code =
            std::system(
                "where claude >nul 2>nul"
            );

#else

        const int code =
            std::system(
                "command -v claude "
                ">/dev/null 2>&1"
            );

#endif

        return code == 0;
    }


    // ========================================================
    // CHECK AUTHENTICATION
    // ========================================================

    bool checkAuthentication()
    {
        const int code =
            std::system(
#ifdef _WIN32
                "claude auth status >nul 2>nul"
#else
                "claude auth status >/dev/null 2>&1"
#endif
            );


        authenticated =
            (code == 0);


        return authenticated;
    }


    // ========================================================
    // LOGIN
    // ========================================================

    bool login()
    {
        std::cout
            << "\n[Xire] Claude authentication required.\n"
            << "[Xire] Starting Claude login...\n\n";


        const int code =
            std::system(
                "claude auth login"
            );


        if (code != 0)
        {
            std::cerr
                << "\n[Xire] Claude login failed.\n";

            return false;
        }


        return checkAuthentication();
    }


    // ========================================================
    // CONNECT
    // ========================================================

    bool connect()
    {
        if (!isInstalled())
        {
            std::cerr
                << "[Xire] Claude Code was not found.\n";

            return false;
        }


        std::cout
            << "[Xire] Claude Code detected.\n";


        if (checkAuthentication())
        {
            std::cout
                << "[Xire] Claude authentication ready.\n";

            return true;
        }


        return login();
    }


    // ========================================================
    // GENERATE
    // ========================================================

    std::string generate(
        const std::string& prompt
    )
    {
        if (prompt.empty())
        {
            return {};
        }


        // Xire identity/instructions.
        //
        // This tells the backend how Xire should behave
        // without pretending Xire owns Claude's model.

        const std::string xirePrompt =

            "You are Xire, an AI model interface "
            "inside the Mythical AI family.\n\n"

            "Be precise, intelligent, practical, "
            "and especially strong at programming, "
            "reasoning, debugging, game development, "
            "and technical problem solving.\n\n"

            "User message:\n"
            + prompt;


        const std::string command =

            "claude -p "
            + escapeShellArgument(
                xirePrompt
            )

            + " --model "
            + escapeShellArgument(
                CLAUDE_MODEL
            );


        CommandResult result =
            runCommand(command);


        if (result.exitCode != 0)
        {
            std::cerr
                << "\n[Xire] Claude request failed.\n";

            return {};
        }


        return result.output;
    }
};


// ============================================================
// XIRE LANGUAGE
// ============================================================

class Language
{
private:

    ClaudeConnection claude;

    bool connected = false;


public:

    // ========================================================
    // INITIALISE
    // ========================================================

    Language()
    {
        std::cout
            << "========================================\n"
            << "             MYTHICAL AI\n"
            << "========================================\n\n"

            << "Model: "
            << XIRE_NAME
            << "\n"

            << "Mythical Version: "
            << MYTHICAL_VERSION
            << "\n"

            << "Intelligence Backend: "
            << CLAUDE_MODEL
            << "\n\n";


        connected =
            claude.connect();


        if (connected)
        {
            std::cout
                << "\n[Xire] Intelligence ready.\n";
        }
        else
        {
            std::cout
                << "\n[Xire] Claude backend unavailable.\n";
        }
    }


    // ========================================================
    // READY
    // ========================================================

    bool ready() const
    {
        return connected;
    }


    // ========================================================
    // GENERATE RESPONSE
    // ========================================================

    std::string generate(
        const std::string& prompt
    )
    {
        if (prompt.empty())
        {
            return
                "Please enter a message.";
        }


        if (!connected)
        {
            std::cout
                << "[Xire] Reconnecting...\n";


            connected =
                claude.connect();


            if (!connected)
            {
                return
                    "Xire could not connect to Claude.";
            }
        }


        std::string response =
            claude.generate(prompt);


        if (response.empty())
        {
            return
                "Xire did not receive a response "
                "from the Claude backend.";
        }


        return response;
    }
};

} // namespace mythical::xire


// ============================================================
// TERMINAL
// ============================================================

int main()
{
    mythical::xire::Language xire;


    if (!xire.ready())
    {
        std::cerr
            << "\nXire full intelligence is unavailable.\n"
            << "The Python launcher can use "
            << "lightweight mode instead.\n";

        return 1;
    }


    std::cout
        << "\nCommands:\n"
        << "/exit  - Exit Xire\n"
        << "/quit  - Exit Xire\n\n";


    while (true)
    {
        std::cout
            << "You > ";


        std::string prompt;

        std::getline(
            std::cin,
            prompt
        );


        if (
            prompt == "/exit"
            ||
            prompt == "/quit"
        )
        {
            std::cout
                << "\nXire > Goodbye.\n";

            break;
        }


        if (prompt.empty())
        {
            continue;
        }


        std::cout
            << "\nXire is thinking...\n\n";


        const std::string response =
            xire.generate(
                prompt
            );


        std::cout
            << "Xire > "
            << response
            << "\n\n";
    }


    return 0;
}
