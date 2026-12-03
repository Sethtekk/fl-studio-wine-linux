// Smallest known trigger for Wine bug 60115: a figure whose last two
// vertices only differ in the sign of zero. Unpatched Wine (11.23 and
// earlier) overflows the stack in d2d_cdt_insert_segment(); the patched
// d2d1 prints "Close: 00000000". Serum 2 draws the same kind of path
// (881 points, all y = -0.0 except the last) when its wavetable editor opens.
//   x86_64-w64-mingw32-g++ -O2 d2d1_signed_zero.cpp -o d2d1_signed_zero.exe -ld2d1 -static
#include <windows.h>
#include <d2d1.h>
#include <stdio.h>
int main()
{
    ID2D1Factory *f; ID2D1PathGeometry *g; ID2D1GeometrySink *s;
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &f);
    f->CreatePathGeometry(&g);
    g->Open(&s);
    s->SetFillMode(D2D1_FILL_MODE_WINDING);
    s->BeginFigure(D2D1::Point2F(0.0f, 0.0f), D2D1_FIGURE_BEGIN_FILLED);
    s->AddLine(D2D1::Point2F(1.0f, -0.0f));
    s->AddLine(D2D1::Point2F(2.0f, -0.0f));
    s->AddLine(D2D1::Point2F(2.0f, 0.0f));
    s->EndFigure(D2D1_FIGURE_END_CLOSED);
    printf("Close: %08lx\n", (long)s->Close());
}
