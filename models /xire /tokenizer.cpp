// tokenizer.cpp
// Mythical AI - Xire Tokenizer
//
// Lightweight UTF-8 byte tokenizer.
//
// Capabilities:
//   Text   -> Token IDs
//   Tokens -> Text
//   Text   -> Binary
//   Binary -> Text
//
// This is Xire's own lightweight tokenizer.
// It is NOT Claude's internal tokenizer.

#include <bitset>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace mythical::xire {

class Tokenizer
{
public:

    // ========================================================
    // TEXT -> TOKENS
    // ========================================================

    static std::vector<std::uint8_t> encode(
        const std::string& text
    )
    {
        std::vector<std::uint8_t> tokens;

        tokens.reserve(text.size());

        for (unsigned char character : text)
        {
            tokens.push_back(
                static_cast<std::uint8_t>(character)
            );
        }

        return tokens;
    }


    // ========================================================
    // TOKENS -> TEXT
    // ========================================================

    static std::string decode(
        const std::vector<std::uint8_t>& tokens
    )
    {
        std::string text;

        text.reserve(tokens.size());

        for (std::uint8_t token : tokens)
        {
            text.push_back(
                static_cast<char>(token)
            );
        }

        return text;
    }


    // ========================================================
    // TOKENS -> READABLE NUMBER STRING
    //
    // Example:
    //
    // Xire
    //
    // ->
    //
    // 88 105 114 101
    // ========================================================

    static std::string tokensToString(
        const std::vector<std::uint8_t>& tokens
    )
    {
        std::ostringstream output;

        for (std::size_t i = 0; i < tokens.size(); ++i)
        {
            if (i > 0)
            {
                output << ' ';
            }

            output << static_cast<int>(
                tokens[i]
            );
        }

        return output.str();
    }


    // ========================================================
    // NUMBER STRING -> TOKENS
    // ========================================================

    static std::vector<std::uint8_t> stringToTokens(
        const std::string& input
    )
    {
        std::istringstream stream(input);

        std::vector<std::uint8_t> tokens;

        int value;

        while (stream >> value)
        {
            if (value < 0 || value > 255)
            {
                throw std::runtime_error(
                    "Xire tokenizer: token must be between 0 and 255."
                );
            }

            tokens.push_back(
                static_cast<std::uint8_t>(value)
            );
        }

        return tokens;
    }


    // ========================================================
    // TEXT -> BINARY
    //
    // Example:
    //
    // Hi
    //
    // ->
    //
    // 01001000 01101001
    // ========================================================

    static std::string toBinary(
        const std::string& text
    )
    {
        const auto tokens =
            encode(text);

        std::ostringstream output;

        for (std::size_t i = 0; i < tokens.size(); ++i)
        {
            if (i > 0)
            {
                output << ' ';
            }

            output << std::bitset<8>(
                tokens[i]
            );
        }

        return output.str();
    }


    // ========================================================
    // BINARY -> TEXT
    // ========================================================

    static std::string fromBinary(
        const std::string& binary
    )
    {
        std::istringstream input(
            binary
        );

        std::vector<std::uint8_t> tokens;

        std::string byte;

        while (input >> byte)
        {
            if (byte.length() != 8)
            {
                throw std::runtime_error(
                    "Xire tokenizer: binary token must contain exactly 8 bits."
                );
            }


            for (char bit : byte)
            {
                if (bit != '0' && bit != '1')
                {
                    throw std::runtime_error(
                        "Xire tokenizer: binary data contains an invalid character."
                    );
                }
            }


            const unsigned long value =
                std::bitset<8>(
                    byte
                ).to_ulong();


            tokens.push_back(
                static_cast<std::uint8_t>(
                    value
                )
            );
        }


        return decode(
            tokens
        );
    }


    // ========================================================
    // TOKEN COUNT
    //
    // IMPORTANT:
    // This counts XIRE byte tokens.
    // It is NOT a Claude token count.
    // ========================================================

    static std::size_t count(
        const std::string& text
    )
    {
        return encode(text).size();
    }
};

} // namespace mythical::xire



// ============================================================
// TEST PROGRAM
// ============================================================

int main()
{
    using mythical::xire::Tokenizer;


    std::cout
        << "========================================\n"
        << "             MYTHICAL AI\n"
        << "========================================\n\n"

        << "Model: Xire\n"
        << "Component: Tokenizer\n\n";


    std::cout
        << "Enter text: ";


    std::string input;

    std::getline(
        std::cin,
        input
    );


    // ========================================================
    // ENCODE
    // ========================================================

    const auto tokens =
        Tokenizer::encode(
            input
        );


    std::cout
        << "\nTokens:\n"
        << Tokenizer::tokensToString(
            tokens
        )
        << "\n";


    // ========================================================
    // TOKEN COUNT
    // ========================================================

    std::cout
        << "\nXire Token Count:\n"
        << Tokenizer::count(
            input
        )
        << "\n";


    // ========================================================
    // BINARY
    // ========================================================

    const std::string binary =
        Tokenizer::toBinary(
            input
        );


    std::cout
        << "\nBinary:\n"
        << binary
        << "\n";


    // ========================================================
    // DECODE TOKENS
    // ========================================================

    const std::string decoded =
        Tokenizer::decode(
            tokens
        );


    std::cout
        << "\nDecoded Tokens:\n"
        << decoded
        << "\n";


    // ========================================================
    // DECODE BINARY
    // ========================================================

    try
    {
        const std::string binaryDecoded =
            Tokenizer::fromBinary(
                binary
            );


        std::cout
            << "\nDecoded Binary:\n"
            << binaryDecoded
            << "\n";
    }

    catch (const std::exception& error)
    {
        std::cerr
            << "\nXire Tokenizer Error:\n"
            << error.what()
            << "\n";

        return 1;
    }


    return 0;
}
