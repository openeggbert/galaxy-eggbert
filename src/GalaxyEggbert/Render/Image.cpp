#include <GalaxyEggbert/Render/Image.hpp>

#include <SDL3/SDL.h>

#include <cstring>
#include <memory>
#include <stdexcept>
#include <utility>

namespace GalaxyEggbert::Render
{
    namespace
    {
        using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

        [[noreturn]] void Fail(const char* what, const std::string& path)
        {
            throw std::runtime_error(std::string(what) + " " + path + ": " + SDL_GetError());
        }
    }

    Image::Image(int columns, int rows, Math::Color fill)
        : width(columns), height(rows), pixels(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows), fill)
    {
    }

    Image::Image(int columns, int rows, std::vector<Math::Color> colors)
        : width(columns), height(rows), pixels(std::move(colors))
    {
        if (pixels.size() != static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows))
        {
            throw std::invalid_argument("Image: the number of pixels does not match the size");
        }
    }

    Image LoadPng(const std::string& path)
    {
        const Surface file(SDL_LoadPNG(path.c_str()), SDL_DestroySurface);
        if (!file)
        {
            Fail("Cannot read the picture", path);
        }
        const Surface rgba(SDL_ConvertSurface(file.get(), SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
        if (!rgba)
        {
            Fail("Cannot convert the picture", path);
        }
        Image image(rgba->w, rgba->h);
        const std::size_t rowBytes = static_cast<std::size_t>(rgba->w) * sizeof(Math::Color);
        for (int y = 0; y < rgba->h; ++y)
        {
            const auto* row = static_cast<const std::byte*>(rgba->pixels) + static_cast<std::ptrdiff_t>(y) * rgba->pitch;
            std::memcpy(&image.At(0, y), row, rowBytes);
        }
        return image;
    }

    void SavePng(const Image& image, const std::string& path)
    {
        std::vector<Math::Color> pixels = image.pixels;
        for (Math::Color& pixel : pixels)
        {
            if (pixel.a == 0)
            {
                pixel = {}; // the colour of a pixel nobody can see
            }
        }
        const Surface surface(SDL_CreateSurfaceFrom(image.width, image.height, SDL_PIXELFORMAT_RGBA32, pixels.data(),
                                                    image.width * static_cast<int>(sizeof(Math::Color))),
                              SDL_DestroySurface);
        if (!surface || !SDL_SavePNG(surface.get(), path.c_str()))
        {
            Fail("Cannot write the picture", path);
        }
    }
}
