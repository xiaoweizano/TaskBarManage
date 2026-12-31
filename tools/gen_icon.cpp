// 图标生成器：生成多尺寸 .ico（正常蓝 / 隐藏态红）。
// 用法：g++ -std=c++17 -O2 -municode tools/gen_icon.cpp -lgdiplus -lgdi32 -lole32 -o tools/gen_icon.exe
//       tools/gen_icon.exe [preview.png]
// 产出：assets/TaskbarManager.ico、assets/TaskbarManager-hidden.ico
// 设计：圆角方形渐变底板 + 白色四格窗口（与主窗口标题栏 logo 同一母题）。
#include <windows.h>
#include <gdiplus.h>
#include <cstdio>
#include <vector>
#include <string>
#include <iterator>

using namespace Gdiplus;

static void AddRoundRect(GraphicsPath& p, const RectF& r, REAL rad) {
    REAL d = rad * 2;
    if (d > r.Width)  d = r.Width;
    if (d > r.Height) d = r.Height;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    p.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    p.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    p.CloseFigure();
}

static void RenderIcon(Bitmap& bmp, int S, bool hidden) {
    Graphics g(&bmp);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    g.Clear(Color(0, 0, 0, 0));
    REAL s = (REAL)S;

    // 1) 底板：圆角方形 + 对角渐变
    REAL rad = (S <= 20) ? s * 0.25f : s * 0.225f;
    RectF tile(0, 0, s, s);
    GraphicsPath tilePath;
    AddRoundRect(tilePath, tile, rad);
    Color c1 = hidden ? Color(255, 240, 106, 98) : Color(255, 94, 140, 255);
    Color c2 = hidden ? Color(255, 209, 56, 48)  : Color(255, 42, 92, 230);
    LinearGradientBrush bg(tile, c1, c2, LinearGradientModeForwardDiagonal);
    g.FillPath(&bg, &tilePath);

    // 2) 顶部高光 + 内描边（小尺寸省略，保持锐利）
    if (S >= 32) {
        g.SetClip(&tilePath);
        LinearGradientBrush hl(RectF(0, 0, s, s * 0.55f),
                               Color(58, 255, 255, 255), Color(0, 255, 255, 255),
                               LinearGradientModeVertical);
        g.FillRectangle(&hl, RectF(0, 0, s, s * 0.55f));
        g.ResetClip();
        REAL pw = (S >= 128) ? 2.0f : 1.0f;
        GraphicsPath rimPath;
        AddRoundRect(rimPath, RectF(pw, pw, s - pw * 2, s - pw * 2), rad - pw);
        Pen rim(Color(56, 255, 255, 255), pw);
        g.DrawPath(&rim, &rimPath);
    }

    // 3) 白色四格窗口 glyph（2×2 圆角方块，格间细缝）
    REAL m   = (S <= 20) ? s * 0.19f : s * 0.20f;
    REAL gap = (S <= 20) ? s * 0.08f : s * 0.07f;
    REAL pane = (s - 2 * m - gap) / 2;
    REAL pr = (S <= 20) ? 1.0f : pane * 0.20f;
    if (S >= 32) {  // 轻微下投影，增加层次
        SolidBrush sh(Color(46, 12, 24, 78));
        for (int i = 0; i < 4; i++) {
            REAL x = m + (i % 2) * (pane + gap);
            REAL y = m + (i / 2) * (pane + gap) + s * 0.014f;
            GraphicsPath pp;
            AddRoundRect(pp, RectF(x, y, pane, pane), pr);
            g.FillPath(&sh, &pp);
        }
    }
    SolidBrush wb(Color(255, 255, 255, 255));
    for (int i = 0; i < 4; i++) {
        REAL x = m + (i % 2) * (pane + gap);
        REAL y = m + (i / 2) * (pane + gap);
        GraphicsPath pp;
        AddRoundRect(pp, RectF(x, y, pane, pane), pr);
        g.FillPath(&wb, &pp);
    }
}

static bool GetPngClsid(CLSID* out) {
    UINT num = 0, size = 0;
    GetImageEncodersSize(&num, &size);
    if (!size) return false;
    std::vector<BYTE> buf(size);
    ImageCodecInfo* info = (ImageCodecInfo*)buf.data();
    GetImageEncoders(num, size, info);
    for (UINT i = 0; i < num; i++) {
        if (wcscmp(info[i].MimeType, L"image/png") == 0) { *out = info[i].Clsid; return true; }
    }
    return false;
}

// 取 32bpp 直通 alpha 像素（BGRA，自顶向下）
static std::vector<BYTE> LockPixels(Bitmap& bmp, int S) {
    Rect r(0, 0, S, S);
    BitmapData bd;
    std::vector<BYTE> px((size_t)S * S * 4);
    if (bmp.LockBits(&r, ImageLockModeRead, PixelFormat32bppARGB, &bd) == Ok) {
        for (int y = 0; y < S; y++)
            memcpy(px.data() + (size_t)y * S * 4, (BYTE*)bd.Scan0 + (size_t)y * bd.Stride, (size_t)S * 4);
        bmp.UnlockBits(&bd);
    }
    return px;
}

struct Entry { int size; std::vector<BYTE> data; };

static std::vector<BYTE> MakeDibEntry(const std::vector<BYTE>& px, int S) {
    // BITMAPINFOHEADER + XOR（BGRA 自底向上）+ AND 掩码（全 0，32bpp 用 alpha）
    int maskStride = ((S + 31) / 32) * 4;
    std::vector<BYTE> out(sizeof(BITMAPINFOHEADER) + (size_t)S * S * 4 + (size_t)maskStride * S, 0);
    BITMAPINFOHEADER bi = {};
    bi.biSize = sizeof(BITMAPINFOHEADER);
    bi.biWidth = S;
    bi.biHeight = S * 2;
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    bi.biCompression = BI_RGB;
    bi.biSizeImage = S * S * 4 + maskStride * S;
    memcpy(out.data(), &bi, sizeof(bi));
    BYTE* dst = out.data() + sizeof(bi);
    for (int y = 0; y < S; y++)  // 底行在前
        memcpy(dst + (size_t)(S - 1 - y) * S * 4, px.data() + (size_t)y * S * 4, (size_t)S * 4);
    return out;  // AND 掩码已全 0
}

