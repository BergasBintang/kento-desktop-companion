// Windows' own list of what is playing (the one behind the volume popup), through C++/WinRT.
#include "media.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

using namespace winrt::Windows::Media::Control;
using namespace winrt::Windows::Storage::Streams;

namespace {
    // Never destroyed: the thread may still be using them while the program ends.
    std::mutex& lock = *new std::mutex;
    std::condition_variable& wake = *new std::condition_variable;
    Playing& latest = *new Playing;
    Media::Command asked = Media::Command::None;
    std::atomic<bool> wanted{ false };  // the picture too
    bool poked = false;
    bool started = false;

    std::vector<unsigned char> Picture(const IRandomAccessStreamReference& from)
    {
        std::vector<unsigned char> bytes;
        if (!from) return bytes;
        auto stream = from.OpenReadAsync().get();
        unsigned long long size = stream.Size();
        if (size == 0 || size > 8 * 1024 * 1024) return bytes;
        Buffer buffer((uint32_t)size);
        auto read = stream.ReadAsync(buffer, (uint32_t)size, InputStreamOptions::None).get();
        bytes.assign(read.data(), read.data() + read.Length());
        return bytes;
    }

    void Run()
    {
        winrt::init_apartment();
        GlobalSystemMediaTransportControlsSessionManager manager{ nullptr };
        for (;;)
        {
            Media::Command command;
            {
                std::unique_lock<std::mutex> held(lock);
                wake.wait_for(held, std::chrono::seconds(1), [] { return poked || asked != Media::Command::None; });
                poked = false;
                command = asked;
                asked = Media::Command::None;
            }
            Playing now;
            try
            {
                if (!manager) manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
                auto session = manager.GetCurrentSession();
                if (session)
                {
                    if (command == Media::Command::Previous) session.TrySkipPreviousAsync().get();
                    if (command == Media::Command::PlayPause) session.TryTogglePlayPauseAsync().get();
                    if (command == Media::Command::Next) session.TrySkipNextAsync().get();

                    auto properties = session.TryGetMediaPropertiesAsync().get();
                    now.present = true;
                    now.playing = session.GetPlaybackInfo().PlaybackStatus() ==
                                  GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
                    now.title = properties.Title();
                    now.artist = properties.Artist();
                    try { if (wanted) now.art = Picture(properties.Thumbnail()); }
                    catch (...) {} // some players offer a picture they cannot give
                }
            }
            catch (...) { manager = nullptr; } // the player closed in the middle; ask again next time

            std::lock_guard<std::mutex> held(lock);
            bool changed = now.title != latest.title || now.artist != latest.artist || now.art != latest.art;
            now.track = latest.track + (changed ? 1 : 0);
            latest = std::move(now);
        }
    }
}

void Media::Watch(bool pictures)
{
    {
        std::lock_guard<std::mutex> held(lock);
        if (started && wanted == pictures) return;
        wanted = pictures;
        poked = true;
        if (!started)
        {
            started = true;
            std::thread(Run).detach();
        }
    }
    wake.notify_all();
}

Playing Media::Now()
{
    std::lock_guard<std::mutex> held(lock);
    return latest;
}

void Media::Send(Command command)
{
    {
        std::lock_guard<std::mutex> held(lock);
        asked = command;
    }
    wake.notify_all();
}
