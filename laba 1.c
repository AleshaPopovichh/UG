#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#pragma pack(push, 1)
typedef struct {
    uint16_t bfType;
    uint32_t bfSize;
    uint16_t bfReserved1;
    uint16_t bfReserved2;
    uint32_t bfOffBits;
} BITMAPFILEHEADER;

typedef struct {
    uint32_t biSize;
    int32_t  biWidth;
    int32_t  biHeight;
    uint16_t biPlanes;
    uint16_t biBitCount;
    uint32_t biCompression;
    uint32_t biSizeImage;
    int32_t  biXPelsPerMeter;
    int32_t  biYPelsPerMeter;
    uint32_t biClrUsed;
    uint32_t biClrImportant;
} BITMAPINFOHEADER;
#pragma pack(pop)

typedef struct {
    int width;
    int height;
    float *data; // RGB, [0..1]
} Image;

static float clamp(float v) {
    if (v < 0) return 0;
    if (v > 1) return 1;
    return v;
}

Image *image_create(int w, int h) {
    Image *img = malloc(sizeof(Image));
    if (!img) return NULL;
    img->width = w;
    img->height = h;
    img->data = calloc(w * h * 3, sizeof(float));
    if (!img->data) {
        free(img);
        return NULL;
    }
    return img;
}

void image_free(Image *img) {
    if (!img) return;
    free(img->data);
    free(img);
}

Image *bmp_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "Cannot open file: %s\n", path);
        return NULL;
    }

    BITMAPFILEHEADER fh;
    BITMAPINFOHEADER ih;

    if (fread(&fh, sizeof(fh), 1, f) != 1) {
        fprintf(stderr, "Cannot read BMP header\n");
        fclose(f);
        return NULL;
    }
    
    if (fread(&ih, sizeof(ih), 1, f) != 1) {
        fprintf(stderr, "Cannot read DIB header\n");
        fclose(f);
        return NULL;
    }

    // ПРОВЕРКА СИГНАТУРЫ И ФОРМАТА
    if (fh.bfType != 0x4D42 || ih.biBitCount != 24 || ih.biCompression != 0) {
        fprintf(stderr, "Invalid BMP format. Only 24-bit uncompressed BMP supported\n");
        fclose(f);
        return NULL;
    }

    Image *img = image_create(ih.biWidth, abs(ih.biHeight));
    if (!img) {
        fclose(f);
        return NULL;
    }

    int padding = (4 - (img->width * 3) % 4) % 4;
    int flipped = ih.biHeight > 0;

    fseek(f, fh.bfOffBits, SEEK_SET);

    for (int y = 0; y < img->height; y++) {
        int row = flipped ? img->height - 1 - y : y;
        for (int x = 0; x < img->width; x++) {
            uint8_t bgr[3];
            if (fread(bgr, 1, 3, f) != 3) {
                fprintf(stderr, "Error reading pixel data\n");
                image_free(img);
                fclose(f);
                return NULL;
            }
            int idx = (row * img->width + x) * 3;
            img->data[idx + 0] = bgr[2] / 255.0f;
            img->data[idx + 1] = bgr[1] / 255.0f;
            img->data[idx + 2] = bgr[0] / 255.0f;
        }
        if (padding > 0) {
            fseek(f, padding, SEEK_CUR);
        }
    }

    fclose(f);
    return img;
}

