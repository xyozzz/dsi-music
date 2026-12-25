// Loads a JPEG, PNG or BMP and shrinks it to fit
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define IMAGE_MAX_PIXELS (1500 * 1500)

typedef enum { IMG_OK, IMG_BAD, IMG_STOPPED } ImgResult;

// Fills out (w x h, 15-bit colour) from the middle of the picture. len 0 = whole file.
// tick runs often while loading, to keep the music fed; it returns true to give up.
ImgResult image_load(const char *path, uint32_t pos, uint32_t len, bool unsync,
                     uint16_t *out, int w, int h, bool (*tick)(void));
