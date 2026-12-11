#include "core/Game.h"

#include <exception>
#include <iostream>

int main()
{
    try
    {
        pixelgame::Game game;
        game.Run();
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "PixelGame could not start: " << error.what() << '\n';
        return 1;
    }
}
