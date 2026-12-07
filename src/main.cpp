#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>
#include <zlib.h>

#define STB_IMAGE_IMPLEMENTATION
#include "../third_party/stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb_image_write.h"

namespace {

// Read raw file bytes into a vector
bool read_file_bytes(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        std::cerr << "Error: Cannot open input file: " << path << "\n";
        return false;
    }
    std::streamsize size = file.tellg();
    if (size <= 0) {
        std::cerr << "Error: Input file is empty: " << path << "\n";
        return false;
    }
    file.seekg(0, std::ios::beg);
    out.resize(static_cast<size_t>(size));
    if (!file.read(reinterpret_cast<char*>(out.data()), size)) {
        std::cerr << "Error: Failed reading input file: " << path << "\n";
        return false;
    }
    return true;
}

// Write raw bytes back to disk
bool write_file_bytes(const std::string& path, const std::vector<uint8_t>& data) {
    std::ofstream file(path, std::ios::binary);
    if (!file) {
        std::cerr << "Error: Cannot open output file: " << path << "\n";
        return false;
    }
    file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!file) {
        std::cerr << "Error: Failed writing output file: " << path << "\n";
        return false;
    }
    return true;
}

// Lossless zlib compression
bool compress_zlib(const std::vector<uint8_t>& input, std::vector<uint8_t>& output) {
    uLongf bound = compressBound(static_cast<uLong>(input.size()));
    output.resize(bound);
    int res = compress2(
        output.data(),
        &bound,
        input.data(),
        static_cast<uLong>(input.size()),
        Z_BEST_COMPRESSION
    );
    if (res != Z_OK) {
        std::cerr << "Error: zlib compression failed (code " << res << ")\n";
        return false;
    }
    output.resize(bound);
    return true;
}

// Lossless zlib decompression
bool decompress_zlib(const std::vector<uint8_t>& input, size_t original_size, std::vector<uint8_t>& output) {
    output.resize(original_size);
    uLongf dest_len = static_cast<uLongf>(original_size);
    int res = uncompress(
        output.data(),
        &dest_len,
        input.data(),
        static_cast<uLong>(input.size())
    );
    if (res != Z_OK || dest_len != original_size) {
        std::cerr << "Error: zlib decompression failed (code " << res << ")\n";
        return false;
    }
    return true;
}

// Separable 1D box-blur pass (approximates organic blob clustering quickly in C++)
void box_blur_1d_horizontal(const std::vector<float>& src, std::vector<float>& dst, int w, int h, int radius) {
    dst.resize(src.size());
    float window_size = static_cast<float>(2 * radius + 1);
    for (int y = 0; y < h; ++y) {
        int row_offset = y * w;
        float sum = 0.0f;
        for (int kx = -radius; kx <= radius; ++kx) {
            int clamped_x = std::clamp(kx, 0, w - 1);
            sum += src[row_offset + clamped_x];
        }
        for (int x = 0; x < w; ++x) {
            dst[row_offset + x] = sum / window_size;
            int add_x = std::clamp(x + radius + 1, 0, w - 1);
            int rem_x = std::clamp(x - radius, 0, w - 1);
            sum += src[row_offset + add_x] - src[row_offset + rem_x];
        }
    }
}

void box_blur_1d_vertical(const std::vector<float>& src, std::vector<float>& dst, int w, int h, int radius) {
    dst.resize(src.size());
    float window_size = static_cast<float>(2 * radius + 1);
    for (int x = 0; x < w; ++x) {
        float sum = 0.0f;
        for (int ky = -radius; ky <= radius; ++ky) {
            int clamped_y = std::clamp(ky, 0, h - 1);
            sum += src[clamped_y * w + x];
        }
        for (int y = 0; y < h; ++y) {
            dst[y * w + x] = sum / window_size;
            int add_y = std::clamp(y + radius + 1, 0, h - 1);
            int rem_y = std::clamp(y - radius, 0, h - 1);
            sum += src[add_y * w + x] - src[rem_y * w + x];
        }
    }
}

// Generates organic high-contrast blob carrier (#0d1717 charcoal and #f5f7f7 off-white)
std::vector<uint8_t> generate_organic_carrier(int width, int height, uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);

    std::vector<float> raw(static_cast<size_t>(width) * height);
    for (float& v : raw) {
        v = dist(rng);
    }

    // Two passes of separable blur produce smooth, organic blotches
    std::vector<float> temp1, temp2, smooth1, smooth2;
    box_blur_1d_horizontal(raw, temp1, width, height, 2);
    box_blur_1d_vertical(temp1, smooth1, width, height, 2);
    box_blur_1d_horizontal(smooth1, temp2, width, height, 1);
    box_blur_1d_vertical(temp2, smooth2, width, height, 1);

    // Threshold around median (~0.5 for uniform smoothed noise)
    std::vector<uint8_t> rgb(static_cast<size_t>(width) * height * 3);
    for (int i = 0; i < width * height; ++i) {
        bool is_light = smooth2[i] > 0.5f;
        uint8_t r = is_light ? 245 : 13;
        uint8_t g = is_light ? 247 : 23;
        uint8_t b = is_light ? 247 : 23;
        rgb[i * 3 + 0] = r;
        rgb[i * 3 + 1] = g;
        rgb[i * 3 + 2] = b;
    }
    return rgb;
}

