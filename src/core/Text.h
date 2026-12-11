#pragma once

#include "raylib.h"

namespace pixelgame
{
void LoadUiFont();
void UnloadUiFont();
void DrawUiText(const char* text, int posX, int posY, int fontSize, Color color);
int MeasureUiText(const char* text, int fontSize);
} // namespace pixelgame
