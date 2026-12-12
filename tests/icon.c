#include <raylib.h>
#include <math.h>
int main(void) {
    Image image = GenImageColor(1024, 1024, BLANK);
    for (int y = 0; y < 1024; y++)
        for (int x = 0; x < 1024; x++) {
            int a = fmaxf(0, fabsf(x - 512) - 245), b = fmaxf(0, fabsf(y - 512) - 245);
            if (a * a + b * b < 195 * 195) {
                float t = (x + y) / 2048.f;
                ImageDrawPixel(&image, x, y, (Color){134 - 87 * t, 243 - 44 * t, 206 - 29 * t, 255});
            }
        }
    Color c = {11, 30, 35, 255};
    for (int i = 0; i <= 380; i++) {
        ImageDrawCircle(&image, 361, 322 + i, 29, c);
        ImageDrawCircle(&image, 663, 322 + i / 3, 29, c);
        ImageDrawCircle(&image, 361 + 302 * i / 380, 604 - 156 * i / 380, 29, c);
    }
    ImageDrawCircle(&image, 361, 322, 88, c);
    ImageDrawCircle(&image, 361, 702, 88, c);
    ImageDrawCircle(&image, 663, 322, 88, c);
    ExportImage(image, "deps/icon.png");
    UnloadImage(image);
    return 0;
}
