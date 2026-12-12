// Decode the small public image on a worker. Only the texture upload needs the render thread.
#include "core.h"
#include <math.h>
#ifdef __APPLE__
#include <CoreGraphics/CoreGraphics.h>
#include <ImageIO/ImageIO.h>
#include <math.h>
bool decode_photo(Job *j) {
    CFDataRef bytes =
        CFDataCreateWithBytesNoCopy(NULL, (const UInt8 *)j->data, j->bytes, kCFAllocatorNull);
    if (!bytes)
        return false;
    CGImageSourceRef src = CGImageSourceCreateWithData(bytes, NULL);
    CFRelease(bytes);
    if (!src)
        return false;
    int size = PHOTO_SIZE;
    CFNumberRef dimension = CFNumberCreate(NULL, kCFNumberIntType, &size);
    const void *keys[] = {kCGImageSourceCreateThumbnailFromImageAlways,
                          kCGImageSourceThumbnailMaxPixelSize,
                          kCGImageSourceCreateThumbnailWithTransform};
    const void *values[] = {kCFBooleanTrue, dimension, kCFBooleanTrue};
    CFDictionaryRef options = CFDictionaryCreate(NULL, keys, values, 3, &kCFTypeDictionaryKeyCallBacks,
                                                 &kCFTypeDictionaryValueCallBacks);
    CGImageRef image = CGImageSourceCreateThumbnailAtIndex(src, 0, options);
    CFRelease(options);
    CFRelease(dimension);
    CFRelease(src);
    if (!image)
        return false;
    unsigned char *pixels = calloc(size * size, 4);
    CGColorSpaceRef colors = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        pixels ? CGBitmapContextCreate(pixels, size, size, 8, size * 4, colors,
                                       kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big)
               : NULL;
    CGColorSpaceRelease(colors);
    if (!ctx) {
        free(pixels);
        CGImageRelease(image);
        return false;
    }
    CGContextDrawImage(ctx, CGRectMake(0, 0, size, size), image);
    CGContextRelease(ctx);
    CGImageRelease(image);
#else
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 1024
#include "external/stb_image.h"
bool decode_photo(Job *j) {
    int w, h, channels, size = PHOTO_SIZE;
    unsigned char *src =
        stbi_load_from_memory((unsigned char *)j->data, (int)j->bytes, &w, &h, &channels, 4);
    if (!src)
        return false;
    unsigned char *pixels = malloc(size * size * 4);
    if (!pixels) {
        stbi_image_free(src);
        return false;
    }
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
            memcpy(pixels + 4 * (y * size + x), src + 4 * ((y * h / size) * w + x * w / size), 4);
    stbi_image_free(src);
#endif
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            float d = hypotf(x + .5f - size / 2, y + .5f - size / 2);
            int i = (y * size + x) * 4 + 3;
            pixels[i] *= fminf(1, fmaxf(0, size / 2 + .5f - d));
        }
    free(j->data);
    j->data = (char *)pixels;
    j->bytes = size * size * 4;
    return true;
}
