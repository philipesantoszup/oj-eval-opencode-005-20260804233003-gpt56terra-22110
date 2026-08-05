#ifndef QOI_FORMAT_CODEC_QOI_H_
#define QOI_FORMAT_CODEC_QOI_H_

#include "utils.h"

constexpr uint8_t QOI_OP_INDEX_TAG = 0x00;
constexpr uint8_t QOI_OP_DIFF_TAG  = 0x40;
constexpr uint8_t QOI_OP_LUMA_TAG  = 0x80;
constexpr uint8_t QOI_OP_RUN_TAG   = 0xc0; 
constexpr uint8_t QOI_OP_RGB_TAG   = 0xfe;
constexpr uint8_t QOI_OP_RGBA_TAG  = 0xff;
constexpr uint8_t QOI_PADDING[8] = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 1u};
constexpr uint8_t QOI_MASK_2 = 0xc0;

/**
 * @brief encode the raw pixel data of an image to qoi format.
 *
 * @param[in] width image width in pixels
 * @param[in] height image height in pixels
 * @param[in] channels number of color channels, 3 = RGB, 4 = RGBA
 * @param[in] colorspace image color space, 0 = sRGB with linear alpha, 1 = all channels linear
 *
 * @return bool true if it is a valid qoi format image, false otherwise
 */
bool QoiEncode(uint32_t width, uint32_t height, uint8_t channels, uint8_t colorspace = 0);

/**
 * @brief decode the qoi format of an image to raw pixel data
 *
 * @param[out] width image width in pixels
 * @param[out] height image height in pixels
 * @param[out] channels number of color channels, 3 = RGB, 4 = RGBA
 * @param[out] colorspace image color space, 0 = sRGB with linear alpha, 1 = all channels linear
 *
 * @return bool true if it is a valid qoi format image, false otherwise
 */
bool QoiDecode(uint32_t &width, uint32_t &height, uint8_t &channels, uint8_t &colorspace);


bool QoiEncode(uint32_t width, uint32_t height, uint8_t channels, uint8_t colorspace) {
    if (width == 0 || height == 0 ||
        static_cast<uint64_t>(width) * height > 400000000u ||
        (channels != 3 && channels != 4) || colorspace > 1) {
        return false;
    }

    QoiWriteChar('q');
    QoiWriteChar('o');
    QoiWriteChar('i');
    QoiWriteChar('f');
    QoiWriteU32(width);
    QoiWriteU32(height);
    QoiWriteU8(channels);
    QoiWriteU8(colorspace);

    uint32_t run = 0;
    const uint64_t pixel_count = static_cast<uint64_t>(width) * height;
    uint8_t history[64][4];
    memset(history, 0, sizeof(history));

    uint8_t previous[4] = {0u, 0u, 0u, 255u};
    for (uint64_t i = 0; i < pixel_count; ++i) {
        uint8_t pixel[4] = {QoiReadU8(), QoiReadU8(), QoiReadU8(), 255u};
        if (channels == 4) pixel[3] = QoiReadU8();
        if (!std::cin) return false;

        if (memcmp(pixel, previous, sizeof(pixel)) == 0) {
            ++run;
            if (run == 62 || i + 1 == pixel_count) {
                QoiWriteU8(QOI_OP_RUN_TAG | static_cast<uint8_t>(run - 1));
                run = 0;
            }
            continue;
        }

        if (run != 0) {
            QoiWriteU8(QOI_OP_RUN_TAG | static_cast<uint8_t>(run - 1));
            run = 0;
        }

        const int index = QoiColorHash(pixel[0], pixel[1], pixel[2], pixel[3]);
        if (memcmp(history[index], pixel, sizeof(pixel)) == 0) {
            QoiWriteU8(QOI_OP_INDEX_TAG | static_cast<uint8_t>(index));
        } else {
            memcpy(history[index], pixel, sizeof(pixel));
            const int dr = (static_cast<int>(pixel[0]) - previous[0] + 384) % 256 - 128;
            const int dg = (static_cast<int>(pixel[1]) - previous[1] + 384) % 256 - 128;
            const int db = (static_cast<int>(pixel[2]) - previous[2] + 384) % 256 - 128;
            if (pixel[3] == previous[3] && dr >= -2 && dr <= 1 &&
                dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
                QoiWriteU8(QOI_OP_DIFF_TAG |
                           static_cast<uint8_t>(((dr + 2) << 4) | ((dg + 2) << 2) | (db + 2)));
            } else {
                const int dr_dg = dr - dg;
                const int db_dg = db - dg;
                if (pixel[3] == previous[3] && dg >= -32 && dg <= 31 &&
                    dr_dg >= -8 && dr_dg <= 7 && db_dg >= -8 && db_dg <= 7) {
                    QoiWriteU8(QOI_OP_LUMA_TAG | static_cast<uint8_t>(dg + 32));
                    QoiWriteU8(static_cast<uint8_t>(((dr_dg + 8) << 4) | (db_dg + 8)));
                } else if (pixel[3] == previous[3]) {
                    QoiWriteU8(QOI_OP_RGB_TAG);
                    QoiWriteU8(pixel[0]);
                    QoiWriteU8(pixel[1]);
                    QoiWriteU8(pixel[2]);
                } else {
                    QoiWriteU8(QOI_OP_RGBA_TAG);
                    QoiWriteU8(pixel[0]);
                    QoiWriteU8(pixel[1]);
                    QoiWriteU8(pixel[2]);
                    QoiWriteU8(pixel[3]);
                }
            }
        }
        memcpy(previous, pixel, sizeof(previous));
    }

    for (size_t i = 0; i < sizeof(QOI_PADDING) / sizeof(QOI_PADDING[0]); ++i) {
        QoiWriteU8(QOI_PADDING[i]);
    }

    return true;
}

