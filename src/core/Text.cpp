#include "core/Text.h"

#include <filesystem>
#include <stdexcept>
#include <string>

namespace pixelgame
{
namespace
{
Font uiFont{};
bool customFontLoaded = false;
} // namespace

void LoadUiFont()
{
    std::filesystem::path fontPath =
        std::filesystem::current_path() / "assets" / "fonts" / "Roboto.ttf";
    if (!std::filesystem::exists(fontPath))
    {
#ifdef PIXELGAME_ASSET_DIR
        fontPath = std::filesystem::path(PIXELGAME_ASSET_DIR) / "fonts" /
                   "Roboto.ttf";
#endif
    }
    if (!std::filesystem::exists(fontPath))
    {
        throw std::runtime_error("Cannot find the UI font: " + fontPath.string());
    }

    uiFont = LoadFontEx(fontPath.string().c_str(), 32, nullptr, 0);
    if (uiFont.texture.id == 0)
    {
        throw std::runtime_error("Cannot load the UI font: " + fontPath.string());
    }
    SetTextureFilter(uiFont.texture, TEXTURE_FILTER_BILINEAR);
    customFontLoaded = true;
}

void UnloadUiFont()
{
    if (customFontLoaded)
    {
        UnloadFont(uiFont);
        customFontLoaded = false;
    }
}

void DrawUiText(const char* text, int posX, int posY, int fontSize, Color color)
{
    DrawTextEx(customFontLoaded ? uiFont : GetFontDefault(), text,
               Vector2{static_cast<float>(posX), static_cast<float>(posY)},
               static_cast<float>(fontSize), 1.0F, color);
}

int MeasureUiText(const char* text, int fontSize)
{
    const Vector2 size = MeasureTextEx(
        customFontLoaded ? uiFont : GetFontDefault(), text,
        static_cast<float>(fontSize), 1.0F);
    return static_cast<int>(size.x);
}
} // namespace pixelgame
