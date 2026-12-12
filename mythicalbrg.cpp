// ============================================================================
// Mythical AI Bridge
// mythicalbrg.cpp
//
// Global process bridge for:
//   - Mythical Interface
//   - Freyku
//   - Xire
//   - Claude Code
//   - Roblox Studio MCP
//
// This file belongs in the ROOT of the Mythical AI repository.
// ============================================================================

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
    #include <windows.h>

    #define MYTHICAL_POPEN  _popen
    #define MYTHICAL_PCLOSE _pclose
#else
    #define MYTHICAL_POPEN  popen
    #define MYTHICAL_PCLOSE pclose
#endif


namespace fs = std::filesystem;


// ============================================================================
// CONFIGURATION
// ============================================================================

namespace Config
{
    constexpr const char* VERSION =
        "1.2";

    constexpr const char* FREYKU_MODEL =
        "fable";

    constexpr const char* XIRE_MODEL =
        "claude-opus-5-5";


#ifdef _WIN32

    constexpr const char* FREYKU_EXECUTABLE =
        "models\\freyku\\freyku.exe";

    constexpr const char* FREYKU_LANGUAGE =
        "models\\freyku\\language.exe";

    constexpr const char* XIRE_EXECUTABLE =
        "models\\xire\\xire.exe";

    constexpr const char* XIRE_LANGUAGE =
        "models\\xire\\language.exe";

#else

    constexpr const char* FREYKU_EXECUTABLE =
        "models/freyku/freyku";

    constexpr const char* FREYKU_LANGUAGE =
        "models/freyku/language";

    constexpr const char* XIRE_EXECUTABLE =
        "models/xire/xire";

    constexpr const char* XIRE_LANGUAGE =
        "models/xire/language";

#endif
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
// SHELL ESCAPING
// ============================================================================

std::string quoteArgument(
    const std::string& input
)
{
#ifdef _WIN32

    std::string output = "\"";

    for (char character : input)
    {
        if (character == '"')
        {
            output += "\\\"";
        }
        else
        {
            output += character;
        }
    }

    output += "\"";

    return output;

#else

    std::string output = "'";

    for (char character : input)
    {
        if (character == '\'')
        {
            output += "'\\''";
        }
        else
        {
            output += character;
        }
    }

    output += "'";

    return output;

#endif
}


// ============================================================================
// PROCESS RUNNER
// ============================================================================

ProcessResult runProcess(
    const std::string& command
)
{
    ProcessResult result;


    // Redirect stderr so Mythical can capture errors too.

#ifdef _WIN32

    const std::string finalCommand =
        command + " 2>&1";

#else

    const std::string finalCommand =
        command + " 2>&1";

#endif


    FILE* pipe =
        MYTHICAL_POPEN(
            finalCommand.c_str(),
            "r"
        );


    if (!pipe)
    {
        result.output =
            "Unable to start process.";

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
        MYTHICAL_PCLOSE(
            pipe
        );


    return result;
}


// ============================================================================
// COMMAND CHECK
// ============================================================================

bool commandExists(
    const std::string& command
)
{

#ifdef _WIN32

    const std::string test =
        "where "
        + command
        + " >nul 2>nul";

#else

    const std::string test =
        "command -v "
        + command
        + " >/dev/null 2>&1";

#endif


    return std::system(
        test.c_str()
    ) == 0;
}


// ============================================================================
// CLAUDE CODE
// ============================================================================

class ClaudeBridge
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


#ifdef _WIN32

        return std::system(
            "claude auth status >nul 2>nul"
        ) == 0;

#else

        return std::system(
            "claude auth status >/dev/null 2>&1"
        ) == 0;

#endif
    }


    bool login()
    {
        if (!installed())
        {
            return false;
        }


        std::cout
            << "[Mythical] Starting Claude login...\n";


        const int result =
            std::system(
                "claude auth login"
            );


        return (
            result == 0
            &&
            authenticated()
        );
    }


