// What Windows says is playing, read on a thread of its own (media.cpp).
#pragma once
#include <string>
#include <vector>

struct Playing
{
    bool present = false, playing = false;
    std::wstring title, artist;
    std::vector<unsigned char> art;     // the picture's file bytes; empty when there is none
    unsigned track = 0;                 // goes up when the title, artist or picture changes
};

namespace Media {
    enum class Command { None, Previous, PlayPause, Next };

    void Watch(bool pictures);          // starts the thread; the picture is only read when asked for
    Playing Now();
    void Send(Command command);
}
