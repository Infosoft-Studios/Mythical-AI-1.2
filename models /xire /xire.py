#!/usr/bin/env python3

"""
Mythical AI - Xire
==================

Xire is a model in the Mythical AI family.

Architecture:

    Mythical AI
        |
        v
       Xire
        |
        +---- Full mode ------> C++ language backend
        |                           |
        |                           v
        |                     Claude Opus 5.5
        |
        +---- Lightweight ----> Python fallback

xire.py acts as:
    1. Xire launcher
    2. Terminal chat interface
    3. Lightweight fallback

The main intelligence backend belongs in language.cpp.
The tokenizer belongs in tokenizer.cpp.
"""

import platform
import subprocess
import sys
from pathlib import Path


# ============================================================
# XIRE CONFIGURATION
# ============================================================

MODEL_NAME = "Xire"

# This identifies which Claude model the eventual C++ backend
# should request.
CLAUDE_MODEL = "claude-opus-5-5"

MYTHICAL_VERSION = "1.2"

BASE_DIR = Path(__file__).resolve().parent

IS_WINDOWS = platform.system() == "Windows"


# ============================================================
# POSSIBLE C++ BACKEND EXECUTABLES
# ============================================================

if IS_WINDOWS:

    BACKEND_NAMES = [
        "xire.exe",
        "language.exe",
    ]

else:

    BACKEND_NAMES = [
        "xire",
        "language",
    ]


# ============================================================
# FIND XIRE C++ BACKEND
# ============================================================

def find_backend():
    """
    Search for Xire's compiled C++ language backend.
    """

    locations = [

        BASE_DIR,

        BASE_DIR / "build",

        BASE_DIR / "bin",

        BASE_DIR.parent / "build",

        BASE_DIR.parent / "bin",

    ]

    for directory in locations:

        for backend_name in BACKEND_NAMES:

            candidate = directory / backend_name

            if candidate.is_file():

                return candidate

    return None


# ============================================================
# START XIRE C++ BACKEND
# ============================================================

def launch_cpp_backend(backend):
    """
    Launch Xire's compiled C++ backend.

    The C++ process keeps direct control of stdin/stdout
    so that language.cpp can handle the full conversation.
    """

    print()
    print("[Xire] Initialising full intelligence...")
    print(f"[Xire] Backend: {backend}")
    print(f"[Xire] Target model: {CLAUDE_MODEL}")
    print()

    try:

        process = subprocess.run(
            [str(backend)],
            cwd=str(BASE_DIR),
            check=False,
        )

        return process.returncode

    except KeyboardInterrupt:

        print()
        print("[Xire] Backend interrupted.")

        return 130

    except OSError as error:

        print()
        print("[Xire] Failed to start C++ backend.")
        print(f"[Xire] {error}")

        return 1


# ============================================================
# XIRE LIGHTWEIGHT MODE
# ============================================================

class LightweightXire:

    def __init__(self):

        self.history = []

    def remember(self, role, content):

        self.history.append(
            {
                "role": role,
                "content": content,
            }
        )

    def clear(self):

        self.history.clear()

    def generate(self, prompt):

        prompt = prompt.strip()

        if not prompt:

            return "Please enter a message."

        self.remember(
            "user",
            prompt,
        )

        lower = prompt.lower()


        # ====================================================
        # GREETINGS
        # ====================================================

        if lower in {
            "hello",
            "hi",
            "hey",
            "yo",
        }:

            response = (
                "Hey! I'm Xire. "
                "I'm currently running in lightweight mode."
            )


        # ====================================================
        # IDENTITY
        # ====================================================

        elif lower in {
            "who are you",
            "who are you?",
            "what are you",
            "what are you?",
        }:

            response = (
                "I'm Xire, part of the Mythical AI model family. "
                "My full backend is configured to use "
                "Claude Opus 5.5 when the C++ language backend "
                "and Claude connection are available."
            )


        # ====================================================
        # MODEL
        # ====================================================

        elif "model" in lower:

            response = (
                "Xire full backend target: "
                f"{CLAUDE_MODEL}\n"
                "Current backend: Lightweight Python"
            )


        # ====================================================
        # VERSION
        # ====================================================

        elif "version" in lower:

            response = (
                f"Mythical AI {MYTHICAL_VERSION}\n"
                f"Model: {MODEL_NAME}"
            )


        # ====================================================
        # STATUS
        # ====================================================

        elif lower == "/status":

            response = (
                "Model: Xire\n"
                "Backend: Lightweight Python\n"
                f"Full backend target: {CLAUDE_MODEL}\n"
                "C++ backend: Unavailable"
            )


        # ====================================================
        # FALLBACK
        # ====================================================

        else:

            response = (
                "Xire's full intelligence backend isn't "
                "currently running.\n\n"
                "Lightweight mode keeps Xire available, "
                "but it does not perform Claude inference.\n\n"
                f"Received: {prompt}"
            )


        self.remember(
            "assistant",
            response,
        )

        return response