    ProcessResult generate(
        const std::string& model,
        const std::string& effort,
        const std::string& prompt
    )
    {
        if (!authenticated())
        {
            return {
                1,
                "Claude Code is not authenticated."
            };
        }


        std::string command =
            "claude -p "
            + quoteArgument(prompt)
            + " --model "
            + quoteArgument(model);


        if (!effort.empty())
        {
            command +=
                " --effort "
                + quoteArgument(effort);
        }


        return runProcess(
            command
        );
    }
};


// ============================================================================
// MODEL ROUTING
// ============================================================================

class ModelRouter
{
private:

    ClaudeBridge claude;


public:

    ProcessResult send(
        const std::string& model,
        const std::string& effort,
        const std::string& message
    )
    {
        if (model == "freyku")
        {
            return runFreyku(
                effort,
                message
            );
        }


        if (model == "xire")
        {
            return runXire(
                effort,
                message
            );
        }


        return {
            1,
            "Unknown Mythical model: "
            + model
        };
    }


private:

    ProcessResult runFreyku(
        const std::string& effort,
        const std::string& message
    )
    {
        const std::string prompt =
            "You are Freyku, part of the Mythical AI family.\n"
            "Be precise, practical and strong at coding, "
            "reasoning and game development.\n\n"
            "User:\n"
            + message;


        return claude.generate(
            Config::FREYKU_MODEL,
            effort,
            prompt
        );
    }


    ProcessResult runXire(
        const std::string& effort,
        const std::string& message
    )
    {
        const std::string prompt =
            "You are Xire, part of the Mythical AI family.\n"
            "Focus on deep reasoning, programming, debugging, "
            "software architecture and complex technical work.\n\n"
            "User:\n"
            + message;


        return claude.generate(
            Config::XIRE_MODEL,
            effort,
            prompt
        );
    }
};


// ============================================================================
// ROBLOX MCP
// ============================================================================

class RobloxMCP
{
public:

    static std::string launcherPath()
    {

#ifdef _WIN32

        const char* localAppData =
            std::getenv(
                "LOCALAPPDATA"
            );


        if (!localAppData)
        {
            return {};
        }


        fs::path path =
            fs::path(localAppData)
            / "Roblox"
            / "mcp.bat";


        return path.string();

#else

        return
            "/Applications/RobloxStudio.app/"
            "Contents/MacOS/StudioMCP";

#endif
    }


    static bool available()
    {
        const std::string launcher =
            launcherPath();


        if (launcher.empty())
        {
            return false;
        }


        return fs::exists(
            launcher
        );
    }


    static bool start()
    {
        if (!available())
        {
            std::cerr
                << "[Mythical MCP] "
                << "Roblox Studio MCP launcher not found.\n";

            return false;
        }


        const std::string launcher =
            launcherPath();


#ifdef _WIN32

        std::string command =
            "start \"Mythical Roblox MCP\" "
            "cmd.exe /c "
            + quoteArgument(
                launcher
            );


#else

        std::string command =
            quoteArgument(
                launcher
            )
            + " &";

#endif


        return std::system(
            command.c_str()
        ) == 0;
    }
};


// ============================================================================
// MYTHICAL STATUS
// ============================================================================

void printStatus()
{
    ClaudeBridge claude;


    std::cout
        << "\n========================================\n"
        << "             MYTHICAL AI\n"
        << "========================================\n"

        << "Version: "
        << Config::VERSION
        << "\n\n";


    std::cout
        << "Claude Code: "
        << (
            claude.installed()
                ? "Installed"
                : "Not installed"
        )
        << '\n';


    std::cout
        << "Claude Authentication: "
        << (
            claude.authenticated()
                ? "Connected"
                : "Disconnected"
        )
        << '\n';


    std::cout
        << "Roblox MCP Launcher: "
        << (
            RobloxMCP::available()
                ? "Available"
                : "Unavailable"
        )
        << '\n';


    std::cout
        << '\n';
}


// ============================================================================
// HELP
// ============================================================================

void printHelp()
{
    std::cout
        << "\nMythical Bridge Commands\n"
        << "------------------------\n\n"

        << "status\n"
        << "    Check Mythical connections.\n\n"

        << "login\n"
        << "    Sign into Claude Code.\n\n"

        << "mcp\n"
        << "    Start the Roblox Studio MCP launcher.\n\n"

        << "freyku <message>\n"
        << "    Send a prompt through Freyku.\n\n"

        << "xire <message>\n"
        << "    Send a prompt through Xire.\n\n"

        << "exit\n"
        << "    Close Mythical Bridge.\n\n";
}


