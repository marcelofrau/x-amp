#include "WinampSkin.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace XAmp::Core
{
namespace
{
constexpr std::size_t kMaxEntryUncompressedBytes = 8u * 1024u * 1024u;

[[nodiscard]] std::uint16_t ReadU16LE(const std::uint8_t* p) noexcept
{
    return static_cast<std::uint16_t>(p[0]) | (static_cast<std::uint16_t>(p[1]) << 8u);
}

[[nodiscard]] std::uint32_t ReadU32LE(const std::uint8_t* p) noexcept
{
    return static_cast<std::uint32_t>(p[0]) |
        (static_cast<std::uint32_t>(p[1]) << 8u) |
        (static_cast<std::uint32_t>(p[2]) << 16u) |
        (static_cast<std::uint32_t>(p[3]) << 24u);
}

[[nodiscard]] std::int32_t ReadI32LE(const std::uint8_t* p) noexcept
{
    return static_cast<std::int32_t>(ReadU32LE(p));
}

[[nodiscard]] std::string ToLowerAscii(std::string_view s)
{
    std::string out;
    out.reserve(s.size());
    for (char c : s)
    {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

[[nodiscard]] std::string_view BaseName(std::string_view path) noexcept
{
    const std::size_t slash = path.find_last_of("/\\");
    return (slash == std::string_view::npos) ? path : path.substr(slash + 1);
}

// ============================================================================
// RFC 1951 DEFLATE Inflate (Stored, Fixed Huffman, Dynamic Huffman)
// ============================================================================
struct BitReader
{
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    std::size_t bytePos = 0;
    std::uint32_t bitBuf = 0;
    int bitCount = 0;

    bool EnsureBits(int n) noexcept
    {
        while (bitCount < n)
        {
            if (bytePos >= size)
                return false;
            bitBuf |= static_cast<std::uint32_t>(data[bytePos++]) << bitCount;
            bitCount += 8;
        }
        return true;
    }

    bool ReadBits(int n, std::uint32_t& out) noexcept
    {
        if (n == 0)
        {
            out = 0;
            return true;
        }
        if (!EnsureBits(n))
            return false;
        out = bitBuf & ((1u << n) - 1u);
        bitBuf >>= n;
        bitCount -= n;
        return true;
    }

    void AlignToByte() noexcept
    {
        const int discard = bitCount & 7;
        bitBuf >>= discard;
        bitCount -= discard;
    }

    bool ReadBytes(std::uint8_t* dst, std::size_t len) noexcept
    {
        AlignToByte();
        std::size_t copied = 0;
        while (copied < len && bitCount >= 8)
        {
            dst[copied++] = static_cast<std::uint8_t>(bitBuf & 0xFFu);
            bitBuf >>= 8;
            bitCount -= 8;
        }
        const std::size_t rem = len - copied;
        if (bytePos + rem > size)
            return false;
        if (rem > 0)
        {
            std::memcpy(dst + copied, data + bytePos, rem);
            bytePos += rem;
        }
        return true;
    }
};

struct HuffmanTable
{
    static constexpr int kMaxBits = 15;
    std::array<int, kMaxBits + 1> count{};
    std::vector<int> symbols;

    bool Build(const int* lengths, int numSymbols)
    {
        count.fill(0);
        int total = 0;
        for (int i = 0; i < numSymbols; ++i)
        {
            const int len = lengths[i];
            if (len < 0 || len > kMaxBits)
                return false;
            if (len > 0)
            {
                ++count[len];
                ++total;
            }
        }
        if (total == 0)
        {
            symbols.clear();
            return true;
        }

        int left = 1;
        for (int len = 1; len <= kMaxBits; ++len)
        {
            left <<= 1;
            left -= count[len];
            if (left < 0)
                return false;
        }

        std::array<int, kMaxBits + 1> offsets{};
        for (int len = 1; len < kMaxBits; ++len)
        {
            offsets[len + 1] = offsets[len] + count[len];
        }

        symbols.assign(static_cast<std::size_t>(total), 0);
        for (int sym = 0; sym < numSymbols; ++sym)
        {
            const int len = lengths[sym];
            if (len > 0)
            {
                symbols[static_cast<std::size_t>(offsets[len]++)] = sym;
            }
        }
        return true;
    }

    bool Decode(BitReader& br, int& outSym) const noexcept
    {
        int code = 0;
        int first = 0;
        int index = 0;
        for (int len = 1; len <= kMaxBits; ++len)
        {
            std::uint32_t bit = 0;
            if (!br.ReadBits(1, bit))
                return false;
            code |= static_cast<int>(bit);
            const int c = count[len];
            if (code - c < first)
            {
                outSym = symbols[static_cast<std::size_t>(index + (code - first))];
                return true;
            }
            index += c;
            first = (first + c) << 1;
            code <<= 1;
        }
        return false;
    }
};

bool InflateRaw(std::span<const std::uint8_t> src, std::size_t expectedSize, std::vector<std::uint8_t>& out)
{
    if (expectedSize > kMaxEntryUncompressedBytes)
        return false;

    out.clear();
    out.reserve(expectedSize);

    BitReader br{ src.data(), src.size() };

    static constexpr std::array<int, 29> kLenBase = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static constexpr std::array<int, 29> kLenExtra = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static constexpr std::array<int, 30> kDistBase = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
    };
    static constexpr std::array<int, 30> kDistExtra = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };
    static constexpr std::array<int, 19> kCodeLenOrder = {
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
    };

    HuffmanTable fixedLitLen;
    HuffmanTable fixedDist;
    bool fixedBuilt = false;

    std::uint32_t bfinal = 0;
    do
    {
        std::uint32_t btype = 0;
        if (!br.ReadBits(1, bfinal) || !br.ReadBits(2, btype))
            return false;

        if (btype == 0)
        {
            std::uint8_t hdr[4]{};
            if (!br.ReadBytes(hdr, 4))
                return false;
            const std::uint16_t len = ReadU16LE(hdr);
            const std::uint16_t nlen = ReadU16LE(hdr + 2);
            if (static_cast<std::uint16_t>(~len) != nlen)
                return false;
            if (out.size() + len > kMaxEntryUncompressedBytes)
                return false;
            const std::size_t oldSize = out.size();
            out.resize(oldSize + len);
            if (len > 0 && !br.ReadBytes(out.data() + oldSize, len))
                return false;
        }
        else if (btype == 1 || btype == 2)
        {
            const HuffmanTable* litLenTbl = nullptr;
            const HuffmanTable* distTbl = nullptr;
            HuffmanTable dynLitLen;
            HuffmanTable dynDist;

            if (btype == 1)
            {
                if (!fixedBuilt)
                {
                    std::array<int, 288> ll{};
                    for (int i = 0; i <= 143; ++i) ll[i] = 8;
                    for (int i = 144; i <= 255; ++i) ll[i] = 9;
                    for (int i = 256; i <= 279; ++i) ll[i] = 7;
                    for (int i = 280; i <= 287; ++i) ll[i] = 8;
                    std::array<int, 32> dl{};
                    dl.fill(5);
                    if (!fixedLitLen.Build(ll.data(), static_cast<int>(ll.size())) ||
                        !fixedDist.Build(dl.data(), static_cast<int>(dl.size())))
                        return false;
                    fixedBuilt = true;
                }
                litLenTbl = &fixedLitLen;
                distTbl = &fixedDist;
            }
            else
            {
                std::uint32_t hlit = 0;
                std::uint32_t hdist = 0;
                std::uint32_t hclen = 0;
                if (!br.ReadBits(5, hlit) || !br.ReadBits(5, hdist) || !br.ReadBits(4, hclen))
                    return false;
                const int numLitLen = static_cast<int>(hlit) + 257;
                const int numDist = static_cast<int>(hdist) + 1;
                const int numCodeLen = static_cast<int>(hclen) + 4;
                if (numLitLen > 286 || numDist > 30)
                    return false;

                std::array<int, 19> codeLens{};
                for (int i = 0; i < numCodeLen; ++i)
                {
                    std::uint32_t v = 0;
                    if (!br.ReadBits(3, v))
                        return false;
                    codeLens[kCodeLenOrder[i]] = static_cast<int>(v);
                }

                HuffmanTable codeLenTbl;
                if (!codeLenTbl.Build(codeLens.data(), 19))
                    return false;

                std::vector<int> lengths(static_cast<std::size_t>(numLitLen + numDist), 0);
                int idx = 0;
                while (idx < numLitLen + numDist)
                {
                    int sym = 0;
                    if (!codeLenTbl.Decode(br, sym))
                        return false;
                    if (sym < 16)
                    {
                        lengths[static_cast<std::size_t>(idx++)] = sym;
                    }
                    else
                    {
                        int repeat = 0;
                        int val = 0;
                        std::uint32_t extra = 0;
                        if (sym == 16)
                        {
                            if (idx == 0 || !br.ReadBits(2, extra))
                                return false;
                            val = lengths[static_cast<std::size_t>(idx - 1)];
                            repeat = 3 + static_cast<int>(extra);
                        }
                        else if (sym == 17)
                        {
                            if (!br.ReadBits(3, extra))
                                return false;
                            val = 0;
                            repeat = 3 + static_cast<int>(extra);
                        }
                        else if (sym == 18)
                        {
                            if (!br.ReadBits(7, extra))
                                return false;
                            val = 0;
                            repeat = 11 + static_cast<int>(extra);
                        }
                        else
                        {
                            return false;
                        }
                        if (idx + repeat > numLitLen + numDist)
                            return false;
                        for (int r = 0; r < repeat; ++r)
                            lengths[static_cast<std::size_t>(idx++)] = val;
                    }
                }

                if (!dynLitLen.Build(lengths.data(), numLitLen) ||
                    !dynDist.Build(lengths.data() + numLitLen, numDist))
                    return false;
                litLenTbl = &dynLitLen;
                distTbl = &dynDist;
            }

            for (;;)
            {
                int sym = 0;
                if (!litLenTbl->Decode(br, sym))
                    return false;
                if (sym < 256)
                {
                    if (out.size() >= kMaxEntryUncompressedBytes)
                        return false;
                    out.push_back(static_cast<std::uint8_t>(sym));
                }
                else if (sym == 256)
                {
                    break;
                }
                else
                {
                    const int lenIdx = sym - 257;
                    if (lenIdx < 0 || lenIdx >= 29)
                        return false;
                    std::uint32_t extraLen = 0;
                    if (!br.ReadBits(kLenExtra[lenIdx], extraLen))
                        return false;
                    const std::size_t matchLen = static_cast<std::size_t>(kLenBase[lenIdx]) + extraLen;

                    int distSym = 0;
                    if (!distTbl->Decode(br, distSym) || distSym < 0 || distSym >= 30)
                        return false;
                    std::uint32_t extraDist = 0;
                    if (!br.ReadBits(kDistExtra[distSym], extraDist))
                        return false;
                    const std::size_t dist = static_cast<std::size_t>(kDistBase[distSym]) + extraDist;
                    if (dist == 0 || dist > out.size() || out.size() + matchLen > kMaxEntryUncompressedBytes)
                        return false;

                    for (std::size_t i = 0; i < matchLen; ++i)
                    {
                        out.push_back(out[out.size() - dist]);
                    }
                }
            }
        }
        else
        {
            return false;
        }
    } while (!bfinal);

    return true;
}

// ============================================================================
// ZIP Reader (extracts only known Winamp Classic skin entries by basename)
// ============================================================================
bool IsWantedSkinEntry(std::string_view lowerBaseName) noexcept
{
    return lowerBaseName == "main.bmp" ||
        lowerBaseName == "titlebar.bmp" ||
        lowerBaseName == "cbuttons.bmp" ||
        lowerBaseName == "shufrep.bmp" ||
        lowerBaseName == "volume.bmp" ||
        lowerBaseName == "balance.bmp" ||
        lowerBaseName == "posbar.bmp" ||
        lowerBaseName == "numbers.bmp" ||
        lowerBaseName == "nums_ex.bmp" ||
        lowerBaseName == "playpaus.bmp" ||
        lowerBaseName == "monoster.bmp" ||
        lowerBaseName == "text.bmp" ||
        lowerBaseName == "pledit.bmp" ||
        lowerBaseName == "eqmain.bmp" ||
        lowerBaseName == "viscolor.txt" ||
        lowerBaseName == "pledit.txt";
}

bool ExtractZipEntries(
    std::span<const std::uint8_t> zipBytes,
    std::unordered_map<std::string, std::vector<std::uint8_t>>& outEntries,
    std::string* outError)
{
    if (zipBytes.size() < 22)
    {
        if (outError) *outError = "Skin archive is too small to be a valid ZIP/WSZ.";
        return false;
    }

    // Locate End of Central Directory (EOCD)
    const std::size_t maxBack = std::min<std::size_t>(zipBytes.size(), 65557u);
    std::size_t eocdPos = std::string::npos;
    for (std::size_t i = 22; i <= maxBack; ++i)
    {
        const std::size_t pos = zipBytes.size() - i;
        if (ReadU32LE(zipBytes.data() + pos) == 0x06054b50u)
        {
            eocdPos = pos;
            break;
        }
    }
    if (eocdPos == std::string::npos)
    {
        if (outError) *outError = "ZIP End-of-Central-Directory signature not found.";
        return false;
    }

    const std::uint16_t totalEntries = ReadU16LE(zipBytes.data() + eocdPos + 10);
    const std::uint32_t cdSize = ReadU32LE(zipBytes.data() + eocdPos + 12);
    const std::uint32_t cdOffset = ReadU32LE(zipBytes.data() + eocdPos + 16);
    if (static_cast<std::size_t>(cdOffset) + cdSize > zipBytes.size())
    {
        if (outError) *outError = "ZIP Central Directory exceeds archive bounds.";
        return false;
    }

    std::size_t cursor = cdOffset;
    for (std::uint16_t e = 0; e < totalEntries; ++e)
    {
        if (cursor + 46 > zipBytes.size())
            break;
        if (ReadU32LE(zipBytes.data() + cursor) != 0x02014b50u)
            break;

        const std::uint16_t method = ReadU16LE(zipBytes.data() + cursor + 10);
        const std::uint32_t compSize = ReadU32LE(zipBytes.data() + cursor + 20);
        const std::uint32_t uncompSize = ReadU32LE(zipBytes.data() + cursor + 24);
        const std::uint16_t nameLen = ReadU16LE(zipBytes.data() + cursor + 28);
        const std::uint16_t extraLen = ReadU16LE(zipBytes.data() + cursor + 30);
        const std::uint16_t commentLen = ReadU16LE(zipBytes.data() + cursor + 32);
        const std::uint32_t localOffset = ReadU32LE(zipBytes.data() + cursor + 42);

        if (cursor + 46 + nameLen + extraLen + commentLen > zipBytes.size())
            break;

        const std::string_view fullName(
            reinterpret_cast<const char*>(zipBytes.data() + cursor + 46),
            nameLen);
        const std::string baseLower = ToLowerAscii(BaseName(fullName));
        cursor += 46u + nameLen + extraLen + commentLen;

        if (!IsWantedSkinEntry(baseLower) || outEntries.contains(baseLower))
            continue;
        if (uncompSize > kMaxEntryUncompressedBytes)
            continue;
        if (static_cast<std::size_t>(localOffset) + 30 > zipBytes.size())
            continue;
        if (ReadU32LE(zipBytes.data() + localOffset) != 0x04034b50u)
            continue;

        const std::uint16_t lNameLen = ReadU16LE(zipBytes.data() + localOffset + 26);
        const std::uint16_t lExtraLen = ReadU16LE(zipBytes.data() + localOffset + 28);
        const std::size_t dataOffset = static_cast<std::size_t>(localOffset) + 30u + lNameLen + lExtraLen;
        if (dataOffset + compSize > zipBytes.size())
            continue;

        const std::span<const std::uint8_t> compSpan(zipBytes.data() + dataOffset, compSize);
        std::vector<std::uint8_t> decoded;
        if (method == 0)
        {
            decoded.assign(compSpan.begin(), compSpan.end());
        }
        else if (method == 8)
        {
            if (!InflateRaw(compSpan, uncompSize, decoded))
                continue;
        }
        else
        {
            continue;
        }

        outEntries.emplace(baseLower, std::move(decoded));
    }

    return !outEntries.empty();
}

// ============================================================================
// BMP Decoder (1/4/8/24/32-bit, BI_RGB + BI_RLE8, bottom-up & top-down)
// ============================================================================
struct DecodedImage
{
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba;

    [[nodiscard]] SkinRgb Sample(int x, int y) const noexcept
    {
        if (width == 0 || height == 0)
            return {};
        const int cx = std::clamp(x, 0, static_cast<int>(width) - 1);
        const int cy = std::clamp(y, 0, static_cast<int>(height) - 1);
        const std::size_t off = (static_cast<std::size_t>(cy) * width + static_cast<std::size_t>(cx)) * 4u;
        return { rgba[off], rgba[off + 1], rgba[off + 2] };
    }

    [[nodiscard]] SkinRgb AverageRect(int x0, int y0, int w, int h) const noexcept
    {
        if (width == 0 || height == 0 || w <= 0 || h <= 0)
            return {};
        const int rx0 = std::clamp(x0, 0, static_cast<int>(width) - 1);
        const int ry0 = std::clamp(y0, 0, static_cast<int>(height) - 1);
        const int rx1 = std::clamp(x0 + w, rx0 + 1, static_cast<int>(width));
        const int ry1 = std::clamp(y0 + h, ry0 + 1, static_cast<int>(height));
        std::uint64_t sr = 0, sg = 0, sb = 0, count = 0;
        for (int y = ry0; y < ry1; ++y)
        {
            for (int x = rx0; x < rx1; ++x)
            {
                const SkinRgb c = Sample(x, y);
                sr += c.r;
                sg += c.g;
                sb += c.b;
                ++count;
            }
        }
        if (count == 0)
            return {};
        return {
            static_cast<std::uint8_t>(sr / count),
            static_cast<std::uint8_t>(sg / count),
            static_cast<std::uint8_t>(sb / count),
        };
    }
};

bool DecodeBmp(std::span<const std::uint8_t> bytes, DecodedImage& out)
{
    if (bytes.size() < 26 || bytes[0] != 0x42u || bytes[1] != 0x4Du)
        return false;

    const std::uint32_t pixelOffset = ReadU32LE(bytes.data() + 10);
    const std::uint32_t dibSize = ReadU32LE(bytes.data() + 14);
    if (pixelOffset >= bytes.size() || 14u + dibSize > bytes.size())
        return false;

    std::int32_t rawW = 0;
    std::int32_t rawH = 0;
    std::uint16_t bpp = 0;
    std::uint32_t compression = 0;
    std::uint32_t colorsUsed = 0;
    std::size_t paletteEntrySize = 4;

    if (dibSize == 12)
    {
        rawW = ReadU16LE(bytes.data() + 18);
        rawH = ReadU16LE(bytes.data() + 20);
        bpp = ReadU16LE(bytes.data() + 24);
        paletteEntrySize = 3;
    }
    else if (dibSize >= 40)
    {
        rawW = ReadI32LE(bytes.data() + 18);
        rawH = ReadI32LE(bytes.data() + 22);
        bpp = ReadU16LE(bytes.data() + 28);
        compression = ReadU32LE(bytes.data() + 30);
        colorsUsed = ReadU32LE(bytes.data() + 46);
    }
    else
    {
        return false;
    }

    if (rawW <= 0 || rawW > 4096 || rawH == 0 || std::abs(rawH) > 4096)
        return false;

    const bool topDown = (rawH < 0);
    const std::uint32_t w = static_cast<std::uint32_t>(rawW);
    const std::uint32_t h = static_cast<std::uint32_t>(std::abs(rawH));

    // Read palette for indexed formats
    std::array<SkinRgb, 256> palette{};
    if (bpp <= 8)
    {
        const std::size_t palOffset = 14u + dibSize;
        const std::uint32_t maxColors = (colorsUsed > 0 && colorsUsed <= 256) ? colorsUsed : (1u << bpp);
        for (std::uint32_t i = 0; i < maxColors; ++i)
        {
            const std::size_t p = palOffset + static_cast<std::size_t>(i) * paletteEntrySize;
            if (p + 3 > bytes.size())
                break;
            palette[i] = { bytes[p + 2], bytes[p + 1], bytes[p] };
        }
    }

    out.width = w;
    out.height = h;
    out.rgba.assign(static_cast<std::size_t>(w) * h * 4u, 255u);

    auto putPixel = [&](std::uint32_t x, std::uint32_t y, std::uint8_t r, std::uint8_t g, std::uint8_t b) noexcept {
        if (x >= w || y >= h)
            return;
        const std::size_t off = (static_cast<std::size_t>(y) * w + x) * 4u;
        out.rgba[off] = r;
        out.rgba[off + 1] = g;
        out.rgba[off + 2] = b;
        out.rgba[off + 3] = 255u;
    };

    if (compression == 1 && bpp == 8)
    {
        // BI_RLE8
        std::size_t pos = pixelOffset;
        std::uint32_t x = 0;
        std::uint32_t row = 0;
        while (pos + 1 < bytes.size() && row < h)
        {
            const std::uint8_t count = bytes[pos++];
            const std::uint8_t val = bytes[pos++];
            if (count > 0)
            {
                const SkinRgb c = palette[val];
                const std::uint32_t dy = topDown ? row : (h - 1u - row);
                for (std::uint8_t i = 0; i < count && x < w; ++i)
                    putPixel(x++, dy, c.r, c.g, c.b);
            }
            else
            {
                if (val == 0)
                {
                    x = 0;
                    ++row;
                }
                else if (val == 1)
                {
                    break;
                }
                else if (val == 2)
                {
                    if (pos + 1 >= bytes.size()) break;
                    x += bytes[pos++];
                    row += bytes[pos++];
                }
                else
                {
                    const std::uint32_t dy = topDown ? row : (h - 1u - row);
                    for (std::uint8_t i = 0; i < val && pos < bytes.size(); ++i)
                    {
                        const SkinRgb c = palette[bytes[pos++]];
                        if (x < w) putPixel(x++, dy, c.r, c.g, c.b);
                    }
                    if ((val & 1u) != 0 && pos < bytes.size())
                        ++pos;
                }
            }
        }
        return true;
    }

    if (compression != 0 && compression != 3)
        return false;

    const std::size_t rowStride = ((static_cast<std::size_t>(w) * bpp + 31u) / 32u) * 4u;
    for (std::uint32_t row = 0; row < h; ++row)
    {
        const std::size_t srcRow = pixelOffset + static_cast<std::size_t>(row) * rowStride;
        if (srcRow >= bytes.size())
            break;
        const std::uint32_t dy = topDown ? row : (h - 1u - row);

        if (bpp == 24)
        {
            for (std::uint32_t x = 0; x < w; ++x)
            {
                const std::size_t p = srcRow + static_cast<std::size_t>(x) * 3u;
                if (p + 2 >= bytes.size()) break;
                putPixel(x, dy, bytes[p + 2], bytes[p + 1], bytes[p]);
            }
        }
        else if (bpp == 32)
        {
            for (std::uint32_t x = 0; x < w; ++x)
            {
                const std::size_t p = srcRow + static_cast<std::size_t>(x) * 4u;
                if (p + 3 >= bytes.size()) break;
                putPixel(x, dy, bytes[p + 2], bytes[p + 1], bytes[p]);
            }
        }
        else if (bpp == 8)
        {
            for (std::uint32_t x = 0; x < w; ++x)
            {
                const std::size_t p = srcRow + x;
                if (p >= bytes.size()) break;
                const SkinRgb c = palette[bytes[p]];
                putPixel(x, dy, c.r, c.g, c.b);
            }
        }
        else if (bpp == 4)
        {
            for (std::uint32_t x = 0; x < w; ++x)
            {
                const std::size_t p = srcRow + (x >> 1u);
                if (p >= bytes.size()) break;
                const std::uint8_t idx = ((x & 1u) == 0) ? (bytes[p] >> 4u) : (bytes[p] & 0x0Fu);
                const SkinRgb c = palette[idx];
                putPixel(x, dy, c.r, c.g, c.b);
            }
        }
        else if (bpp == 1)
        {
            for (std::uint32_t x = 0; x < w; ++x)
            {
                const std::size_t p = srcRow + (x >> 3u);
                if (p >= bytes.size()) break;
                const std::uint8_t bit = (bytes[p] >> (7u - (x & 7u))) & 1u;
                const SkinRgb c = palette[bit];
                putPixel(x, dy, c.r, c.g, c.b);
            }
        }
        else
        {
            return false;
        }
    }

    return true;
}

// ============================================================================
// Text Parsers (viscolor.txt & pledit.txt) + Palette Derivation
// ============================================================================
bool ParseHexColor(std::string_view text, SkinRgb& out) noexcept
{
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '#'))
        text.remove_prefix(1);
    if (text.size() < 6)
        return false;
    auto hexVal = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
        if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
        return -1;
    };
    int vals[6]{};
    for (int i = 0; i < 6; ++i)
    {
        vals[i] = hexVal(text[static_cast<std::size_t>(i)]);
        if (vals[i] < 0)
            return false;
    }
    out.r = static_cast<std::uint8_t>((vals[0] << 4) | vals[1]);
    out.g = static_cast<std::uint8_t>((vals[2] << 4) | vals[3]);
    out.b = static_cast<std::uint8_t>((vals[4] << 4) | vals[5]);
    return true;
}