int bmp_save(const char *path, const Image *img) {
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "Cannot create file: %s\n", path);
        return 0;
    }

    int padding = (4 - (img->width * 3) % 4) % 4;
    int rowSize = img->width * 3 + padding;

    BITMAPFILEHEADER fh = {
        .bfType = 0x4D42,
        .bfSize = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + rowSize * img->height,
        .bfReserved1 = 0,
        .bfReserved2 = 0,
        .bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)
    };

    BITMAPINFOHEADER ih = {
        .biSize = sizeof(BITMAPINFOHEADER),
        .biWidth = img->width,
        .biHeight = img->height,
        .biPlanes = 1,
        .biBitCount = 24,
        .biCompression = 0,
        .biSizeImage = rowSize * img->height,
        .biXPelsPerMeter = 2835,
        .biYPelsPerMeter = 2835,
        .biClrUsed = 0,
        .biClrImportant = 0
    };

    if (fwrite(&fh, sizeof(fh), 1, f) != 1) {
        fclose(f);
        return 0;
    }
    
    if (fwrite(&ih, sizeof(ih), 1, f) != 1) {
        fclose(f);
        return 0;
    }

    for (int y = img->height - 1; y >= 0; y--) {
        for (int x =0;x < img->width; x++) {
            int idx = (y * img->width + x) * 3;
            uint8_t bgr[3] = {
                (uint8_t)(clamp(img->data[idx + 2]) * 255),
                (uint8_t)(clamp(img->data[idx + 1]) * 255),
                (uint8_t)(clamp(img->data[idx + 0]) * 255)
            };
            if (fwrite(bgr, 1, 3, f) != 3) {
                fclose(f);
                return 0;
            }
        }
        if (padding > 0) {
            uint8_t pad[4] = {0};
            if (fwrite(pad, 1, padding, f) != padding) {
                fclose(f);
                return 0;
            }
        }
    }

    fclose(f);
    return 1;
}

/* ===== ФИЛЬТРЫ ===== */

void filter_grayscale(Image *img) {
    for (int i = 0; i < img->width * img->height; i++) {
        float r = img->data[i*3+0];
        float g = img->data[i*3+1];
        float b = img->data[i*3+2];
        float y = 0.299f*r + 0.587f*g + 0.114f*b;
        img->data[i*3+0] = y;
        img->data[i*3+1] = y;
        img->data[i*3+2] = y;
    }
}

void filter_negative(Image *img) {
    for (int i = 0; i < img->width * img->height * 3; i++)
        img->data[i] = 1.0f - img->data[i];
}

void filter_crop(Image **img, int w, int h) {
    if (w <= 0 || h <= 0) {
        fprintf(stderr, "Invalid crop dimensions\n");
        return;
    }
    
    if (w > (*img)->width) w = (*img)->width;
    if (h > (*img)->height) h = (*img)->height;

    Image *out = image_create(w, h);
    if (!out) {
        fprintf(stderr, "Memory allocation failed for crop\n");
        return;
    }
    
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int src_idx = (y * (*img)->width + x) * 3;
            int dst_idx = (y * w + x) * 3;
            out->data[dst_idx + 0] = (*img)->data[src_idx + 0];
            out->data[dst_idx + 1] = (*img)->data[src_idx + 1];
            out->data[dst_idx + 2] = (*img)->data[src_idx + 2];
        }
    }

    image_free(*img);
    *img = out;
}

float get_pixel(const Image *img, int x, int y, int c) {
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= img->width) x = img->width - 1;
    if (y >= img->height) y = img->height - 1;
    return img->data[(y * img->width + x) * 3 + c];
}

void apply_matrix(Image *img, float m[3][3]) {
    Image *tmp = image_create(img->width, img->height);
    if (!tmp) return;
    
    for (int y = 0; y < img->height; y++) {
        for (int x = 0; x < img->width; x++) {
            for (int c = 0; c < 3; c++) {
                float s = 0;
                for (int dy = -1; dy <= 1; dy++) {
                    for (int dx = -1; dx <= 1; dx++) {
                        s += m[dy+1][dx+1] * get_pixel(img, x+dx, y+dy, c);
                    }
                }
                tmp->data[(y * img->width + x) * 3 + c] = clamp(s);
            }
        }
    }
    memcpy(img->data, tmp->data, img->width * img->height * 3 * sizeof(float));
    image_free(tmp);
}

void filter_sharp(Image *img) {
    float m[3][3] = {
        { 0, -1,  0},
        {-1,  5, -1},
        { 0, -1,  0}
    };
    apply_matrix(img, m);
}

void filter_edge(Image *img, float t) {
    filter_grayscale(img);
    float m[3][3] = {
        { 0, -1,  0},
        {-1,  4, -1},
        { 0, -1,  0}
    };
    apply_matrix(img, m);
    for (int i = 0; i < img->width * img->height; i++) {
        float v = img->data[i*3] > t ? 1.0f : 0.0f;
        img->data[i*3+0] = v;
        img->data[i*3+1] = v;
        img->data[i*3+2] = v;
    }
}

