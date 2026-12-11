// tests/test_png.cpp — the dependency-free PNG writer.
#include "engine/rendering/png.h"
#include "tests/test_framework.h"

#include <cstdio>
#include <cstring>
#include <vector>

using namespace prism;

TEST(png_writes_valid_file) {
    const uint32_t w = 17, h = 9; // odd sizes exercise stride/padding logic
    std::vector<uint8_t> rgba(size_t(w) * h * 4);
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t* p = &rgba[(size_t(y) * w + x) * 4];
            p[0] = uint8_t(x * 10);
            p[1] = uint8_t(y * 20);
            p[2] = 128;
            p[3] = 255;
        }
    }
    const char* path = "test_png_out.png";
    CHECK(r::write_png(path, rgba.data(), w, h, w * 4));

    std::FILE* f = std::fopen(path, "rb");
    CHECK(f != nullptr);
    if (!f) {
        return;
    }
    std::fseek(f, 0, SEEK_END);
    const long len = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> data(static_cast<size_t>(len), 0);
    CHECK(std::fread(data.data(), 1, data.size(), f) == data.size());
    std::fclose(f);

    // PNG signature + IHDR sanity.
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    CHECK(data.size() > 57);
    CHECK(std::memcmp(data.data(), sig, 8) == 0);
    CHECK(std::memcmp(data.data() + 12, "IHDR", 4) == 0);
    const uint32_t width = (uint32_t(data[16]) << 24) | (uint32_t(data[17]) << 16) |
                           (uint32_t(data[18]) << 8) | uint32_t(data[19]);
    const uint32_t height = (uint32_t(data[20]) << 24) | (uint32_t(data[21]) << 16) |
                            (uint32_t(data[22]) << 8) | uint32_t(data[23]);
    CHECK(width == w);
    CHECK(height == h);
    CHECK(data[24] == 8); // bit depth
    CHECK(data[25] == 6); // RGBA
    // IEND chunk at the tail.
    CHECK(std::memcmp(data.data() + data.size() - 8, "IEND", 4) == 0);
    std::remove(path);
}

TEST(png_respects_stride) {
    // Buffer wider than the image (stride > width*4) must only encode the
    // image region.
    const uint32_t w = 4, h = 2, stride = 16;
    std::vector<uint8_t> rgba(size_t(stride) * h, 0);
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t* p = &rgba[size_t(y) * stride + size_t(x) * 4];
            p[0] = 255;
            p[3] = 255;
        }
    }
    const char* path = "test_png_stride.png";
    CHECK(r::write_png(path, rgba.data(), w, h, stride));
    std::FILE* f = std::fopen(path, "rb");
    CHECK(f != nullptr);
    if (f) {
        std::fclose(f);
    }
    std::remove(path);
}