void ParseVisColor(std::string_view text, SkinPalette& palette) noexcept
{
    std::size_t colorIdx = 0;
    std::size_t pos = 0;
    while (pos < text.size() && colorIdx < palette.visColors.size())
    {
        const std::size_t eol = text.find('\n', pos);
        std::string_view line = (eol == std::string_view::npos) ? text.substr(pos) : text.substr(pos, eol - pos);
        pos = (eol == std::string_view::npos) ? text.size() : (eol + 1);

        // Strip // comments
        if (const std::size_t comment = line.find("//"); comment != std::string_view::npos)
            line = line.substr(0, comment);

        int comps[3]{ 0, 0, 0 };
        int found = 0;
        std::size_t i = 0;
        while (i < line.size() && found < 3)
        {
            while (i < line.size() && !std::isdigit(static_cast<unsigned char>(line[i])))
                ++i;
            if (i >= line.size())
                break;
            int num = 0;
            while (i < line.size() && std::isdigit(static_cast<unsigned char>(line[i])))
            {
                num = std::min(255, num * 10 + (line[i] - '0'));
                ++i;
            }
            comps[found++] = num;
        }
        if (found == 3)
        {
            palette.visColors[colorIdx++] = {
                static_cast<std::uint8_t>(comps[0]),
                static_cast<std::uint8_t>(comps[1]),
                static_cast<std::uint8_t>(comps[2]),
            };
        }
    }
    palette.hasVisColor = (colorIdx >= 18);
    if (palette.hasVisColor && colorIdx < 24)
    {
        // Fill remaining oscilloscope/peak entries with reasonable defaults from spectrum top.
        for (std::size_t i = colorIdx; i < 24; ++i)
            palette.visColors[i] = palette.visColors[2];
    }
}