# ============================================================
# TERMINAL CHAT
# ============================================================

def lightweight_chat():

    xire = LightweightXire()

    print()
    print("=" * 52)
    print("                    XIRE")
    print("=" * 52)

    print()

    print("Mythical AI")
    print("Model: Xire")
    print("Mode: Lightweight")

    print()

    print("Commands:")

    print("  /status   Show Xire status")
    print("  /clear    Clear conversation")
    print("  /retry    Retry C++ backend")
    print("  /exit     Exit Xire")

    print()


    while True:

        try:

            prompt = input("You > ").strip()

        except EOFError:

            print()
            break

        except KeyboardInterrupt:

            print()
            break


        if not prompt:

            continue


        # ====================================================
        # EXIT
        # ====================================================

        if prompt.lower() in {
            "/exit",
            "/quit",
            "exit",
            "quit",
        }:

            print()
            print("Xire > Shutting down.")

            break


        # ====================================================
        # CLEAR
        # ====================================================

        if prompt.lower() == "/clear":

            xire.clear()

            print()
            print(
                "Xire > Conversation cleared."
            )
            print()

            continue


        # ====================================================
        # RETRY FULL BACKEND
        # ====================================================

        if prompt.lower() == "/retry":

            print()
            print(
                "Xire > Looking for the C++ backend..."
            )

            backend = find_backend()

            if backend:

                print(
                    "Xire > Backend found."
                )

                print(
                    "Xire > Switching to full mode..."
                )

                launch_cpp_backend(
                    backend
                )

                return

            print(
                "Xire > C++ backend is still unavailable."
            )

            print()

            continue


        # ====================================================
        # GENERATE
        # ====================================================

        response = xire.generate(
            prompt
        )

        print()
        print(
            f"Xire > {response}"
        )
        print()


# ============================================================
# XIRE INITIALISATION
# ============================================================

def initialise_xire():

    print()
    print("=" * 52)
    print("                  MYTHICAL AI")
    print("=" * 52)

    print()

    print(
        f"Initialising {MODEL_NAME}..."
    )

    print(
        f"Target intelligence: {CLAUDE_MODEL}"
    )

    print()


    # ========================================================
    # FORCE LIGHTWEIGHT MODE
    # ========================================================

    force_lightweight = (

        "--low-end" in sys.argv

        or

        "--lightweight" in sys.argv

    )


    if force_lightweight:

        print(
            "[Xire] Low-end mode requested."
        )

        lightweight_chat()

        return


    # ========================================================
    # FIND C++ BACKEND
    # ========================================================

    backend = find_backend()


    if backend:

        print(
            "[Xire] C++ language backend found."
        )

        exit_code = launch_cpp_backend(
            backend
        )


        if exit_code == 0:

            return


        print()

        print(
            "[Xire] Full backend stopped unexpectedly."
        )


    else:

        print(
            "[Xire] C++ language backend was not found."
        )


    # ========================================================
    # FALLBACK
    # ========================================================

    print(
        "[Xire] Switching to lightweight mode..."
    )

    lightweight_chat()


# ============================================================
# MAIN
# ============================================================

def main():

    initialise_xire()


# ============================================================
# ENTRY POINT
# ============================================================

if __name__ == "__main__":

    main()
