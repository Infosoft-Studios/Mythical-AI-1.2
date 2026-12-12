// MythicalAI.cpp
//
// Mythical AI - Windows Launcher
// Infosoft
//
// Responsibilities:
//   1. Find the Mythical AI installation directory.
//   2. Verify mythicalbrg.exe exists.
//   3. Verify interface/interface.html exists.
//   4. Start the Mythical global bridge.
//   5. Open the Mythical AI interface.
//
// This is the executable users launch after installation.

#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <shellapi.h>

#include <filesystem>
#include <string>

namespace fs = std::filesystem;


// ============================================================
// APP INFORMATION
// ============================================================

namespace Mythical
{
    constexpr const char* NAME =
        "Mythical AI";

    constexpr const char* VERSION =
        "1.2";
}


// ============================================================
// ERROR DIALOG
// ============================================================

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


// ============================================================
// GET INSTALLATION DIRECTORY
// ============================================================

fs::path getApplicationDirectory()
{
    char path[MAX_PATH]{};

    const DWORD length =
        GetModuleFileNameA(
            nullptr,
            path,
            MAX_PATH
        );


    if (
        length == 0 ||
        length == MAX_PATH
    )
    {
        return {};
    }


    return fs::path(path)
        .parent_path();
}


// ============================================================
// START MYTHICAL BRIDGE
// ============================================================

bool startBridge(
    const fs::path& bridge,
    const fs::path& workingDirectory
)
{
    SHELLEXECUTEINFOA info{};

    info.cbSize =
        sizeof(info);

    info.fMask =
        SEE_MASK_NOCLOSEPROCESS;

    info.hwnd =
        nullptr;

    info.lpVerb =
        "open";

    const std::string bridgeString =
        bridge.string();

    const std::string workingString =
        workingDirectory.string();


    info.lpFile =
        bridgeString.c_str();

    info.lpDirectory =
        workingString.c_str();

    info.nShow =
        SW_HIDE;


    if (!ShellExecuteExA(&info))
    {
        return false;
    }


    // We only need to launch the bridge.
    // MythicalAI.exe does not need to wait for it to finish.

    if (info.hProcess)
    {
        CloseHandle(
            info.hProcess
        );
    }


    return true;
}


// ============================================================
// OPEN INTERFACE
// ============================================================

bool openInterface(
    const fs::path& interfaceFile,
    const fs::path& workingDirectory
)
{
    const std::string interfaceString =
        interfaceFile.string();

    const std::string workingString =
        workingDirectory.string();


    const HINSTANCE result =
        ShellExecuteA(
            nullptr,
            "open",
            interfaceString.c_str(),
            nullptr,
            workingString.c_str(),
            SW_SHOWNORMAL
        );


    return
        reinterpret_cast<INT_PTR>(result)
        > 32;
}


// ============================================================
// WINDOWS ENTRY POINT
// ============================================================

int WINAPI WinMain(
    HINSTANCE,
    HINSTANCE,
    LPSTR,
    int
)
{
    // --------------------------------------------------------
    // FIND INSTALL DIRECTORY
    // --------------------------------------------------------

    const fs::path root =
        getApplicationDirectory();


    if (root.empty())
    {
        showError(
            "Mythical AI could not determine its "
            "installation directory."
        );

        return 1;
    }


    // --------------------------------------------------------
    // PATHS
    // --------------------------------------------------------

    const fs::path bridge =
        root /
        "mythicalbrg.exe";


    const fs::path interfaceFile =
        root /
        "interface" /
        "interface.html";


    // --------------------------------------------------------
    // VERIFY GLOBAL BRIDGE
    // --------------------------------------------------------

    if (!fs::exists(bridge))
    {
        showError(
            "Mythical AI could not find mythicalbrg.exe.\n\n"
            "Expected:\n"
            + bridge.string()
            + "\n\nPlease reinstall Mythical AI."
        );

        return 2;
    }


    // --------------------------------------------------------
    // VERIFY INTERFACE
    // --------------------------------------------------------

    if (!fs::exists(interfaceFile))
    {
        showError(
            "Mythical AI could not find its interface.\n\n"
            "Expected:\n"
            + interfaceFile.string()
            + "\n\nPlease reinstall Mythical AI."
        );

        return 3;
    }


    // --------------------------------------------------------
    // START GLOBAL BRIDGE
    // --------------------------------------------------------

    if (!startBridge(
        bridge,
        root
    ))
    {
        showError(
            "Mythical AI could not start its global bridge."
        );

        return 4;
    }


    // Give the bridge a very short moment to initialise.

    Sleep(350);


    // --------------------------------------------------------
    // OPEN INTERFACE
    // --------------------------------------------------------

    if (!openInterface(
        interfaceFile,
        root
    ))
    {
        showError(
            "Mythical AI started, but its interface "
            "could not be opened."
        );

        return 5;
    }


    return 0;
}