void ParsePleditTxt(std::string_view text, SkinPalette& palette) noexcept
{
    std::size_t pos = 0;
    bool any = false;
    while (pos < text.size())
    {
        const std::size_t eol = text.find('\n', pos);
        std::string_view line = (eol == std::string_view::npos) ? text.substr(pos) : text.substr(pos, eol - pos);
        pos = (eol == std::string_view::npos) ? text.size() : (eol + 1);

        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
            line.remove_suffix(1);
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t'))
            line.remove_prefix(1);

        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos)
            continue;
        std::string key = ToLowerAscii(line.substr(0, eq));
        while (!key.empty() && (key.back() == ' ' || key.back() == '\t'))
            key.pop_back();
        const std::string_view val = line.substr(eq + 1);

        SkinRgb c{};
        if (!ParseHexColor(val, c))
            continue;

        if (key == "normal") { palette.plNormal = c; any = true; }
        else if (key == "current") { palette.plCurrent = c; any = true; }
        else if (key == "normalbg") { palette.plNormalBg = c; any = true; }
        else if (key == "selectedbg") { palette.plSelectedBg = c; any = true; }
    }
    palette.hasPledit = any;
}

[[nodiscard]] SkinRgb ScaleRgb(SkinRgb c, float f) noexcept
{
    auto clamp8 = [](float v) -> std::uint8_t {
        return static_cast<std::uint8_t>(std::clamp(std::lround(v), 0l, 255l));
    };
    return { clamp8(c.r * f), clamp8(c.g * f), clamp8(c.b * f) };
}

