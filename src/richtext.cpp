// Text the bundled font cannot draw by itself (emoji, other scripts). GDI+ shows those as
// boxes, so DirectWrite lays them out, borrowing Windows fonts and keeping emoji in colour.
#include "draw.h"
#include <d2d1.h>
#include <dwrite_3.h>
#include <wincodec.h>
#include <cmath>

namespace {
    ID2D1Factory* d2d = nullptr;
    IDWriteFactory5* write = nullptr;
    IWICImagingFactory* wic = nullptr;
    IDWriteFontCollection1* nunito = nullptr;

    template <class T> void Release(T*& object) { if (object) object->Release(); object = nullptr; }

    // The same Nunito files GDI+ uses, handed to DirectWrite from memory.
    void LoadNunito()
    {
        IDWriteInMemoryFontFileLoader* loader = nullptr;
        IDWriteFontSetBuilder* builder = nullptr;
        IDWriteFontSetBuilder1* files = nullptr;
        IDWriteFontSet* set = nullptr;
        if (SUCCEEDED(write->CreateInMemoryFontFileLoader(&loader)) && SUCCEEDED(write->RegisterFontFileLoader(loader)) &&
            SUCCEEDED(write->CreateFontSetBuilder(&builder)) && SUCCEEDED(builder->QueryInterface(&files)))
        {
            for (int id = 101; id <= 102; id++)
            {
                HRSRC found = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
                if (!found) continue;
                IDWriteFontFile* file = nullptr;
                if (SUCCEEDED(loader->CreateInMemoryFontFileReference(write, LockResource(LoadResource(nullptr, found)),
                        SizeofResource(nullptr, found), nullptr, &file)))
                    files->AddFontFile(file);
                Release(file);
            }
            if (SUCCEEDED(files->CreateFontSet(&set))) write->CreateFontCollectionFromFontSet(set, &nunito);
        }
        // The loader stays registered for as long as the program runs.
        Release(set); Release(files); Release(builder);
    }

    bool Ready()
    {
        static bool tried = false;
        if (!tried)
        {
            tried = true;
            D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d);
            DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory5), reinterpret_cast<IUnknown**>(&write));
            CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
            if (write) LoadNunito();
        }
        return d2d && write && wic;
    }
}

bool Draw::NeedsRich(const std::wstring& text)
{
    for (wchar_t c : text)
        if ((c >= 0x2190 && c <= 0x2BFF) || c >= 0x2E80) return true;   // symbols, CJK, surrogate pairs
    return false;
}

bool Draw::Rich(Graphics& g, const std::wstring& text, float pixels, bool bold, const RectF& area,
                const Color& colour, StringAlignment align, bool wrap)
{
    int width = (int)std::ceil(area.Width) + 1, height = (int)std::ceil(area.Height) + 1;
    if (width < 2 || height < 2 || !Ready()) return false;

    IWICBitmap* surface = nullptr;
    ID2D1RenderTarget* target = nullptr;
    ID2D1SolidColorBrush* brush = nullptr;
    IDWriteTextFormat* format = nullptr;
    IDWriteInlineObject* ellipsis = nullptr;
    bool drawn = false;

    D2D1_RENDER_TARGET_PROPERTIES properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    if (SUCCEEDED(wic->CreateBitmap(width, height, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &surface)) &&
        SUCCEEDED(d2d->CreateWicBitmapRenderTarget(surface, properties, &target)) &&
        SUCCEEDED(target->CreateSolidColorBrush(D2D1::ColorF(colour.GetR() / 255.0f, colour.GetG() / 255.0f,
                                                             colour.GetB() / 255.0f), &brush)) &&
        SUCCEEDED(write->CreateTextFormat(nunito ? L"Nunito" : L"Segoe UI", nunito,
            bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, pixels, L"", &format)))
    {
        format->SetTextAlignment(align == StringAlignmentCenter ? DWRITE_TEXT_ALIGNMENT_CENTER :
                                 align == StringAlignmentFar ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
        format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        format->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        DWRITE_TRIMMING trimming = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
        if (SUCCEEDED(write->CreateEllipsisTrimmingSign(format, &ellipsis))) format->SetTrimming(&trimming, ellipsis);

        target->BeginDraw();
        target->Clear(D2D1::ColorF(0, 0, 0, 0));
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        target->DrawText(text.c_str(), (UINT32)text.size(), format, D2D1::RectF(0, 0, area.Width, area.Height), brush,
                         (D2D1_DRAW_TEXT_OPTIONS)(D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT | D2D1_DRAW_TEXT_OPTIONS_CLIP));
        std::vector<BYTE> pixelsOut((size_t)width * height * 4);
        if (SUCCEEDED(target->EndDraw()) &&
            SUCCEEDED(surface->CopyPixels(nullptr, width * 4, (UINT)pixelsOut.size(), pixelsOut.data())))
        {
            // Faded here rather than by the brush, which colour emoji ignore.
            ColorMatrix fade = {{ {1,0,0,0,0}, {0,1,0,0,0}, {0,0,1,0,0}, {0,0,0,colour.GetA() / 255.0f,0}, {0,0,0,0,1} }};
            ImageAttributes attributes;
            attributes.SetColorMatrix(&fade);
            Bitmap image(width, height, width * 4, PixelFormat32bppPARGB, pixelsOut.data());
            g.DrawImage(&image, RectF(area.X, area.Y, (float)width, (float)height), 0, 0, (float)width, (float)height,
                        UnitPixel, &attributes);
            drawn = true;
        }
    }
    Release(ellipsis); Release(format); Release(brush); Release(target); Release(surface);
    return drawn;
}
