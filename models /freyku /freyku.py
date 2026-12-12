import os
import anthropic

MODEL_NAME = "claude-opus-5-5"

SYSTEM_PROMPT = """
You are Freyku, an AI model in the Mythical AI family.

You specialise in programming, software engineering, debugging,
game development, technical reasoning, and complex problem solving.

Be precise, practical, and direct.
"""

api_key = os.getenv("ANTHROPIC_API_KEY")

if not api_key:
    raise RuntimeError(
        "ANTHROPIC_API_KEY is not configured. "
        "Freyku requires authorised Claude access."
    )

client = anthropic.Anthropic(api_key=api_key)


def ask_freyku(prompt: str) -> str:
    response = client.messages.create(
        model=MODEL_NAME,
        max_tokens=4096,
        system=SYSTEM_PROMPT,
        messages=[
            {
                "role": "user",
                "content": prompt,
            }
        ],
    )

    return response.content[0].text


def main():
    print("Mythical AI")
    print("Model: Freyku")
    print("Type 'exit' to quit.\n")

    while True:
        prompt = input("You > ").strip()

        if prompt.lower() in {"exit", "quit"}:
            break

        if not prompt:
            continue

        try:
            answer = ask_freyku(prompt)
            print(f"\nFreyku > {answer}\n")

        except Exception as error:
            print(f"\nFreyku error: {error}\n")


if __name__ == "__main__":
    main()