bool cmd_encode(const std::string& input_path, const std::string& output_png, uint64_t seed) {
    std::vector<uint8_t> raw_bytes;
    if (!read_file_bytes(input_path, raw_bytes)) {
        return false;
    }

    std::vector<uint8_t> compressed;
    if (!compress_zlib(raw_bytes, compressed)) {
        return false;
    }

    // Header: [4 bytes: compressed_size (big-endian)] + [4 bytes: uncompressed_size (big-endian)]
    uint32_t comp_size = static_cast<uint32_t>(compressed.size());
    uint32_t orig_size = static_cast<uint32_t>(raw_bytes.size());

    std::vector<uint8_t> payload;
    payload.reserve(8 + compressed.size());
    for (int i = 3; i >= 0; --i) payload.push_back(static_cast<uint8_t>((comp_size >> (i * 8)) & 0xFF));
    for (int i = 3; i >= 0; --i) payload.push_back(static_cast<uint8_t>((orig_size >> (i * 8)) & 0xFF));
    payload.insert(payload.end(), compressed.begin(), compressed.end());

    size_t total_bits = payload.size() * 8;
    // 3 bits per RGB pixel
    size_t required_pixels = (total_bits + 2) / 3;
    int side = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(required_pixels))));
    side = std::max(side, 512);

    std::vector<uint8_t> carrier = generate_organic_carrier(side, side, seed);
    if (total_bits > carrier.size()) {
        std::cerr << "Error: Payload exceeds carrier channel capacity.\n";
        return false;
    }

    // Embed bits into LSB of each RGB byte
    for (size_t bit_idx = 0; bit_idx < total_bits; ++bit_idx) {
        size_t byte_idx = bit_idx / 8;
        int bit_offset = 7 - static_cast<int>(bit_idx % 8); // MSB-first per byte (matches unpackbits)
        uint8_t bit = (payload[byte_idx] >> bit_offset) & 1u;
        carrier[bit_idx] = static_cast<uint8_t>((carrier[bit_idx] & ~1u) | bit);
    }

    if (!stbi_write_png(output_png.c_str(), side, side, 3, carrier.data(), side * 3)) {
        std::cerr << "Error: Failed to write PNG: " << output_png << "\n";
        return false;
    }

    std::cout << "Encoded " << raw_bytes.size() << " bytes (compressed: " << comp_size
              << " bytes) into " << side << "x" << side << " noise PNG: " << output_png << "\n";
    return true;
}

bool cmd_decode(const std::string& noise_png, const std::string& output_path) {
    int width = 0, height = 0, channels = 0;
    uint8_t* img_data = stbi_load(noise_png.c_str(), &width, &height, &channels, 3);
    if (!img_data) {
        std::cerr << "Error: Failed to load noise PNG: " << noise_png << "\n";
        return false;
    }

    size_t total_channel_bytes = static_cast<size_t>(width) * height * 3;
    if (total_channel_bytes < 64) {
        std::cerr << "Error: Noise image too small to contain header.\n";
        stbi_image_free(img_data);
        return false;
    }

    auto read_bit = [&](size_t bit_idx) -> uint8_t {
        return img_data[bit_idx] & 1u;
    };

    auto read_uint32_be = [&](size_t start_bit) -> uint32_t {
        uint32_t val = 0;
        for (int i = 0; i < 32; ++i) {
            val = (val << 1) | read_bit(start_bit + static_cast<size_t>(i));
        }
        return val;
    };

    uint32_t comp_size = read_uint32_be(0);
    uint32_t orig_size = read_uint32_be(32);

    size_t total_payload_bits = (8ULL + comp_size) * 8ULL;
    if (total_payload_bits > total_channel_bytes) {
        std::cerr << "Error: Corrupted header or truncated noise image.\n";
        stbi_image_free(img_data);
        return false;
    }

    std::vector<uint8_t> compressed(comp_size, 0);
    for (size_t i = 0; i < static_cast<size_t>(comp_size) * 8ULL; ++i) {
        size_t byte_idx = i / 8;
        int bit_offset = 7 - static_cast<int>(i % 8);
        uint8_t bit = read_bit(64 + i);
        compressed[byte_idx] |= static_cast<uint8_t>(bit << bit_offset);
    }

    stbi_image_free(img_data);

    std::vector<uint8_t> restored;
    if (!decompress_zlib(compressed, orig_size, restored)) {
        return false;
    }

    if (!write_file_bytes(output_path, restored)) {
        return false;
    }

    std::cout << "Losslessly restored " << restored.size() << " bytes to: " << output_path << "\n";
    return true;
}

void print_usage() {
    std::cout << "Usage:\n"
              << "  noise_codec encode <input_image> <output_noise.png> [seed]\n"
              << "  noise_codec decode <input_noise.png> <restored_image>\n";
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc < 4) {
        print_usage();
        return EXIT_FAILURE;
    }

    std::string mode = argv[1];
    if (mode == "encode") {
        std::string in_path = argv[2];
        std::string out_png = argv[3];
        uint64_t seed = (argc >= 5) ? std::strtoull(argv[4], nullptr, 10) : 42ULL;
        return cmd_encode(in_path, out_png, seed) ? EXIT_SUCCESS : EXIT_FAILURE;
    } else if (mode == "decode") {
        if (argc < 4) {
            print_usage();
            return EXIT_FAILURE;
        }
        std::string in_png = argv[2];
        std::string out_file = argv[3];
        return cmd_decode(in_png, out_file) ? EXIT_SUCCESS : EXIT_FAILURE;
    } else {
        print_usage();
        return EXIT_FAILURE;
    }
}