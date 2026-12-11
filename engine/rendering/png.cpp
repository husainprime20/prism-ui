// engine/rendering/png.cpp — PNG encoder with stored (uncompressed) DEFLATE
// blocks: zero dependencies, valid zlib stream, valid PNG.
#include "engine/rendering/png.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace prism::r {
namespace {

uint32_t crc32_update(uint32_t crc, const uint8_t* data, size_t size) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t n = 0; n < 256; ++n) {
            uint32_t c = n;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            table[n] = c;
        }
        init = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < size; ++i) {
        crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    }
    return ~crc;
}

uint32_t adler32(const uint8_t* data, size_t size) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < size; ++i) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

void put_u32be(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(uint8_t(v >> 24));
    out.push_back(uint8_t(v >> 16));
    out.push_back(uint8_t(v >> 8));
    out.push_back(uint8_t(v));
}

void write_chunk(std::vector<uint8_t>& out, const char type[4],
                 const std::vector<uint8_t>& data) {
    put_u32be(out, uint32_t(data.size()));
    const size_t type_pos = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    const uint32_t crc = crc32_update(0, out.data() + type_pos, 4 + data.size());
    put_u32be(out, crc);
}

} // namespace

bool write_png(const char* path, const uint8_t* rgba, uint32_t width, uint32_t height,
               uint32_t stride) {
    if (!path || !rgba || width == 0 || height == 0) {
        return false;
    }
    if (stride == 0) {
        stride = width * 4;
    }

    // Raw scanlines: each prefixed with filter byte 0.
    std::vector<uint8_t> raw;
    raw.reserve(size_t(height) * (size_t(width) * 4 + 1));
    for (uint32_t y = 0; y < height; ++y) {
        raw.push_back(0);
        const uint8_t* row = rgba + size_t(y) * size_t(stride);
        raw.insert(raw.end(), row, row + size_t(width) * 4);
    }

    // zlib stream with stored blocks.
    std::vector<uint8_t> idat;
    idat.push_back(0x78);
    idat.push_back(0x01);
    size_t pos = 0;
    const size_t n = raw.size();
    while (pos < n) {
        const size_t block = std::min<size_t>(65535, n - pos);
        const bool final = pos + block == n;
        idat.push_back(final ? 0x01 : 0x00);
        idat.push_back(uint8_t(block & 0xFF));
        idat.push_back(uint8_t((block >> 8) & 0xFF));
        idat.push_back(uint8_t(~block & 0xFF));
        idat.push_back(uint8_t((~block >> 8) & 0xFF));
        idat.insert(idat.end(), raw.begin() + long(pos), raw.begin() + long(pos + block));
        pos += block;
    }
    put_u32be(idat, adler32(raw.data(), raw.size()));

    std::vector<uint8_t> out;
    const uint8_t signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    out.insert(out.end(), signature, signature + 8);

    std::vector<uint8_t> ihdr(13);
    ihdr[0] = uint8_t(width >> 24);
    ihdr[1] = uint8_t(width >> 16);
    ihdr[2] = uint8_t(width >> 8);
    ihdr[3] = uint8_t(width);
    ihdr[4] = uint8_t(height >> 24);
    ihdr[5] = uint8_t(height >> 16);
    ihdr[6] = uint8_t(height >> 8);
    ihdr[7] = uint8_t(height);
    ihdr[8] = 8;  // bit depth
    ihdr[9] = 6;  // color type RGBA
    ihdr[10] = 0; // compression
    ihdr[11] = 0; // filter
    ihdr[12] = 0; // interlace
    write_chunk(out, "IHDR", ihdr);
    write_chunk(out, "IDAT", idat);
    write_chunk(out, "IEND", {});

    std::FILE* f = std::fopen(path, "wb");
    if (!f) {
        return false;
    }
    const size_t written = std::fwrite(out.data(), 1, out.size(), f);
    std::fclose(f);
    return written == out.size();
}

} // namespace prism::r