void filter_blur(Image *img, float sigma) {
    if (sigma <= 0) return;
    
    int r = (int)ceil(3 * sigma);
    int size = 2*r + 1;
    float *k = malloc(size * size * sizeof(float));
    if (!k) return;
    
    float sum = 0;

    for (int y = -r; y <= r; y++) {
        for (int x = -r; x <= r; x++) {
            float v = expf(-(x*x + y*y)/(2*sigma*sigma));
            k[(y+r)*size + (x+r)] = v;
            sum += v;
        }
    }

    for (int i = 0; i < size*size; i++) k[i] /= sum;

    Image *tmp = image_create(img->width, img->height);
    if (!tmp) {
        free(k);
        return;
    }

    for (int y = 0; y < img->height; y++) {
        for (int x = 0; x < img->width; x++) {
            for (int c = 0; c < 3; c++) {
                float s = 0;
                for (int dy = -r; dy <= r; dy++) {
                    for (int dx = -r; dx <= r; dx++) {
                        s += k[(dy+r)*size + (dx+r)] *
                             get_pixel(img, x+dx, y+dy, c);
                    }
                }
                tmp->data[(y*img->width + x)*3 + c] = clamp(s);
            }
        }
    }

    memcpy(img->data, tmp->data, img->width * img->height * 3 * sizeof(float));
    image_free(tmp);
    free(k);
}

/* ===== ОСНОВНАЯ ПРОГРАММА ===== */

void help(void) {
    printf("Использование:\n");
    printf("image_craft input.bmp output.bmp [фильтры]\n");
    printf("\nФильтры:\n");
    printf("  -crop W H      Обрезать до WxH пикселей\n");
    printf("  -gs            Оттенки серого\n");
    printf("  -neg           Негатив\n");
    printf("  -sharp         Повышение резкости\n");
    printf("  -edge T        Выделение границ с порогом T\n");
    printf("  -blur S        Размытие с сигмой S\n");
    printf("\nПример:\n");
    printf("  image_craft in.bmp out.bmp -crop 800 600 -gs -blur 0.5\n");
}

int main(int argc, char **argv) {
    if (argc < 3) {
        help();
        return 0;
    }

    Image *img = bmp_load(argv[1]);
    if (!img) {
        fprintf(stderr, "Ошибка загрузки изображения: %s\n", argv[1]);
        return 1;
    }

    int i = 3;
    while (i < argc) {
        if (strcmp(argv[i], "-crop") == 0) {
            if (i + 2 >= argc) {
                fprintf(stderr, "Ошибка: для -crop нужны W и H\n");
                break;
            }
            int w = atoi(argv[i+1]);
            int h = atoi(argv[i+2]);
            filter_crop(&img, w, h);
            i += 3;
        }
        else if (strcmp(argv[i], "-gs") == 0) {
            filter_grayscale(img);
            i++;
        }
        else if (strcmp(argv[i], "-neg") == 0) {
            filter_negative(img);
            i++;
        }
        else if (strcmp(argv[i], "-sharp") == 0) {
            filter_sharp(img);
            i++;
        }
        else if (strcmp(argv[i], "-edge") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Ошибка: для -edge нужен порог T\n");
                break;
            }
            float t = atof(argv[i+1]);
            filter_edge(img, t);
            i += 2;
        }
        else if (strcmp(argv[i], "-blur") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Ошибка: для -blur нужна сигма S\n");
                break;
            }
            float sigma = atof(argv[i+1]);
            filter_blur(img, sigma);
            i += 2;
        }
        else {
            fprintf(stderr, "Неизвестный фильтр: %s\n", argv[i]);
            i++;
        }
    }

    if (!bmp_save(argv[2], img)) {
        fprintf(stderr, "Ошибка сохранения изображения: %s\n", argv[2]);
        image_free(img);
        return 1;
    }
    
    printf("Изображение успешно обработано и сохранено в %s\n", argv[2]);
    image_free(img);
    return 0;
}