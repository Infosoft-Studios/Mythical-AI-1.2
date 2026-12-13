// ============================================================================
// Mythical AI
// MythicalAI.cpp
//
// Windows application launcher.
//
// Startup:
//
// MythicalAI.exe
//      |
//      +--> mythicalbrg.exe --server
//      |
//      +--> wait for localhost:17841
//      |
//      +--> open http://127.0.0.1:17841
//
// ============================================================================

#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <shellapi.h>
#include <winsock2.h>
#include <ws2tcpip.h>

#include <filesystem>
#include <string>
#include <vector>

#pragma comment(lib, "Ws2_32.lib")
#pragma comment(lib, "Shell32.lib")
#pragma comment(lib, "User32.lib")


namespace fs = std::filesystem;


// ============================================================================
// MYTHICAL CONFIG
// ============================================================================

namespace Mythical
{
    constexpr const char* NAME =
        "Mythical AI";

    constexpr const char* VERSION =
        "1.2";

    constexpr const char* HOST =
        "127.0.0.1";

    constexpr unsigned short PORT =
        17841;

    constexpr const char* INTERFACE_URL =
        "http://127.0.0.1:17841";
}


// ============================================================================
// ERROR
// ============================================================================

void showError(
    const std::string& message
)
{
    MessageBoxA(
        nullptr,
        message.c_str(),
        Mythical::NAME,
        MB_OK |
        MB_ICONERROR |
        MB_SETFOREGROUND
    );
}


// ============================================================================
// APPLICATION DIRECTORY
// ============================================================================

fs::path getApplicationDirectory()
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


// ============================================================================
// TEST BRIDGE CONNECTION
// ============================================================================

bool bridgeAvailable()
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


    SOCKET socketHandle =
        socket(
            AF_INET,
            SOCK_STREAM,
            IPPROTO_TCP
        );


    if (
        socketHandle ==
        INVALID_SOCKET
    )
    {
        WSACleanup();

        return false;
    }


    sockaddr_in address{};

    address.sin_family =
        AF_INET;

    address.sin_port =
        htons(
            Mythical::PORT
        );


    if (
        inet_pton(
            AF_INET,
            Mythical::HOST,
            &address.sin_addr
        )
        != 1
    )
    {
        closesocket(
            socketHandle
        );

        WSACleanup();

        return false;
    }


    const bool connected =
        connect(
            socketHandle,
            reinterpret_cast<sockaddr*>(
                &address
            ),
            sizeof(address)
        )
        != SOCKET_ERROR;


    closesocket(
        socketHandle
    );


    WSACleanup();


    return connected;
}


// ============================================================================
// START GLOBAL CONNECTOR
// ============================================================================

bool startBridge(
    const fs::path& bridge,
    const fs::path& workingDirectory
)
{
    // If Mythical is already running,
    // don't start another bridge.

    if (bridgeAvailable())
    {
        return true;
    }


    const std::string bridgeString =
        bridge.string();


    std::string commandLine =
        "\""
        + bridgeString
        + "\" --server";


    // CreateProcess may modify its command-line buffer,
    // so this MUST be writable.

    std::vector<char> commandBuffer(
        commandLine.begin(),
        commandLine.end()
    );


    commandBuffer.push_back(
        '\0'
    );


    STARTUPINFOA startup{};

    startup.cb =
        sizeof(startup);


    // Start hidden.

    startup.dwFlags =
        STARTF_USESHOWWINDOW;

    startup.wShowWindow =
        SW_HIDE;


    PROCESS_INFORMATION process{};


    const std::string directory =
        workingDirectory.string();


    const BOOL created =
        CreateProcessA(
            bridgeString.c_str(),
            commandBuffer.data(),
            nullptr,
            nullptr,

            // No handle inheritance.
            FALSE,

            CREATE_NO_WINDOW,

            nullptr,

            directory.c_str(),

            &startup,
            &process
        );


    if (!created)
    {
        return false;
    }


    // Launcher does not need these handles once the
    // process has successfully started.

    CloseHandle(
        process.hThread
    );


    CloseHandle(
        process.hProcess
    );


    return true;
}


// ============================================================================
// WAIT FOR BRIDGE
// ============================================================================

bool waitForBridge()
{
    // Wait up to roughly ten seconds.

    constexpr int attempts =
        100;


    constexpr DWORD delay =
        100;


    for (
        int attempt = 0;
        attempt < attempts;
        ++attempt
    )
    {
        if (bridgeAvailable())
        {
            return true;
        }


        Sleep(
            delay
        );
    }


    return false;
}


// ============================================================================
// OPEN MYTHICAL INTERFACE
// ============================================================================

bool openInterface()
{
    const HINSTANCE result =
        ShellExecuteA(
            nullptr,

            "open",

            Mythical::INTERFACE_URL,

            nullptr,

            nullptr,

            SW_SHOWNORMAL
        );


    return
        reinterpret_cast<INT_PTR>(
            result
        )
        > 32;
}


// ============================================================================
// MAIN
// ============================================================================

int WINAPI WinMain(
    HINSTANCE,
    HINSTANCE,
    LPSTR,
    int
)
{
    // ========================================================================
    // INSTALL LOCATION
    // ========================================================================

    const fs::path root =
        getApplicationDirectory();


    if (root.empty())
    {
        showError(
            "Mythical AI could not determine "
            "its installation directory."
        );


        return 1;
    }


    // ========================================================================
    // GLOBAL CONNECTOR
    // ========================================================================

    const fs::path bridge =
        root /
        "mythicalbrg.exe";


    if (!fs::exists(bridge))
    {
        showError(
            "Mythical AI could not find its "
            "global connector.\n\n"

            "Missing file:\n"
            + bridge.string()
            + "\n\n"

            "Please reinstall Mythical AI."
        );


        return 2;
    }


    // ========================================================================
    // INTERFACE FILE
    //
    // We still validate that it exists because the bridge/interface
    // architecture depends on the installed UI.
    // ========================================================================

    const fs::path interfaceFile =
        root /
        "interface" /
        "interface.html";


    if (!fs::exists(interfaceFile))
    {
        showError(
            "Mythical AI could not find its interface.\n\n"

            "Missing file:\n"
            + interfaceFile.string()
            + "\n\n"

            "Please reinstall Mythical AI."
        );


        return 3;
    }


    // ========================================================================
    // START CONNECTOR
    // ========================================================================

    if (
        !startBridge(
            bridge,
            root
        )
    )
    {
        showError(
            "Mythical AI could not start "
            "the global connector."
        );


        return 4;
    }


    // ========================================================================
    // WAIT UNTIL SERVER ACCEPTS CONNECTIONS
    // ========================================================================

    if (!waitForBridge())
    {
        showError(
            "The Mythical global connector started, "
            "but did not become available.\n\n"

            "Try restarting Mythical AI."
        );


        return 5;
    }


    // ========================================================================
    // OPEN UI
    // ========================================================================

    if (!openInterface())
    {
        showError(
            "Mythical AI is running, but the "
            "interface could not be opened.\n\n"

            "Try opening:\n"

            "http://127.0.0.1:17841"
        );


        return 6;
    }


    return 0;
}