static std::vector<BYTE> MakePngEntry(Bitmap& bmp, const CLSID& pngClsid) {
    IStream* stm = NULL;
    std::vector<BYTE> out;
    if (CreateStreamOnHGlobal(NULL, TRUE, &stm) == S_OK) {
        if (bmp.Save(stm, &pngClsid, NULL) == Ok) {
            STATSTG st = {};
            if (stm->Stat(&st, STATFLAG_NONAME) == S_OK && st.cbSize.LowPart > 0) {
                out.resize(st.cbSize.LowPart);
                LARGE_INTEGER z = {};
                stm->Seek(z, STREAM_SEEK_SET, NULL);
                ULONG rd = 0;
                stm->Read(out.data(), (ULONG)out.size(), &rd);
                out.resize(rd);
            }
        }
        stm->Release();
    }
    return out;
}

static bool WriteIco(const std::wstring& path, bool hidden, const CLSID& pngClsid) {
    // 正常态图标供 exe / 任务栏 / 大图标视图使用（全尺寸）；隐藏态只用于托盘（小尺寸足够）
    static const int sizesAll[]    = { 256, 128, 64, 48, 40, 32, 24, 20, 16 };
    static const int sizesTray[]   = { 48, 32, 24, 20, 16 };
    std::vector<int> sizes(hidden ? std::begin(sizesTray) : std::begin(sizesAll),
                           hidden ? std::end(sizesTray)   : std::end(sizesAll));
    std::vector<Entry> entries;
    for (int S : sizes) {
        Bitmap bmp(S, S, PixelFormat32bppARGB);
        RenderIcon(bmp, S, hidden);
        std::vector<BYTE> px = LockPixels(bmp, S);
        Entry e;
        e.size = S;
        e.data = (S >= 128) ? MakePngEntry(bmp, pngClsid) : MakeDibEntry(px, S);
        if (e.data.empty()) return false;
        entries.push_back(std::move(e));
    }
    std::vector<BYTE> file;
    auto put16 = [&](WORD v) { file.push_back((BYTE)(v & 0xFF)); file.push_back((BYTE)(v >> 8)); };
    auto put32 = [&](DWORD v) { for (int i = 0; i < 4; i++) file.push_back((BYTE)((v >> (8 * i)) & 0xFF)); };
    put16(0); put16(1); put16((WORD)entries.size());
    DWORD offset = 6 + 16 * (DWORD)entries.size();
    for (auto& e : entries) {
        file.push_back((BYTE)(e.size >= 256 ? 0 : e.size));
        file.push_back((BYTE)(e.size >= 256 ? 0 : e.size));
        file.push_back(0); file.push_back(0);
        put16(1); put16(32);
        put32((DWORD)e.data.size());
        put32(offset);
        offset += (DWORD)e.data.size();
    }
    for (auto& e : entries) file.insert(file.end(), e.data.begin(), e.data.end());
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) return false;
    fwrite(file.data(), 1, file.size(), f);
    fclose(f);
    return true;
}

// 预览图：在浅色背景上平铺各尺寸（含 4× 放大样本）
static void WritePreview(const std::wstring& path, const CLSID& pngClsid) {
    int W = 760, H = 220;
    Bitmap out(W, H, PixelFormat32bppARGB);
    Graphics g(&out);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.Clear(Color(255, 240, 244, 250));
    int xs = 20;
    int sizes[] = { 16, 20, 24, 32, 48, 64, 128 };
    for (int S : sizes) {
        for (int v = 0; v < 2; v++) {
            Bitmap b(S, S, PixelFormat32bppARGB);
            RenderIcon(b, S, v == 1);
            g.DrawImage(&b, xs, 20 + v * 130, S, S);
        }
        // 16px 的 4× 放大（最近邻）
        if (S == 16) {
            Bitmap big(64, 64, PixelFormat32bppARGB);
            Graphics gb(&big);
            gb.SetInterpolationMode(InterpolationModeNearestNeighbor);
            gb.SetPixelOffsetMode(PixelOffsetModeHalf);
            Bitmap b16(16, 16, PixelFormat32bppARGB);
            RenderIcon(b16, 16, false);
            gb.DrawImage(&b16, 0, 0, 64, 64);
            g.DrawImage(&big, xs, 20 + 2 * 130 - 100, 64, 64);
        }
        xs += S + 16;
    }
    out.Save(path.c_str(), &pngClsid, NULL);
}

int wmain(int argc, wchar_t** argv) {
    GdiplusStartupInput in;
    ULONG_PTR token = 0;
    GdiplusStartup(&token, &in, NULL);
    CLSID pngClsid;
    if (!GetPngClsid(&pngClsid)) { fwprintf(stderr, L"no png encoder\n"); return 1; }
    bool ok = WriteIco(L"assets\\TaskbarManager.ico", false, pngClsid)
           && WriteIco(L"assets\\TaskbarManager-hidden.ico", true, pngClsid);
    if (!ok) { fwprintf(stderr, L"write failed\n"); return 1; }
    if (argc > 1) WritePreview(argv[1], pngClsid);
    wprintf(L"OK: assets\\TaskbarManager.ico, assets\\TaskbarManager-hidden.ico\n");
    GdiplusShutdown(token);
    return 0;
}
