// Renders line joins and caps with different stroke styles into a PPM image (960x720).
// Usage: d2d1_stroke_test.exe out.ppm
#include <windows.h>
#include <d2d1.h>
#include <wincodec.h>
#include <stdio.h>

static ID2D1Factory *f;
static ID2D1PathGeometry *poly(const D2D1_POINT_2F *p, int n, bool closed)
{
    ID2D1PathGeometry *g; ID2D1GeometrySink *s;
    f->CreatePathGeometry(&g); g->Open(&s);
    s->BeginFigure(p[0], D2D1_FIGURE_BEGIN_HOLLOW);
    for (int i = 1; i < n; ++i) s->AddLine(p[i]);
    s->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
    s->Close(); s->Release();
    return g;
}

int main(int argc, char **argv)
{
    const UINT W = 960, H = 720;
    CoInitialize(NULL);
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &f);
    IWICImagingFactory *wic;
    CoCreateInstance(CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, (void **)&wic);
    IWICBitmap *bmp;
    wic->CreateBitmap(W, H, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp);
    ID2D1RenderTarget *rt;
    D2D1_RENDER_TARGET_PROPERTIES rp = D2D1::RenderTargetProperties();
    HRESULT hr = f->CreateWicBitmapRenderTarget(bmp, &rp, &rt);
    if (FAILED(hr)) { printf("RT %08lx\n", hr); return 1; }
    ID2D1SolidColorBrush *br, *thin;
    rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &br);
    rt->CreateSolidColorBrush(D2D1::ColorF(1, 0, 0), &thin);
    rt->BeginDraw();
    rt->Clear(D2D1::ColorF(1, 1, 1));

    // rows 0-4: joins (no style, MITER, BEVEL, ROUND, MITER_OR_BEVEL), zigzag with 90° and an acute angle
    D2D1_LINE_JOIN joins[] = {D2D1_LINE_JOIN_MITER, D2D1_LINE_JOIN_MITER, D2D1_LINE_JOIN_BEVEL,
                              D2D1_LINE_JOIN_ROUND, D2D1_LINE_JOIN_MITER_OR_BEVEL};
    for (int r = 0; r < 5; ++r)
    {
        float y = 40.0f + r * 110.0f;
        D2D1_POINT_2F p[] = {{40, y + 70}, {40, y}, {160, y}, {160, y + 70}, {260, y + 70}, {300, y},
                             {340, y + 70}, {430, y + 70}, {450, y}, {470, y + 70}, {560, y + 70}, {560, y + 69}, {560, y}};
        ID2D1PathGeometry *g = poly(p, 13, false);
        ID2D1StrokeStyle *st = NULL;
        if (r) f->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT,
                D2D1_CAP_STYLE_FLAT, joins[r], 2.0f), NULL, 0, &st);
        rt->DrawGeometry(g, br, 16.0f, st);
        rt->DrawGeometry(g, thin, 1.0f, NULL);
        if (st) st->Release(); g->Release();
    }
    // right column: caps FLAT, SQUARE, ROUND, TRIANGLE (start = end)
    D2D1_CAP_STYLE caps[] = {D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_SQUARE, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_TRIANGLE};
    for (int c = 0; c < 4; ++c)
    {
        float y = 60.0f + c * 80.0f;
        D2D1_POINT_2F p[] = {{660, y}, {780, y + 30}, {900, y}};
        ID2D1PathGeometry *g = poly(p, 3, false);
        ID2D1StrokeStyle *st;
        f->CreateStrokeStyle(D2D1::StrokeStyleProperties(caps[c], caps[c], D2D1_CAP_STYLE_FLAT,
                D2D1_LINE_JOIN_ROUND, 10.0f), NULL, 0, &st);
        rt->DrawGeometry(g, br, 20.0f, st);
        rt->DrawGeometry(g, thin, 1.0f, NULL);
        st->Release(); g->Release();
    }
    // rectangle with ROUND joins, Bezier with ROUND start and SQUARE end cap
    {
        ID2D1RectangleGeometry *rg;
        f->CreateRectangleGeometry(D2D1::RectF(660, 400, 760, 480), &rg);
        ID2D1StrokeStyle *st;
        f->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_SQUARE,
                D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_ROUND, 10.0f), NULL, 0, &st);
        rt->DrawGeometry(rg, br, 16.0f, st);
        rg->Release();
        ID2D1PathGeometry *g; ID2D1GeometrySink *s;
        f->CreatePathGeometry(&g); g->Open(&s);
        s->BeginFigure(D2D1::Point2F(800, 600), D2D1_FIGURE_BEGIN_HOLLOW);
        s->AddBezier(D2D1::BezierSegment(D2D1::Point2F(820, 420), D2D1::Point2F(900, 700), D2D1::Point2F(920, 480)));
        s->EndFigure(D2D1_FIGURE_END_OPEN); s->Close(); s->Release();
        rt->DrawGeometry(g, br, 16.0f, st);
        rt->DrawGeometry(g, thin, 1.0f, NULL);
        g->Release(); st->Release();
    }
    hr = rt->EndDraw();
    printf("EndDraw %08lx\n", hr);
    static BYTE px[960 * 720 * 4];
    bmp->CopyPixels(NULL, W * 4, sizeof(px), px);
    FILE *o = fopen(argv[1], "wb");
    fprintf(o, "P6\n%u %u\n255\n", W, H);
    for (UINT i = 0; i < W * H; ++i) { fputc(px[i*4+2], o); fputc(px[i*4+1], o); fputc(px[i*4], o); }
    fclose(o);
    return 0;
}
