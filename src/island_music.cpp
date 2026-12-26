// The Music tab: what Windows says is playing, and the buttons for it.
#include "island.h"
#include "media.h"
#include <cmath>
#include <shlwapi.h>

// Previous, play or pause, next: centres in window pixels.
PointF Island::MusicButton(int i) const
{
    return PointF(PanelLeft() + (108 + i * 44) * scale, 144 * scale);
}

int Island::MusicButtonAt(POINT at) const
{
    if (tab != Tab::Music || editing || !Media::Now().present) return -1;
    for (int i = 0; i < 3; i++)
    {
        PointF c = MusicButton(i);
        if (std::hypot(at.x - c.X, at.y - c.Y) <= 17 * scale) return i;
    }
    return -1;
}

// Keeps a copy of the song's picture, made again only when the song changes.
void Island::LoadArt(const std::vector<unsigned char>& bytes)
{
    art.reset();
    if (bytes.empty()) return;
    IStream* stream = SHCreateMemStream(bytes.data(), (UINT)bytes.size());
    if (!stream) return;
    {
        Bitmap loaded(stream);
        if (loaded.GetLastStatus() == Ok && loaded.GetWidth() > 0)
        {
            art.reset(new Bitmap(loaded.GetWidth(), loaded.GetHeight(), PixelFormat32bppPARGB));
            Graphics copy(art.get());
            copy.DrawImage(&loaded, 0, 0, loaded.GetWidth(), loaded.GetHeight());
        }
    }
    stream->Release();
}

void Island::DrawMusic(Graphics& g, int alpha)
{
    float u = scale, left = PanelLeft(), width = Inner * u;
    Playing now = Media::Now();
    if (now.track != artTrack)
    {
        artTrack = now.track;
        LoadArt(now.art);
    }
    if (!now.present)
    {
        Text(g, L"Nothing is playing", 12, false, RectF(left, 100 * u, width, 40 * u), (int)(alpha * 0.5f),
             StringAlignmentCenter);
        return;
    }

    RectF picture(left, 80 * u, 82 * u, 82 * u);
    GraphicsPath path;
    Draw::SquirclePath(path, picture.X, picture.Y, picture.Width, picture.Height, 16 * u);
    if (art)
    {
        // Cropped to a square from the middle, and faded with the island.
        float side = (float)std::min(art->GetWidth(), art->GetHeight());
        ColorMatrix fade = { { { 1, 0, 0, 0, 0 }, { 0, 1, 0, 0, 0 }, { 0, 0, 1, 0, 0 },
                               { 0, 0, 0, alpha / 255.0f, 0 }, { 0, 0, 0, 0, 1 } } };
        ImageAttributes faded;
        faded.SetColorMatrix(&fade);
        GraphicsState saved = g.Save();
        g.SetClip(&path, CombineModeIntersect);
        g.DrawImage(art.get(), picture, (art->GetWidth() - side) / 2, (art->GetHeight() - side) / 2, side, side,
                    UnitPixel, &faded);
        g.Restore(saved);
    }
    else
    {
        SolidBrush blank(Fade(Palette::Cream, alpha / 14));
        g.FillPath(&blank, &path);
    }

    float x = left + 92 * u, room = width - 92 * u;
    Text(g, now.title.empty() ? L"Unknown" : now.title, 12.5f, true, RectF(x, 82 * u, room, 20 * u), alpha,
         StringAlignmentNear);
    Text(g, now.artist, 11, false, RectF(x, 101 * u, room, 18 * u), (int)(alpha * 0.65f), StringAlignmentNear);

    SolidBrush ink(Fade(Palette::Cream, alpha));
    for (int i = 0; i < 3; i++)
    {
        PointF c = MusicButton(i);
        float s = (i == 1 ? 8.0f : 6.0f) * u;
        if (i == overMusic)
        {
            SolidBrush lit(Fade(Palette::Cream, alpha / 6));
            g.FillEllipse(&lit, c.X - 16 * u, c.Y - 16 * u, 32 * u, 32 * u);
        }
        auto triangle = [&](float at, float way) {
            PointF points[] = { { at - way * s / 2, c.Y - s * 0.75f }, { at + way * s * 0.75f, c.Y },
                                { at - way * s / 2, c.Y + s * 0.75f } };
            g.FillPolygon(&ink, points, 3);
        };
        if (i == 1 && now.playing)
        {
            g.FillRectangle(&ink, c.X - s * 0.65f, c.Y - s * 0.75f, s * 0.45f, s * 1.5f);
            g.FillRectangle(&ink, c.X + s * 0.2f, c.Y - s * 0.75f, s * 0.45f, s * 1.5f);
        }
        else if (i == 1) triangle(c.X, 1);
        else
        {
            float way = i == 0 ? -1.0f : 1.0f;
            triangle(c.X - way * 2 * u, way);
            g.FillRectangle(&ink, c.X + way * s * 0.8f - u, c.Y - s * 0.75f, 2 * u, s * 1.5f);
        }
    }
}