[[nodiscard]] float Luminance(SkinRgb c) noexcept
{
    return (0.299f * c.r + 0.587f * c.g + 0.114f * c.b) / 255.0f;
}

void DeriveChassisPalette(
    const std::array<DecodedImage, static_cast<std::size_t>(SkinSheet::Count)>& images,
    const std::array<bool, static_cast<std::size_t>(SkinSheet::Count)>& present,
    SkinPalette& pal) noexcept
{
    const auto idxMain = static_cast<std::size_t>(SkinSheet::Main);
    const auto idxTitle = static_cast<std::size_t>(SkinSheet::Titlebar);
    const auto idxBtns = static_cast<std::size_t>(SkinSheet::CButtons);

    if (present[idxMain])
    {
        const DecodedImage& mainImg = images[idxMain];
        pal.chassisBg = mainImg.AverageRect(8, 92, 48, 16);
        pal.chassisAlt = ScaleRgb(pal.chassisBg, 0.78f);
        pal.bgOuter = ScaleRgb(pal.chassisBg, 0.45f);
        pal.bevelHi = ScaleRgb(pal.chassisBg, 1.55f);
        pal.bevelLo = ScaleRgb(pal.chassisBg, 0.35f);
        pal.lcdBg = pal.hasVisColor ? pal.visColors[0] : mainImg.AverageRect(24, 43, 60, 14);
    }

    if (present[idxTitle])
    {
        const DecodedImage& tb = images[idxTitle];
        pal.titleBg = tb.AverageRect(40, 2, 160, 10);
    }
    else
    {
        pal.titleBg = ScaleRgb(pal.chassisBg, 1.2f);
    }

    if (present[idxBtns])
    {
        const DecodedImage& cb = images[idxBtns];
        pal.btnBg = cb.AverageRect(4, 3, 15, 11);
        pal.btnActiveBg = cb.AverageRect(4, 21, 15, 11);
    }
    else
    {
        pal.btnBg = ScaleRgb(pal.chassisBg, 1.25f);
        pal.btnActiveBg = ScaleRgb(pal.chassisBg, 1.45f);
    }

    // Ensure readable text contrast against chassis & title bar
    const bool lightChassis = Luminance(pal.chassisBg) > 0.58f;
    pal.textPrimary = lightChassis ? SkinRgb{ 24, 28, 34 } : SkinRgb{ 228, 234, 244 };
    pal.textMuted = lightChassis ? SkinRgb{ 72, 80, 92 } : SkinRgb{ 150, 162, 182 };
    pal.textHighlight = lightChassis ? SkinRgb{ 10, 14, 20 } : SkinRgb{ 255, 255, 255 };
    pal.titleFg = (Luminance(pal.titleBg) > 0.58f) ? SkinRgb{ 18, 22, 28 } : SkinRgb{ 240, 244, 252 };
    pal.btnFg = (Luminance(pal.btnBg) > 0.58f) ? SkinRgb{ 18, 22, 28 } : SkinRgb{ 236, 240, 248 };
    pal.btnActiveFg = (Luminance(pal.btnActiveBg) > 0.58f) ? SkinRgb{ 10, 14, 20 } : SkinRgb{ 255, 255, 255 };
}

