// Zigzag path with many points: counts dark pixels outside the path area (wrong caps/joins or 16-bit index overflow draw stray triangles).
// Usage: d2d1_bigpath.exe <points>   (expected with the fixed DLL: outside 0, inside ~36,000 for any point count)
#include <windows.h>
#include <d2d1.h>
#include <wincodec.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv)
{
    int n = argc > 1 ? atoi(argv[1]) : 20000;
    const UINT W = 800, H = 400;
    CoInitialize(NULL);
    ID2D1Factory *f; D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &f);
    IWICImagingFactory *wic;
    CoCreateInstance(CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, (void **)&wic);
    IWICBitmap *bmp; wic->CreateBitmap(W, H, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp);
    ID2D1RenderTarget *rt; D2D1_RENDER_TARGET_PROPERTIES rp = D2D1::RenderTargetProperties();
    f->CreateWicBitmapRenderTarget(bmp, &rp, &rt);
    ID2D1SolidColorBrush *br; rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &br);
    ID2D1PathGeometry *g; ID2D1GeometrySink *s; f->CreatePathGeometry(&g); g->Open(&s);
    // zigzag between y=180 and y=220, x from 100 to 700
    s->BeginFigure(D2D1::Point2F(100, 200), D2D1_FIGURE_BEGIN_HOLLOW);
    for (int i = 1; i < n; ++i) s->AddLine(D2D1::Point2F(100.0f + 600.0f * i / n, (i & 1) ? 180.0f : 220.0f));
    s->EndFigure(D2D1_FIGURE_END_OPEN); s->Close(); s->Release();
    rt->BeginDraw(); rt->Clear(D2D1::ColorF(1, 1, 1));
    rt->DrawGeometry(g, br, 2.0f, NULL);
    HRESULT hr = rt->EndDraw();
    static BYTE px[800 * 400 * 4]; bmp->CopyPixels(NULL, W * 4, sizeof(px), px);
    int outside = 0, inside = 0;
    for (UINT y = 0; y < H; ++y) for (UINT x = 0; x < W; ++x)
    {
        BOOL dark = px[(y * W + x) * 4] < 128;
        BOOL in_area = x >= 80 && x < 720 && y >= 150 && y < 250;
        if (dark) { if (in_area) ++inside; else ++outside; }
    }
    printf("points %d EndDraw %08lx dark inside %d outside %d\n", n, hr, inside, outside);
    return 0;
}
