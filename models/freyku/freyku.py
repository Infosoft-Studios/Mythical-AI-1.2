#!/usr/bin/env python3

"""
Mythical AI - Freyku

Freyku Python launcher.

Normal mode:
    freyku.py
        -> C++ language backend
        -> Claude backend

Fallback mode:
    freyku.py
        -> lightweight local response system

The real tokenizer is implemented in tokenizer.cpp.
"""

import os
import platform
import subprocess
import sys
from pathlib import Path


# ============================================================
# CONFIGURATION
# ============================================================

MODEL_NAME = "Freyku"
MYTHICAL_VERSION = "1.2"

BASE_DIR = Path(__file__).resolve().parent

IS_WINDOWS = platform.system() == "Windows"

BACKEND_NAMES = (
    ["freyku.exe", "language.exe"]
    if IS_WINDOWS
    else ["freyku", "language"]
)


# ============================================================
# FIND C++ BACKEND
# ============================================================

def find_backend():
    """
    Search for the compiled C++ Freyku backend.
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
# RUN C++ FREYKU
# ============================================================

def launch_cpp_backend(backend):
    """
    Launch the compiled Freyku C++ application.

    stdin/stdout remain attached to the terminal so the
    C++ program can provide the actual interactive chat.
    """

    print(f"[{MODEL_NAME}] Starting C++ language backend...")
    print(f"[{MODEL_NAME}] {backend}")
    print()

    try:

        result = subprocess.run(
            [str(backend)],
            cwd=str(BASE_DIR),
            check=False,
        )

        return result.returncode

    except KeyboardInterrupt:

        print(
            f"\n[{MODEL_NAME}] Backend interrupted."
        )

        return 130

    except OSError as error:

        print(
            f"[{MODEL_NAME}] Could not start backend:"
        )

        print(error)

        return 1


# ============================================================
# LIGHTWEIGHT FALLBACK
# ============================================================

class LightweightFreyku:

    def __init__(self):

        self.history = []

    def generate(self, prompt):

        prompt = prompt.strip()

        if not prompt:
            return "Please enter a message."

        self.history.append(
            {
                "role": "user",
                "content": prompt,
            }
        )

        lower = prompt.lower()

        # --------------------------------------------
        # Basic utility responses
        # --------------------------------------------

        if lower in {
            "hello",
            "hi",
            "hey",
            "yo",
        }:

            response = (
                "Hey! Freyku is running in lightweight mode."
            )

        elif lower in {
            "who are you",
            "who are you?",
        }:

            response = (
                "I'm Freyku, part of the Mythical AI model family. "
                "The main C++ language backend isn't currently "
                "available, so I'm running in lightweight mode."
            )

        elif "version" in lower:

            response = (
                f"Mythical AI {MYTHICAL_VERSION} - "
                f"{MODEL_NAME} lightweight mode."
            )

        elif lower == "/status":

            response = (
                "Backend: Lightweight Python\n"
                "C++ backend: Unavailable\n"
                "Tokenizer: C++ tokenizer.cpp"
            )

        else:

            response = (
                "Freyku's main language backend is currently "
                "unavailable. Lightweight mode cannot perform "
                "full AI inference yet.\n\n"
                f"Your message was: {prompt}"
            )

        self.history.append(
            {
                "role": "assistant",
                "content": response,
            }
        )

        return response


# ============================================================
# FALLBACK TERMINAL CHAT
# ============================================================

def lightweight_chat():

    freyku = LightweightFreyku()

    print()
    print("Mythical AI")
    print(f"Model: {MODEL_NAME}")
    print("Mode: Lightweight")
    print()

    print("Commands:")
    print("  /status   Show backend status")
    print("  /clear    Clear conversation")
    print("  /retry    Search for C++ backend again")
    print("  /exit     Exit Freyku")
    print()

    while True:

        try:

            prompt = input("You > ").strip()

        except (EOFError, KeyboardInterrupt):

            print()
            break

        if not prompt:
            continue

        if prompt.lower() in {
            "/exit",
            "/quit",
            "exit",
            "quit",
        }:

            break

        if prompt.lower() == "/clear":

            freyku.history.clear()

            print(
                "\nFreyku > Conversation cleared.\n"
            )

            continue

        if prompt.lower() == "/retry":

            backend = find_backend()

            if backend:

                print(
                    "\nFreyku > C++ backend found. "
                    "Switching to the full backend...\n"
                )

                launch_cpp_backend(backend)

                return

            print(
                "\nFreyku > C++ backend is still unavailable.\n"
            )

            continue

        response = freyku.generate(prompt)

        print()
        print(f"Freyku > {response}")
        print()


# ============================================================
# STARTUP
# ============================================================

def main():

    print("=" * 48)
    print("             MYTHICAL AI")
    print("=" * 48)

    print()
    print(f"Model: {MODEL_NAME}")
    print(f"Mythical Version: {MYTHICAL_VERSION}")
    print()

    # --------------------------------------------------------
    # Development override
    # --------------------------------------------------------

    force_lightweight = (
        "--low-end" in sys.argv
        or "--lightweight" in sys.argv
    )

    if force_lightweight:

        print(
            "[Freyku] Low-end mode requested."
        )

        lightweight_chat()

        return

    # --------------------------------------------------------
    # Look for compiled C++ Freyku
    # --------------------------------------------------------

    backend = find_backend()

    if backend:

        print(
            "[Freyku] C++ language backend found."
        )

        exit_code = launch_cpp_backend(backend)

        # Clean exit means the C++ application finished normally.
        if exit_code == 0:
            return

        print()
        print(
            "[Freyku] Main backend stopped unexpectedly."
        )

    else:

        print(
            "[Freyku] C++ language backend was not found."
        )

    # --------------------------------------------------------
    # Fall back instead of killing Mythical
    # --------------------------------------------------------

    print(
        "[Freyku] Switching to lightweight mode..."
    )

    lightweight_chat()


# ============================================================
# ENTRY POINT
# ============================================================

if __name__ == "__main__":
    main()