// ============================================================================
// INTERACTIVE BRIDGE
// ============================================================================

int interactiveMode()
{
    ModelRouter router;

    ClaudeBridge claude;


    std::cout
        << "Mythical AI Bridge "
        << Config::VERSION
        << "\n";

    std::cout
        << "Type 'help' for commands.\n\n";


    while (true)
    {
        std::cout
            << "mythical> ";


        std::string input;

        std::getline(
            std::cin,
            input
        );


        if (input.empty())
        {
            continue;
        }


        if (
            input == "exit"
            ||
            input == "quit"
        )
        {
            break;
        }


        if (input == "help")
        {
            printHelp();

            continue;
        }


        if (input == "status")
        {
            printStatus();

            continue;
        }


        if (input == "login")
        {
            const bool success =
                claude.login();


            std::cout
                << (
                    success
                        ? "Claude connected.\n"
                        : "Claude login failed.\n"
                );


            continue;
        }


        if (input == "mcp")
        {
            const bool success =
                RobloxMCP::start();


            std::cout
                << (
                    success
                        ? "Roblox MCP started.\n"
                        : "Unable to start Roblox MCP.\n"
                );


            continue;
        }


        // ----------------------------------------------------
        // FREYKU
        // ----------------------------------------------------

        constexpr const char* FREYKU_PREFIX =
            "freyku ";


        if (
            input.rfind(
                FREYKU_PREFIX,
                0
            ) == 0
        )
        {
            const std::string message =
                input.substr(
                    std::string(
                        FREYKU_PREFIX
                    ).size()
                );


            const ProcessResult result =
                router.send(
                    "freyku",
                    "high",
                    message
                );


            std::cout
                << "\nFreyku > "
                << result.output
                << "\n";


            continue;
        }


        // ----------------------------------------------------
        // XIRE
        // ----------------------------------------------------

        constexpr const char* XIRE_PREFIX =
            "xire ";


        if (
            input.rfind(
                XIRE_PREFIX,
                0
            ) == 0
        )
        {
            const std::string message =
                input.substr(
                    std::string(
                        XIRE_PREFIX
                    ).size()
                );


            const ProcessResult result =
                router.send(
                    "xire",
                    "medium",
                    message
                );


            std::cout
                << "\nXire > "
                << result.output
                << "\n";


            continue;
        }


        std::cout
            << "Unknown command. "
            << "Type 'help'.\n";
    }


    return 0;
}


// ============================================================================
// COMMAND LINE API
// ============================================================================

int commandMode(
    int argc,
    char* argv[]
)
{
    if (argc < 2)
    {
        return interactiveMode();
    }


    const std::string command =
        argv[1];


    if (command == "status")
    {
        printStatus();

        return 0;
    }


    if (command == "mcp")
    {
        return
            RobloxMCP::start()
                ? 0
                : 1;
    }


    if (command == "login")
    {
        ClaudeBridge claude;


        return
            claude.login()
                ? 0
                : 1;
    }


    if (
        command == "freyku"
        ||
        command == "xire"
    )
    {
        if (argc < 3)
        {
            std::cerr
                << "No prompt provided.\n";

            return 1;
        }


        std::ostringstream prompt;


        for (
            int i = 2;
            i < argc;
            ++i
        )
        {
            if (i > 2)
            {
                prompt << ' ';
            }


            prompt
                << argv[i];
        }


        ModelRouter router;


        ProcessResult result =
            router.send(
                command,
                command == "freyku"
                    ? "high"
                    : "medium",
                prompt.str()
            );


        std::cout
            << result.output;


        return
            result.success()
                ? 0
                : 1;
    }


    std::cerr
        << "Unknown command: "
        << command
        << '\n';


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
        return commandMode(
            argc,
            argv
        );
    }

    catch (
        const std::exception& error
    )
    {
        std::cerr
            << "Mythical Bridge Error: "
            << error.what()
            << '\n';


        return 1;
    }
}
