// Implementacion de stb_image para PNG + JPEG (el splash permite un fondo .jpg).
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_HDR
#define STBI_NO_TGA
#define STBI_NO_PIC
#define STBI_NO_PNM
#define STBI_NO_BMP
#define STBI_NO_GIF
#define STBI_NO_PSD
#include "Framework/stb_image.h"