std::vector<SkinSprite> ClassicSpriteRects()
{
    std::vector<SkinSprite> out;
    auto add = [&](SkinSheet sheet, int x, int y, int w, int h) {
        SkinSprite s;
        s.sheet = sheet;
        s.sx = x;
        s.sy = y;
        s.sw = w;
        s.sh = h;
        out.push_back(s);
    };

    add(SkinSheet::Main, 0, 0, 275, 116);
    for (int y : { 0, 15 })
        add(SkinSheet::Titlebar, 27, y, 275, 14);
    for (int i = 0; i < 3; ++i)
        add(SkinSheet::PlayPaus, i * 9, 0, 9, 9);
    for (int i = 0; i < 12; ++i)
        add(SkinSheet::Numbers, i * 9, 0, 9, 13);
    for (int i = 0; i < 10; ++i)
        add(SkinSheet::Text, i * 5, 6, 5, 6);
    for (int y : { 0, 12 })
    {
        add(SkinSheet::MonoSter, 29, y, 27, 12);
        add(SkinSheet::MonoSter, 0, y, 29, 12);
    }
    for (int i = 0; i < 28; ++i)
    {
        add(SkinSheet::Volume, 0, i * 15, 68, 13);
        add(SkinSheet::Balance, 9, i * 15, 38, 13);
    }
    add(SkinSheet::Volume, 15, 422, 14, 11);
    add(SkinSheet::Balance, 15, 422, 14, 11);
    add(SkinSheet::ShufRep, 0, 61, 23, 12);
    add(SkinSheet::ShufRep, 0, 73, 23, 12);
    add(SkinSheet::ShufRep, 23, 73, 23, 12);
    for (int y : { 0, 30 })
    {
        add(SkinSheet::ShufRep, 28, y, 47, 15);
        add(SkinSheet::ShufRep, 0, y, 28, 15);
    }
    add(SkinSheet::PosBar, 0, 0, 248, 10);
    add(SkinSheet::PosBar, 248, 0, 29, 10);
    for (int y : { 0, 18 })
    {
        for (int x : { 0, 23, 46, 69 })
            add(SkinSheet::CButtons, x, y, 23, 18);
        add(SkinSheet::CButtons, 92, y, 22, 18);
    }
    for (int y : { 0, 16 })
        add(SkinSheet::CButtons, 114, y, 22, 16);
    for (int y : { 0, 21 })
    {
        add(SkinSheet::Pledit, 0, y, 25, 20);
        add(SkinSheet::Pledit, 26, y, 100, 20);
        add(SkinSheet::Pledit, 127, y, 25, 20);
        add(SkinSheet::Pledit, 153, y, 25, 20);
    }
    add(SkinSheet::Pledit, 0, 42, 12, 29);
    add(SkinSheet::Pledit, 31, 42, 20, 29);
    add(SkinSheet::Pledit, 0, 72, 125, 38);
    add(SkinSheet::Pledit, 126, 72, 150, 38);
    add(SkinSheet::Pledit, 179, 0, 25, 38);
    add(SkinSheet::EqMain, 0, 0, 275, 116);
    add(SkinSheet::EqMain, 0, 134, 275, 14);
    add(SkinSheet::EqMain, 0, 116, 9, 9);
    add(SkinSheet::EqMain, 10, 119, 26, 12);
    add(SkinSheet::EqMain, 69, 119, 26, 12);
    add(SkinSheet::EqMain, 224, 164, 44, 12);
    add(SkinSheet::EqMain, 0, 164, 11, 11);
    add(SkinSheet::EqMain, 0, 176, 11, 11);
    add(SkinSheet::EqMain, 0, 294, 113, 19);
    for (int i = 0; i < 28; ++i)
        add(SkinSheet::EqMain, 13 + (i % 14) * 15, 164 + (i / 14) * 65, 14, 63);
    return out;
}