bool QoiDecode(uint32_t &width, uint32_t &height, uint8_t &channels, uint8_t &colorspace) {
    char c1 = QoiReadChar();
    char c2 = QoiReadChar();
    char c3 = QoiReadChar();
    char c4 = QoiReadChar();
    if (c1 != 'q' || c2 != 'o' || c3 != 'i' || c4 != 'f') {
        return false;
    }

    width = QoiReadU32();
    height = QoiReadU32();
    channels = QoiReadU8();
    colorspace = QoiReadU8();
    if (!std::cin || width == 0 || height == 0 ||
        static_cast<uint64_t>(width) * height > 400000000u ||
        (channels != 3 && channels != 4) || colorspace > 1) {
        return false;
    }

    uint32_t run = 0;
    const uint64_t pixel_count = static_cast<uint64_t>(width) * height;
    uint8_t history[64][4];
    memset(history, 0, sizeof(history));

    uint8_t pixel[4] = {0u, 0u, 0u, 255u};
    for (uint64_t i = 0; i < pixel_count; ++i) {
        if (run != 0) {
            --run;
        } else {
            const uint8_t tag = QoiReadU8();
            if (!std::cin) return false;
            if (tag == QOI_OP_RGB_TAG) {
                pixel[0] = QoiReadU8();
                pixel[1] = QoiReadU8();
                pixel[2] = QoiReadU8();
            } else if (tag == QOI_OP_RGBA_TAG) {
                pixel[0] = QoiReadU8();
                pixel[1] = QoiReadU8();
                pixel[2] = QoiReadU8();
                pixel[3] = QoiReadU8();
            } else if ((tag & QOI_MASK_2) == QOI_OP_INDEX_TAG) {
                memcpy(pixel, history[tag], sizeof(pixel));
            } else if ((tag & QOI_MASK_2) == QOI_OP_DIFF_TAG) {
                pixel[0] = static_cast<uint8_t>(pixel[0] + ((tag >> 4 & 0x03) - 2));
                pixel[1] = static_cast<uint8_t>(pixel[1] + ((tag >> 2 & 0x03) - 2));
                pixel[2] = static_cast<uint8_t>(pixel[2] + ((tag & 0x03) - 2));
            } else if ((tag & QOI_MASK_2) == QOI_OP_LUMA_TAG) {
                const int dg = (tag & 0x3f) - 32;
                const uint8_t adjustment = QoiReadU8();
                pixel[0] = static_cast<uint8_t>(pixel[0] + dg + ((adjustment >> 4) - 8));
                pixel[1] = static_cast<uint8_t>(pixel[1] + dg);
                pixel[2] = static_cast<uint8_t>(pixel[2] + dg + ((adjustment & 0x0f) - 8));
            } else {
                run = tag & 0x3f;
                if (run > pixel_count - i - 1) return false;
            }
            if (!std::cin) return false;
        }

        memcpy(history[QoiColorHash(pixel[0], pixel[1], pixel[2], pixel[3])], pixel, sizeof(pixel));
        QoiWriteU8(pixel[0]);
        QoiWriteU8(pixel[1]);
        QoiWriteU8(pixel[2]);
        if (channels == 4) QoiWriteU8(pixel[3]);
    }

    bool valid = true;
    for (size_t i = 0; i < sizeof(QOI_PADDING) / sizeof(QOI_PADDING[0]); ++i) {
        if (QoiReadU8() != QOI_PADDING[i]) valid = false;
    }

    return valid;
}

#endif // QOI_FORMAT_CODEC_QOI_H_
