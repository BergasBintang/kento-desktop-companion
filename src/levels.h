// Volume, microphone and brightness: noticing changes, and keeping Windows' own popup out of the way.
#pragma once
#include "common.h"
#include <mmdeviceapi.h>
#include <endpointvolume.h>

enum class LevelKind { Volume, Microphone, Brightness, Keyboard };

struct Level
{
    LevelKind kind;
    int percent;
    bool muted;
};

// Reads the default speaker and microphone.
class Audio
{
public:
    // True when the speaker changed since the last call; the same for the microphone's mute.
    bool SpeakerChanged();
    bool MicrophoneChanged();
    Level Speaker() const { return { LevelKind::Volume, volume, muted }; }
    Level Microphone() const { return { LevelKind::Microphone, micVolume, micMuted }; }

private:
    IAudioEndpointVolume* speaker = nullptr;
    IAudioEndpointVolume* microphone = nullptr;
    ULONGLONG speakerFound = 0, microphoneFound = 0;
    int volume = -1, micVolume = 0, micMute = -1;
    bool muted = false, micMuted = false;

    void Find(IAudioEndpointVolume*& device, ULONGLONG& found, EDataFlow flow, bool& fresh);
};

// The keyboard backlight of an ASUS laptop, read through ASUS's own driver. Only ever read.
class KeyboardLight
{
public:
    static const int Steps = 3;
    bool Changed();                 // true when the level moved since the last call
    Level Now() const { return { LevelKind::Keyboard, level * 100 / Steps, level == 0 }; }

private:
    HANDLE driver = nullptr;        // INVALID_HANDLE_VALUE on other laptops
    int level = -1;
};

// Hides the Windows (and ASUS) popups while the island is showing the same thing.
namespace SystemPopup {
    void Hide(float scale);     // call repeatedly while the island shows a level
    void Restore();             // puts back everything that was hidden
    void Prepare();             // lets the helper find its signal before the first popup
}