[[nodiscard]] bool IsMagentaKey(const std::uint8_t* px) noexcept
{
    return px[0] == 255 && px[1] == 0 && px[2] == 255;
}

// Skins with a shaped window paint the cut-away corners of main/titlebar in pure magenta. Make those
// transparent, borrowing the nearest visible colour in the row so filtering leaves no fringe.
void ClearMagentaKey(DecodedImage& img)
{
    for (std::uint32_t y = 0; y < img.height; ++y)
    {
        std::uint8_t* row = img.rgba.data() + static_cast<std::size_t>(y) * img.width * 4u;
        for (std::uint32_t x = 0; x < img.width; ++x)
        {
            std::uint8_t* px = row + static_cast<std::size_t>(x) * 4u;
            if (px[3] == 0 || !IsMagentaKey(px))
                continue;
            std::array<std::uint8_t, 3> fill{};
            for (std::uint32_t d = 1; d < img.width; ++d)
            {
                const std::uint8_t* found = nullptr;
                if (x + d < img.width && !IsMagentaKey(px + static_cast<std::size_t>(d) * 4u))
                    found = px + static_cast<std::size_t>(d) * 4u;
                else if (x >= d && *(px - static_cast<std::size_t>(d) * 4u + 3) != 0)
                    found = px - static_cast<std::size_t>(d) * 4u;
                if (found)
                {
                    fill = { found[0], found[1], found[2] };
                    break;
                }
            }
            px[0] = fill[0];
            px[1] = fill[1];
            px[2] = fill[2];
            px[3] = 0;
        }
    }
}
} // namespace

