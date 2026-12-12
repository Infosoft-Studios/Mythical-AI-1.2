// language.cpp
// Mythical AI - Freyku Language Layer
//
// NORMAL MODE:
// Mythical -> Freyku -> authenticated Claude connection -> response
//
// LOW-END / LOCAL MODE:
// Mythical -> Freyku -> freyku.py tokenizer -> local processing

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>

#ifdef _WIN32
    #define MYTHICAL_POPEN _popen
    #define MYTHICAL_PCLOSE _pclose
#else
    #define MYTHICAL_POPEN popen
    #define MYTHICAL_PCLOSE pclose
#endif


namespace mythical::freyku {

enum class Backend {
    Claude,
    Local
};


class Language {
private:
    Backend backend = Backend::Claude;

    static bool commandExists(const std::string& command)
    {
#ifdef _WIN32
        const std::string test =
            "where " + command + " >nul 2>nul";
#else
        const std::string test =
            "command -v " + command + " >/dev/null 2>&1";
#endif

        return std::system(test.c_str()) == 0;
    }


    static bool tokenizerExists()
    {
        return std::filesystem::exists("freyku.py");
    }


    std::string runProcess(const std::string& command)
    {
        FILE* pipe = MYTHICAL_POPEN(command.c_str(), "r");

        if (!pipe) {
            return {};
        }

        std::string output;
        char buffer[4096];

        while (std::fgets(buffer, sizeof(buffer), pipe)) {
            output += buffer;
        }

        MYTHICAL_PCLOSE(pipe);

        return output;
    }


    std::string runClaude(const std::string& prompt)
    {
        /*
         * IMPORTANT:
         *
         * This is intentionally the ONLY place where the
         * Claude CLI invocation needs to be added.
         *
         * Do not hard-code API keys here.
         *
         * Once the exact officially-supported Claude CLI command
         * and flags are confirmed, this becomes roughly:
         *
         * return runProcess(
         *     OFFICIAL_CLAUDE_COMMAND + escapedPrompt
         * );
         *
         * `prompt` should be escaped safely before being sent to
         * a shell process.
         */

        (void)prompt;

        return {};
    }


    std::string runLocal(const std::string& prompt)
    {
        if (!tokenizerExists()) {
            return
                "Freyku local mode unavailable: "
                "freyku.py was not found.";
        }

        /*
         * freyku.py belongs to the LOCAL path.
         *
         * The normal Claude backend deliberately ignores it.
         *
         * Eventually this can invoke:
         *
         *   freyku.py encode <input>
         *
         * and read the generated tokens back into C++.
         */

        (void)prompt;

        return
            "Freyku local tokenizer is available, "
            "but local inference is not configured yet.";
    }


public:
    Language()
    {
        std::cout
            << "Mythical AI\n"
            << "Initialising Freyku...\n";

        /*
         * Replace `claude` only if the officially documented
         * executable name for your installation differs.
         */
        if (commandExists("claude")) {
            backend = Backend::Claude;

            std::cout
                << "Backend: Claude\n"
                << "Local tokenizer: Standby\n";
        }
        else {
            backend = Backend::Local;

            std::cout
                << "Claude unavailable.\n"
                << "Backend: Freyku Local\n";
        }
    }


    void useLowEndMode()
    {
        backend = Backend::Local;

        std::cout
            << "Freyku low-end mode enabled.\n";
    }


    void useClaudeMode()
    {
        backend = Backend::Claude;

        std::cout
            << "Freyku Claude mode enabled.\n";
    }


    std::string generate(const std::string& prompt)
    {
        if (prompt.empty()) {
            return "Please enter a message.";
        }

        if (backend == Backend::Claude) {

            const std::string response =
                runClaude(prompt);

            if (!response.empty()) {
                return response;
            }

            std::cerr
                << "Claude did not return a response.\n"
                << "Switching to Freyku local mode.\n";

            backend = Backend::Local;
        }

        return runLocal(prompt);
    }


    Backend currentBackend() const
    {
        return backend;
    }
};

} // namespace mythical::freyku


int main()
{
    mythical::freyku::Language freyku;

    std::cout
        << "\nCommands:\n"
        << "/lowend  - use Freyku local mode\n"
        << "/claude  - use Claude mode\n"
        << "/exit    - close Mythical\n\n";

    while (true) {

        std::cout << "You > ";

        std::string prompt;
        std::getline(std::cin, prompt);

        if (prompt == "/exit") {
            break;
        }

        if (prompt == "/lowend") {
            freyku.useLowEndMode();
            continue;
        }

        if (prompt == "/claude") {
            freyku.useClaudeMode();
            continue;
        }

        std::cout
            << "\nFreyku > "
            << freyku.generate(prompt)
            << "\n\n";
    }

    return 0;
}
