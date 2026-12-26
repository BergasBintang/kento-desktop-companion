// Nunito, carried inside the program so nothing needs installing (licence: fonts\OFL.txt).
#include "draw.h"

namespace {
    FontFamily* medium = nullptr;
    FontFamily* bold = nullptr;

    void Add(PrivateFontCollection& collection, int id)
    {
        HRSRC found = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
        if (!found) return;
        void* bytes = LockResource(LoadResource(nullptr, found)); // stays valid while the program runs
        collection.AddMemoryFont(bytes, (INT)SizeofResource(nullptr, found));
    }
}

void Draw::LoadFonts()
{
    // Kept until the program ends.
    PrivateFontCollection* collection = new PrivateFontCollection();
    Add(*collection, 101);
    Add(*collection, 102);

    FontFamily families[8];
    int found = 0;
    collection->GetFamilies(8, families, &found);
    for (int i = 0; i < found; i++)
    {
        wchar_t name[LF_FACESIZE] = L"";
        families[i].GetFamilyName(name);
        if (wcscmp(name, L"Nunito Medium") == 0) medium = families[i].Clone();
        if (wcscmp(name, L"Nunito") == 0) bold = families[i].Clone();
    }
}

const FontFamily* Draw::Family(bool wantBold)
{
    FontFamily* family = wantBold ? bold : medium;
    return family ? family : FontFamily::GenericSansSerif();
}