const SkinSprite* WinampSkin::FindSprite(SkinSheet sheet, int sx, int sy, int sw, int sh) const noexcept
{
    for (const SkinSprite& s : sprites)
    {
        if (s.sheet == sheet && s.sx == sx && s.sy == sy && s.sw == sw && s.sh == sh)
            return &s;
    }
    return nullptr;
}

std::string FormatSkinDisplayName(std::string_view fileName)
{
    std::string_view base = BaseName(fileName);
    if (base.size() >= 4)
    {
        const std::string ext = ToLowerAscii(base.substr(base.size() - 4));
        if (ext == ".wsz" || ext == ".zip")
            base.remove_suffix(4);
    }
    std::string out;
    out.reserve(base.size());
    bool prevSpace = false;
    for (char c : base)
    {
        if (c == '_')
        {
            if (!prevSpace)
            {
                out.push_back(' ');
                prevSpace = true;
            }
        }
        else
        {
            out.push_back(c);
            prevSpace = (c == ' ');
        }
    }
    while (!out.empty() && out.back() == ' ')
        out.pop_back();
    return out.empty() ? "Winamp Skin" : out;
}

bool LoadWinampSkinFromBytes(
    std::span<const std::uint8_t> wszBytes,
    std::string_view displayName,
    WinampSkin& outSkin,
    std::string* outError,
    std::uint32_t atlasScale)
{
    outSkin = WinampSkin{};
    outSkin.name = displayName.empty() ? "Winamp Skin" : std::string(displayName);

    std::unordered_map<std::string, std::vector<std::uint8_t>> entries;
    if (!ExtractZipEntries(wszBytes, entries, outError))
    {
        if (outError && outError->empty())
            *outError = "No recognized Winamp Classic skin entries found in archive.";
        return false;
    }

    if (const auto it = entries.find("viscolor.txt"); it != entries.end())
    {
        const std::string_view txt(reinterpret_cast<const char*>(it->second.data()), it->second.size());
        ParseVisColor(txt, outSkin.palette);
    }
    if (const auto it = entries.find("pledit.txt"); it != entries.end())
    {
        const std::string_view txt(reinterpret_cast<const char*>(it->second.data()), it->second.size());
        ParsePleditTxt(txt, outSkin.palette);
    }

    constexpr std::size_t kSheetCount = static_cast<std::size_t>(SkinSheet::Count);
    std::array<DecodedImage, kSheetCount> images{};
    std::array<bool, kSheetCount> present{};

    auto loadSheet = [&](SkinSheet sheet, const char* fileName) {
        const auto it = entries.find(fileName);
        if (it == entries.end())
            return false;
        const auto idx = static_cast<std::size_t>(sheet);
        if (DecodeBmp(it->second, images[idx]))
        {
            present[idx] = true;
            return true;
        }
        return false;
    };

    loadSheet(SkinSheet::Main, "main.bmp");
    loadSheet(SkinSheet::Titlebar, "titlebar.bmp");
    loadSheet(SkinSheet::CButtons, "cbuttons.bmp");
    loadSheet(SkinSheet::ShufRep, "shufrep.bmp");
    loadSheet(SkinSheet::Volume, "volume.bmp");
    loadSheet(SkinSheet::Balance, "balance.bmp");
    loadSheet(SkinSheet::PosBar, "posbar.bmp");
    if (loadSheet(SkinSheet::Numbers, "nums_ex.bmp"))
    {
        outSkin.numbersExtended = true;
    }
    else if (loadSheet(SkinSheet::Numbers, "numbers.bmp"))
    {
        outSkin.numbersExtended = false;
    }
    loadSheet(SkinSheet::PlayPaus, "playpaus.bmp");
    loadSheet(SkinSheet::MonoSter, "monoster.bmp");
    loadSheet(SkinSheet::Text, "text.bmp");
    loadSheet(SkinSheet::Pledit, "pledit.bmp");
    loadSheet(SkinSheet::EqMain, "eqmain.bmp");

    std::size_t decodedCount = 0;
    for (bool ok : present)
    {
        if (ok) ++decodedCount;
    }
    if (decodedCount == 0)
    {
        if (outError) *outError = "Failed to decode any Winamp skin BMP sheets.";
        return false;
    }

    DeriveChassisPalette(images, present, outSkin.palette);

    for (const SkinSheet sheet : { SkinSheet::Main, SkinSheet::Titlebar, SkinSheet::EqMain })
    {
        const auto idx = static_cast<std::size_t>(sheet);
        if (present[idx])
            ClearMagentaKey(images[idx]);
    }

    for (std::size_t i = 0; i < kSheetCount; ++i)
        outSkin.sheets[i] = { present[i], images[i].width, images[i].height };

    for (SkinSprite sprite : ClassicSpriteRects())
    {
        const auto idx = static_cast<std::size_t>(sprite.sheet);
        if (!present[idx])
            continue;
        sprite.visibleW = std::min(sprite.sw, static_cast<int>(images[idx].width) - sprite.sx);
        sprite.visibleH = std::min(sprite.sh, static_cast<int>(images[idx].height) - sprite.sy);
        if (sprite.visibleW > 0 && sprite.visibleH > 0)
            outSkin.sprites.push_back(sprite);
    }
    std::stable_sort(outSkin.sprites.begin(), outSkin.sprites.end(), [](const SkinSprite& a, const SkinSprite& b) {
        return a.visibleH > b.visibleH;
    });

    // Shelf-pack every sprite with a one source pixel extruded border.
    const int scale = static_cast<int>(std::clamp(atlasScale, 1u, 3u));
    constexpr int kAtlasW = 1024;
    std::vector<std::pair<int, int>> origins;
    origins.reserve(outSkin.sprites.size());
    int penX = 0;
    int penY = 0;
    int shelfH = 0;
    for (const SkinSprite& s : outSkin.sprites)
    {
        const int cellW = (s.visibleW + 2) * scale;
        const int cellH = (s.visibleH + 2) * scale;
        if (penX + cellW > kAtlasW)
        {
            penX = 0;
            penY += shelfH;
            shelfH = 0;
        }
        origins.emplace_back(penX, penY);
        penX += cellW;
        shelfH = std::max(shelfH, cellH);
    }

    const int atlasH = std::max(64, penY + shelfH);
    outSkin.atlasWidth = static_cast<std::uint32_t>(kAtlasW);
    outSkin.atlasHeight = static_cast<std::uint32_t>(atlasH);
    outSkin.atlasRgba.assign(static_cast<std::size_t>(kAtlasW) * static_cast<std::size_t>(atlasH) * 4u, 0u);

    for (std::size_t i = 0; i < outSkin.sprites.size(); ++i)
    {
        SkinSprite& s = outSkin.sprites[i];
        const auto [ox, oy] = origins[i];
        const DecodedImage& img = images[static_cast<std::size_t>(s.sheet)];
        for (int y = 0; y < (s.visibleH + 2) * scale; ++y)
        {
            const int srcY = s.sy + std::clamp(y / scale - 1, 0, s.visibleH - 1);
            for (int x = 0; x < (s.visibleW + 2) * scale; ++x)
            {
                const int srcX = s.sx + std::clamp(x / scale - 1, 0, s.visibleW - 1);
                const std::size_t src = (static_cast<std::size_t>(srcY) * img.width + static_cast<std::size_t>(srcX)) * 4u;
                const std::size_t dst = (static_cast<std::size_t>(oy + y) * kAtlasW + static_cast<std::size_t>(ox + x)) * 4u;
                std::memcpy(outSkin.atlasRgba.data() + dst, img.rgba.data() + src, 4u);
            }
        }
        s.u0 = static_cast<float>(ox + scale) / static_cast<float>(kAtlasW);
        s.v0 = static_cast<float>(oy + scale) / static_cast<float>(atlasH);
        s.u1 = static_cast<float>(ox + (s.visibleW + 1) * scale) / static_cast<float>(kAtlasW);
        s.v1 = static_cast<float>(oy + (s.visibleH + 1) * scale) / static_cast<float>(atlasH);
    }

    return true;
}
}
