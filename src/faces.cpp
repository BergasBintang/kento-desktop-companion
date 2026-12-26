#include "draw.h"

const wchar_t* const Faces::Names[Faces::Count] = { L"Cat", L"Rounded", L"Eyes only", L"Antenna", L"Visor" };

namespace {
    // How each face is written in face.txt, in the order of the Face enum.
    const wchar_t* const Keys[Faces::Count] = { L"Cat", L"Rounded", L"Eyes", L"Antenna", L"Visor" };

    std::wstring Record() { return DataFolder() + L"\\face.txt"; }

    Face Load()
    {
        std::vector<std::wstring> lines;
        if (ReadLines(Record(), lines) && !lines.empty())
            for (int i = 0; i < Faces::Count; i++)
                if (Trim(lines[0]) == Keys[i]) return (Face)i;
        return Face::Cat;
    }

    Face& Chosen()
    {
        static Face face = Load();
        return face;
    }

    // Two soft round ears and a rounded chin.
    void Cat(GraphicsPath& path)
    {
        path.AddBezier(-20.0f, -4.0f, -20.0f, -8.0f, -20.0f, -10.0f, -19.5f, -11.5f);   // left cheek, going up
        path.AddBezier(-19.5f, -11.5f, -18.0f, -17.0f, -13.0f, -16.0f, -8.0f, -11.0f);  // left ear
        path.AddBezier(-8.0f, -11.0f, -3.0f, -12.0f, 3.0f, -12.0f, 8.0f, -11.0f);       // top of the head
        path.AddBezier(8.0f, -11.0f, 13.0f, -16.0f, 18.0f, -17.0f, 19.5f, -11.5f);      // right ear
        path.AddBezier(19.5f, -11.5f, 20.0f, -10.0f, 20.0f, -8.0f, 20.0f, -4.0f);
        path.AddLine(20.0f, -4.0f, 20.0f, 4.0f);
        path.AddBezier(20.0f, 4.0f, 20.0f, 10.0f, 16.0f, 14.0f, 10.0f, 14.0f);          // chin
        path.AddLine(10.0f, 14.0f, -10.0f, 14.0f);
        path.AddBezier(-10.0f, 14.0f, -16.0f, 14.0f, -20.0f, 10.0f, -20.0f, 4.0f);
        path.CloseFigure();
    }
}

Face Faces::Current() { return Chosen(); }

void Faces::Choose(Face face)
{
    Chosen() = face;
    EnsureDataFolder();
    WriteLines(Record(), { Keys[(int)face] });
}

float Faces::EyeDrop(Face face)
{
    return face == Face::Cat ? 1.0f : face == Face::Antenna ? 3.0f : 0.0f;
}

void Faces::Draw(Graphics& g, Face face, float x, float y, float scale, const Color& colour)
{
    if (face == Face::Eyes) return;
    GraphicsState state = g.Save();
    g.TranslateTransform(x, y);
    g.ScaleTransform(scale, scale);

    Pen pen(colour, 1.6f);
    pen.SetLineJoin(LineJoinRound);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    SolidBrush brush(colour);
    GraphicsPath path;
    switch (face)
    {
    case Face::Cat:
        Cat(path);
        g.DrawPath(&pen, &path);
        break;
    case Face::Rounded:
        ::Draw::RoundedPath(path, -21, -14, 42, 28, 9);
        g.DrawPath(&pen, &path);
        break;
    case Face::Antenna:
        ::Draw::RoundedPath(path, -19, -9, 38, 24, 8);
        g.DrawPath(&pen, &path);
        g.DrawLine(&pen, 0, -9, 0, -14);
        g.FillEllipse(&brush, -2, -18, 4, 4);
        break;
    case Face::Visor:
        ::Draw::RoundedPath(path, -23, -11, 46, 22, 11);
        g.FillPath(&brush, &path);
        break;
    default:
        break;
    }
    g.Restore(state);
}
