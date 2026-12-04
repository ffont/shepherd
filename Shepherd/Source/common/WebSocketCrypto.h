/*
  ==============================================================================

    WebSocketCrypto.h

    What Simple-WebSocket-Server needs of its crypto.hpp, without OpenSSL: the
    SHA-1 and base64 of the WebSocket handshake (the Sec-WebSocket-Accept
    header, RFC 6455). Include it before server_ws.hpp: it defines crypto.hpp's
    include guard, so crypto.hpp (and OpenSSL) is not included.

  ==============================================================================
*/

#pragma once

#ifdef SIMPLE_WEB_CRYPTO_HPP
 #error "Include WebSocketCrypto.h before server_ws.hpp (crypto.hpp was already included)"
#endif
#define SIMPLE_WEB_CRYPTO_HPP

#include <cstdint>
#include <string>

namespace SimpleWeb
{
    class Crypto
    {
    public:
        class Base64
        {
        public:
            static std::string encode (const std::string& input) noexcept
            {
                static const char* table = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
                std::string output;
                output.reserve (((input.size() + 2) / 3) * 4);
                size_t i = 0;
                for (; i + 2 < input.size(); i += 3)
                {
                    const uint32_t n = ((uint32_t) (uint8_t) input[i] << 16) | ((uint32_t) (uint8_t) input[i + 1] << 8)
                                     | (uint32_t) (uint8_t) input[i + 2];
                    output += table[(n >> 18) & 63];
                    output += table[(n >> 12) & 63];
                    output += table[(n >> 6) & 63];
                    output += table[n & 63];
                }
                if (i < input.size())
                {
                    const bool two = i + 1 < input.size();
                    const uint32_t n = ((uint32_t) (uint8_t) input[i] << 16) | (two ? (uint32_t) (uint8_t) input[i + 1] << 8 : 0u);
                    output += table[(n >> 18) & 63];
                    output += table[(n >> 12) & 63];
                    output += two ? table[(n >> 6) & 63] : '=';
                    output += '=';
                }
                return output;
            }
        };

        /** The SHA-1 digest (20 bytes) of the input. */
        static std::string sha1 (const std::string& input, std::size_t iterations = 1) noexcept
        {
            std::string digest = input;
            for (std::size_t n = 0; n < iterations; ++n)
                digest = sha1Once (digest);
            return digest;
        }

    private:
        static uint32_t rotate (uint32_t value, int bits) noexcept { return (value << bits) | (value >> (32 - bits)); }

        static std::string sha1Once (const std::string& input) noexcept
        {
            uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
            std::string message = input;
            const uint64_t bitLength = (uint64_t) input.size() * 8;
            message += (char) 0x80;
            while (message.size() % 64 != 56)
                message += (char) 0;
            for (int shift = 56; shift >= 0; shift -= 8)
                message += (char) ((bitLength >> shift) & 0xff);

            for (size_t chunk = 0; chunk < message.size(); chunk += 64)
            {
                uint32_t w[80];
                for (int i = 0; i < 16; ++i)
                    w[i] = ((uint32_t) (uint8_t) message[chunk + (size_t) i * 4] << 24)
                         | ((uint32_t) (uint8_t) message[chunk + (size_t) i * 4 + 1] << 16)
                         | ((uint32_t) (uint8_t) message[chunk + (size_t) i * 4 + 2] << 8)
                         | (uint32_t) (uint8_t) message[chunk + (size_t) i * 4 + 3];
                for (int i = 16; i < 80; ++i)
                    w[i] = rotate (w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

                uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
                for (int i = 0; i < 80; ++i)
                {
                    uint32_t f, k;
                    if (i < 20)      { f = (b & c) | (~b & d);           k = 0x5A827999; }
                    else if (i < 40) { f = b ^ c ^ d;                    k = 0x6ED9EBA1; }
                    else if (i < 60) { f = (b & c) | (b & d) | (c & d);  k = 0x8F1BBCDC; }
                    else             { f = b ^ c ^ d;                    k = 0xCA62C1D6; }
                    const uint32_t temp = rotate (a, 5) + f + e + k + w[i];
                    e = d;
                    d = c;
                    c = rotate (b, 30);
                    b = a;
                    a = temp;
                }
                h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
            }

            std::string digest;
            for (auto value : h)
                for (int shift = 24; shift >= 0; shift -= 8)
                    digest += (char) ((value >> shift) & 0xff);
            return digest;
        }
    };
}
