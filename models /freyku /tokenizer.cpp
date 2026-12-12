// tokenizer.cpp
// Mythical AI - Freyku Tokenizer
//
// Lightweight UTF-8 byte tokenizer.
//
// Supports:
//   text -> token IDs
//   token IDs -> text
//   text -> binary
//   binary -> text

#include <bitset>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace mythical::freyku {

class Tokenizer {
public:

    // ============================================================
    // TEXT -> TOKENS
    // ============================================================

    static std::vector<std::uint8_t> encode(const std::string& text)
    {
        std::vector<std::uint8_t> tokens;
        tokens.reserve(text.size());

        for (unsigned char character : text) {
            tokens.push_back(
                static_cast<std::uint8_t>(character)
            );
        }

        return tokens;
    }


    // ============================================================
    // TOKENS -> TEXT
    // ============================================================

    static std::string decode(
        const std::vector<std::uint8_t>& tokens
    )
    {
        std::string text;
        text.reserve(tokens.size());

        for (std::uint8_t token : tokens) {
            text.push_back(
                static_cast<char>(token)
            );
        }

        return text;
    }


    // ============================================================
    // TOKENS -> INTEGER STRING
    //
    // Example:
    // Hello
    //
    // becomes:
    // 72 101 108 108 111
    // ============================================================

    static std::string tokensToString(
        const std::vector<std::uint8_t>& tokens
    )
    {
        std::ostringstream output;

        for (std::size_t i = 0; i < tokens.size(); ++i) {

            if (i > 0) {
                output << ' ';
            }

            output << static_cast<int>(tokens[i]);
        }

        return output.str();
    }


    // ============================================================
    // TEXT -> BINARY
    //
    // Example:
    //
    // Hi
    //
    // becomes:
    //
    // 01001000 01101001
    // ============================================================

    static std::string toBinary(const std::string& text)
    {
        const auto tokens = encode(text);

        std::ostringstream output;

        for (std::size_t i = 0; i < tokens.size(); ++i) {

            if (i > 0) {
                output << ' ';
            }

            output << std::bitset<8>(tokens[i]);
        }

        return output.str();
    }


    // ============================================================
    // BINARY -> TEXT
    // ============================================================

    static std::string fromBinary(const std::string& binary)
    {
        std::istringstream input(binary);

        std::vector<std::uint8_t> tokens;

        std::string byte;

        while (input >> byte) {

            if (byte.length() != 8) {
                throw std::runtime_error(
                    "Freyku tokenizer: binary token must contain 8 bits."
                );
            }

            for (char bit : byte) {

                if (bit != '0' && bit != '1') {
                    throw std::runtime_error(
                        "Freyku tokenizer: invalid binary data."
                    );
                }
            }

            const auto value =
                std::bitset<8>(byte).to_ulong();

            tokens.push_back(
                static_cast<std::uint8_t>(value)
            );
        }

        return decode(tokens);
    }
};

} // namespace mythical::freyku


// ================================================================
// TEST PROGRAM
// ================================================================

int main()
{
    using mythical::freyku::Tokenizer;

    std::cout
        << "Mythical AI\n"
        << "Freyku Tokenizer\n\n";

    std::cout << "Enter text: ";

    std::string input;
    std::getline(std::cin, input);

    // Text -> tokens

    const auto tokens =
        Tokenizer::encode(input);

    std::cout
        << "\nTokens:\n"
        << Tokenizer::tokensToString(tokens)
        << "\n";


    // Text -> binary

    const std::string binary =
        Tokenizer::toBinary(input);

    std::cout
        << "\nBinary:\n"
        << binary
        << "\n";


    // Tokens -> text

    const std::string decoded =
        Tokenizer::decode(tokens);

    std::cout
        << "\nDecoded from tokens:\n"
        << decoded
        << "\n";


    // Binary -> text

    try {

        const std::string binaryDecoded =
            Tokenizer::fromBinary(binary);

        std::cout
            << "\nDecoded from binary:\n"
            << binaryDecoded
            << "\n";

    }
    catch (const std::exception& error) {

        std::cerr
            << "\nTokenizer error: "
            << error.what()
            << "\n";

        return 1;
    }

    return 0;
}
