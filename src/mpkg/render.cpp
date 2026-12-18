// render.cpp
#include "../common.h"
#include "../settings.h"
#include "render.h"
#include "tex.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <d3dcompiler.h>

// d3dcompiler_47.dll 动态加载，避免链接依赖
typedef HRESULT(WINAPI* PFN_D3DCompile)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*,
                                        ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);

namespace {

const char* kHLSL = R"(
cbuffer CB : register(b0)
{
    float4 gColor;   // rgb 染色 + a 透明度
    float4 gLut;     // x=stage  y=tc  z=hasLut
    float4 gMult;    // x=晨 y=昼 z=暮 w=夜
};

Texture2D gTex : register(t0);
Texture2D gL0 : register(t1);
Texture2D gL1 : register(t2);
Texture2D gL2 : register(t3);
Texture2D gL3 : register(t4);
SamplerState gSamp : register(s0);

struct VSIn { float2 pos : POSITION; float2 uv : TEXCOORD0; };
struct VSOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };

VSOut VSMain(VSIn i)
{
    VSOut o;
    o.pos = float4(i.pos, 0.0, 1.0);
    o.uv = i.uv;
    return o;
}

#define GRADE_FN(NAME, TEX)                                                        \
float3 NAME(float3 c)                                                              \
{                                                                                  \
    float blue = c.b * 15.0;                                                       \
    float q1y = floor(floor(blue) * 0.25);                                          \
    float q2y = floor(ceil(blue) * 0.25);                                           \
    float2 p1, p2;                                                                 \
    p1.x = (floor(blue) - q1y * 4.0) * 0.25 + 0.0078125 + (0.25 - 0.015625) * c.r;   \
    p1.y = q1y * 0.25 + 0.0078125 + (0.25 - 0.015625) * c.g;                        \
    p2.x = (ceil(blue) - q2y * 4.0) * 0.25 + 0.0078125 + (0.25 - 0.015625) * c.r;    \
    p2.y = q2y * 0.25 + 0.0078125 + (0.25 - 0.015625) * c.g;                        \
    float3 a = TEX.SampleLevel(gSamp, p1, 0).rgb;                                   \
    float3 b = TEX.SampleLevel(gSamp, p2, 0).rgb;                                   \
    return lerp(a, b, frac(blue));                                                  \
}

GRADE_FN(Grade0, gL0)
GRADE_FN(Grade1, gL1)
GRADE_FN(Grade2, gL2)
GRADE_FN(Grade3, gL3)

float4 PSMain(VSOut i) : SV_Target
{
    float4 t = gTex.Sample(gSamp, i.uv);
    float4 col = t;
    if (gLut.z > 0.5)
    {
        float s = gLut.x;
        float tc = gLut.y;
        float3 c = saturate(t.rgb);
        float3 g;
        float amt;
        if (s < 1.0)
        {
            float w = max(s, 0.0);
            g = lerp(Grade3(c), Grade0(c), w);
            amt = lerp(gMult.w, gMult.x, w);
        }
        else if (s < 2.0)
        {
            float w = s - 1.0;
            g = lerp(Grade0(c), Grade1(c), w);
            amt = lerp(gMult.x, gMult.y, w);
        }
        else if (s < 3.0)
        {
            float w = s - 2.0;
            g = lerp(Grade1(c), Grade2(c), w);
            amt = lerp(gMult.y, gMult.z, w);
        }
        else if (s < 4.0)
        {
            float w = s - 3.0;
            g = lerp(Grade2(c), Grade3(c), w);
            amt = lerp(gMult.z, gMult.w, w);
        }
        else
        {
            g = Grade3(c);
            amt = gMult.w;
        }
        amt += tc * (1.0 - t.a);
        col.rgb = lerp(t.rgb, g, saturate(amt));
    }
    col.rgb *= gColor.rgb;
    col.a *= gColor.a;
    return col;
}

// ---- 全屏后期：color_grading 时段调色（黄昏/夜晚 叠层）----
cbuffer CBPost : register(b0)
{
    float4 gGA;   // x=Chroma  y=HueShift(度)  z=Opacity  w=启用
    float4 gGB;   // xyz=Color filter  w=GREYSCALE
};
Texture2D gSrc : register(t0);

float3 Rgb2Hsv(float3 c)
{
    float mx = max(c.r, max(c.g, c.b));
    float mn = min(c.r, min(c.g, c.b));
    float d = mx - mn;
    float h = 0.0;
    if (d > 1e-6)
    {
        if (mx == c.r) h = (c.g - c.b) / d / 6.0;
        else if (mx == c.g) h = (2.0 + (c.b - c.r) / d) / 6.0;
        else h = (4.0 + (c.r - c.g) / d) / 6.0;
        if (h < 0.0) h += 1.0;
    }
    float sat = mx > 1e-6 ? d / mx : 0.0;
    return float3(h, sat, mx);
}

float3 Hsv2Rgb(float3 c)
{
    float h = frac(c.x) * 6.0;
    float sat = saturate(c.y), v = c.z;
    float i = floor(h), f = h - i;
    float p = v * (1.0 - sat);
    float q = v * (1.0 - sat * f);
    float t = v * (1.0 - sat * (1.0 - f));
    float r, g, b;
    if (i == 0.0) { r = v; g = t; b = p; }
    else if (i == 1.0) { r = q; g = v; b = p; }
    else if (i == 2.0) { r = p; g = v; b = t; }
    else if (i == 3.0) { r = p; g = q; b = v; }
    else if (i == 4.0) { r = t; g = p; b = v; }
    else { r = v; g = p; b = q; }
    return float3(r, g, b);
}

float4 PSPost(VSOut i) : SV_Target
{
    float3 c = gSrc.Sample(gSamp, i.uv).rgb;
    if (gGA.w > 0.5)
    {
        float3 base = c;
        if (gGB.w > 0.5)
        {
            float g = dot(c, float3(0.299, 0.587, 0.114));
            c = float3(g, g, g);
        }
        float3 hsv = Rgb2Hsv(saturate(c));
        hsv.y = saturate(hsv.y + gGA.x);
        if (abs(gGA.y) > 1e-3) hsv.x = frac(hsv.x + gGA.y / 360.0);
        c = Hsv2Rgb(hsv);
        c = c * gGB.rgb;
        c = lerp(base, c, saturate(gGA.z));
    }
    return float4(saturate(c), 1.0);
}
)";

struct Vertex {
    float x, y, u, v;
};

ID3D11ShaderResourceView* CreateSolidTex(ID3D11Device* dev, BYTE r, BYTE g, BYTE b) {
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = 1;
    d.Height = 1;
    d.MipLevels = 1;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA sd = {};
    BYTE px[4] = {r, g, b, 255};
    sd.pSysMem = px;
    sd.SysMemPitch = 4;
    ID3D11Texture2D* tex = nullptr;
    if (FAILED(dev->CreateTexture2D(&d, &sd, &tex))) return nullptr;
    ID3D11ShaderResourceView* srv = nullptr;
    dev->CreateShaderResourceView(tex, nullptr, &srv);
    tex->Release();
    return srv;
}

}  // namespace

MpkgRenderer::~MpkgRenderer() { Shutdown(); }

bool MpkgRenderer::Init(HWND hwnd, std::string* err) {
    m_hwnd = hwnd;
    RECT rc = {};
    GetClientRect(hwnd, &rc);
    m_width = (UINT)(rc.right - rc.left);
    m_height = (UINT)(rc.bottom - rc.top);
    if (m_width < 8) m_width = 1920;
    if (m_height < 8) m_height = 1080;

    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_10_0;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                   D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 3,
                                   D3D11_SDK_VERSION, &m_device, &got, &m_ctx);
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                               D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 3,
                               D3D11_SDK_VERSION, &m_device, &got, &m_ctx);
    }
    if (FAILED(hr)) {
        if (err) *err = "无法创建 D3D11 设备（显卡驱动不支持）";
        return false;
    }

    if (!CompileShaders(err)) return false;

    D3D11_BUFFER_DESC cbd = {};
    cbd.ByteWidth = 48;
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    m_device->CreateBuffer(&cbd, nullptr, &m_cb);

    D3D11_SAMPLER_DESC samp = {};
    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samp.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.MaxLOD = D3D11_FLOAT32_MAX;
    m_device->CreateSamplerState(&samp, &m_sampLinear);
    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    m_device->CreateSamplerState(&samp, &m_sampPoint);

    D3D11_BLEND_DESC bd = {};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    m_device->CreateBlendState(&bd, &m_blend);

    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    m_device->CreateRasterizerState(&rd, &m_raster);

    if (!CreateSceneRT()) {
        if (err) *err = "创建离屏渲染目标失败";
        return false;
    }
    {
        Vertex q[4] = {{-1, -1, 0, 1}, {1, -1, 1, 1}, {-1, 1, 0, 0}, {1, 1, 1, 0}};
        D3D11_BUFFER_DESC bd2 = {};
        bd2.ByteWidth = sizeof(q);
        bd2.Usage = D3D11_USAGE_IMMUTABLE;
        bd2.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA sd2 = {};
        sd2.pSysMem = q;
        m_device->CreateBuffer(&bd2, &sd2, &m_postVB);
    }
    return true;
}

bool MpkgRenderer::CreateSceneRT() {
    SafeRelease(m_sceneSRV);
    SafeRelease(m_sceneRTV);
    SafeRelease(m_sceneTex);
    SafeRelease(m_outRTV);
    SafeRelease(m_outTex);
    SafeRelease(m_staging);
    if (m_width < 8 || m_height < 8) return false;
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = m_width;
    d.Height = m_height;
    d.MipLevels = 1;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DEFAULT;
    d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(m_device->CreateTexture2D(&d, nullptr, &m_sceneTex))) return false;
    if (FAILED(m_device->CreateRenderTargetView(m_sceneTex, nullptr, &m_sceneRTV))) return false;
    if (FAILED(m_device->CreateShaderResourceView(m_sceneTex, nullptr, &m_sceneSRV))) return false;
    if (FAILED(m_device->CreateTexture2D(&d, nullptr, &m_outTex))) return false;
    if (FAILED(m_device->CreateRenderTargetView(m_outTex, nullptr, &m_outRTV))) return false;
    D3D11_TEXTURE2D_DESC sdesc = d;
    sdesc.Usage = D3D11_USAGE_STAGING;
    sdesc.BindFlags = 0;
    sdesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(m_device->CreateTexture2D(&sdesc, nullptr, &m_staging))) return false;
    return true;
}

// D3D11 渲染完成后经 GDI 把像素贴到窗口（替代被 DXGI 判定遮挡的交换链 Present）
bool MpkgRenderer::PresentViaGDI() {
    if (!m_staging || !m_outTex || !m_hwnd) return false;
    m_ctx->CopyResource(m_staging, m_outTex);
    D3D11_MAPPED_SUBRESOURCE ms;
    if (FAILED(m_ctx->Map(m_staging, 0, D3D11_MAP_READ, 0, &ms))) return false;
    const UINT rowBytes = m_width * 4;
    const BYTE* src = (const BYTE*)ms.pData;
    std::vector<BYTE> packed;
    if (ms.RowPitch != rowBytes) {
        packed.resize((size_t)rowBytes * m_height);
        for (UINT y = 0; y < m_height; y++)
            memcpy(&packed[(size_t)y * rowBytes], src + (size_t)y * ms.RowPitch, rowBytes);
        src = packed.data();
    }
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = (LONG)m_width;
    bmi.bmiHeader.biHeight = -(LONG)m_height;   // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    HDC dc = GetDC(m_hwnd);
    bool ok = false;
    if (dc) {
        int lines = SetDIBitsToDevice(dc, 0, 0, m_width, m_height, 0, 0, 0, m_height, src, &bmi, DIB_RGB_COLORS);
        ReleaseDC(m_hwnd, dc);
        ok = lines > 0;
    }
    m_ctx->Unmap(m_staging, 0);
    return ok;
}

bool MpkgRenderer::CompileShaders(std::string* err) {
    HMODULE dc = LoadLibraryW(L"d3dcompiler_47.dll");
    if (!dc) {
        if (err) *err = "缺少 d3dcompiler_47.dll";
        return false;
    }
    auto compile = (PFN_D3DCompile)GetProcAddress(dc, "D3DCompile");
    if (!compile) {
        if (err) *err = "d3dcompiler 入口缺失";
        return false;
    }
    ID3DBlob* vsBlob = nullptr;
    ID3DBlob* psBlob = nullptr;
    ID3DBlob* errBlob = nullptr;
    HRESULT hr = compile(kHLSL, strlen(kHLSL), "mpkg_hlsl", nullptr, nullptr, "VSMain", "vs_5_0",
                         D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vsBlob, &errBlob);
    if (FAILED(hr)) {
        if (err) *err = errBlob ? (const char*)errBlob->GetBufferPointer() : "顶点着色器编译失败";
        SafeRelease(errBlob);
        return false;
    }
    errBlob = nullptr;
    hr = compile(kHLSL, strlen(kHLSL), "mpkg_hlsl", nullptr, nullptr, "PSMain", "ps_5_0",
                 D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &psBlob, &errBlob);
    if (FAILED(hr)) {
        if (err) *err = errBlob ? (const char*)errBlob->GetBufferPointer() : "像素着色器编译失败";
        SafeRelease(errBlob);
        SafeRelease(vsBlob);
        return false;
    }
    SafeRelease(errBlob);

    m_device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &m_vs);
    m_device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_ps);

    // 后期像素着色器
    ID3DBlob* postBlob = nullptr;
    errBlob = nullptr;
    hr = compile(kHLSL, strlen(kHLSL), "mpkg_hlsl", nullptr, nullptr, "PSPost", "ps_5_0",
                 D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &postBlob, &errBlob);
    if (FAILED(hr)) {
        if (err) *err = errBlob ? (const char*)errBlob->GetBufferPointer() : "后期像素着色器编译失败";
        SafeRelease(errBlob); SafeRelease(postBlob); SafeRelease(vsBlob); SafeRelease(psBlob);
        return false;
    }
    SafeRelease(errBlob);
    m_device->CreatePixelShader(postBlob->GetBufferPointer(), postBlob->GetBufferSize(), nullptr, &m_psPost);
    SafeRelease(postBlob);

    D3D11_INPUT_ELEMENT_DESC il[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    m_device->CreateInputLayout(il, 2, vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &m_layout);
    SafeRelease(vsBlob);
    SafeRelease(psBlob);
    return m_vs && m_ps && m_layout;
}

bool MpkgRenderer::CreateTexture(const TexImage& img, ID3D11ShaderResourceView** out) {
    *out = nullptr;
    DXGI_FORMAT fmt;
    switch (img.fmt) {
        case TexFmt::BC1: fmt = DXGI_FORMAT_BC1_UNORM; break;
        case TexFmt::BC2: fmt = DXGI_FORMAT_BC2_UNORM; break;
        case TexFmt::BC3: fmt = DXGI_FORMAT_BC3_UNORM; break;
        case TexFmt::BC7: fmt = DXGI_FORMAT_BC7_UNORM; break;
        case TexFmt::RGBA8: fmt = DXGI_FORMAT_R8G8B8A8_UNORM; break;
        case TexFmt::RG8: fmt = DXGI_FORMAT_R8G8_UNORM; break;
        case TexFmt::R8: fmt = DXGI_FORMAT_R8_UNORM; break;
        default: return false;
    }
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = (UINT)img.width;
    d.Height = (UINT)img.height;
    d.MipLevels = 1;
    d.ArraySize = 1;
    d.Format = fmt;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    UINT blocksW = (UINT)((img.width + 3) / 4);
    UINT blocksH = (UINT)((img.height + 3) / 4);
    UINT pitch;
    if (fmt == DXGI_FORMAT_BC1_UNORM) pitch = blocksW * 8;
    else if (fmt == DXGI_FORMAT_R8G8B8A8_UNORM) pitch = (UINT)img.width * 4;
    else if (fmt == DXGI_FORMAT_R8G8_UNORM) pitch = (UINT)img.width * 2;
    else if (fmt == DXGI_FORMAT_R8_UNORM) pitch = (UINT)img.width;
    else pitch = blocksW * 16;

    D3D11_SUBRESOURCE_DATA sd = {};
    sd.pSysMem = img.mip0.data();
    sd.SysMemPitch = pitch;
    ID3D11Texture2D* tex = nullptr;
    HRESULT hr = m_device->CreateTexture2D(&d, &sd, &tex);
    if (FAILED(hr)) {
        blocksH = blocksH;  // 保留变量，失败时不做额外处理
        return false;
    }
    hr = m_device->CreateShaderResourceView(tex, nullptr, out);
    tex->Release();
    return SUCCEEDED(hr);
}

void MpkgRenderer::ReleaseScene() {
    for (auto* t : m_tex) SafeRelease(t);
    m_tex.clear();
    m_texSlot.clear();
    for (auto* t : m_lut) SafeRelease(t);
    m_lut.clear();
    m_lutSlot.clear();
    m_layers.clear();
    SafeRelease(m_vb);
    m_vbSize = 0;
}

bool MpkgRenderer::UploadScene(const MpkgScene& scene, const std::wstring& dir, std::string* err) {
    ReleaseScene();
    if (!m_device) {
        if (err) *err = "渲染器未初始化";
        return false;
    }
    std::wstring matDir = dir;
    if (!matDir.empty() && matDir.back() != L'\\') matDir += L'\\';
    matDir += L"materials\\";

    int nUnsupportedFmt = 0;
    int firstUnsupportedFmt = -1;
    auto loadTex = [&](const std::string& name, ID3D11ShaderResourceView** out) -> bool {
        std::wstring w = matDir;
        int n = MultiByteToWideChar(CP_UTF8, 0, name.c_str(), (int)name.size(), nullptr, 0);
        std::wstring wn((size_t)n, L'\0');
        if (n) MultiByteToWideChar(CP_UTF8, 0, name.c_str(), (int)name.size(), &wn[0], n);
        for (auto& c : wn) if (c == L'/') c = L'\\';
        w += wn + L".tex";
        TexImage img;
        std::string terr;
        if (!LoadTexFile(w, &img, &terr)) {
            if (img.unsupported) {
                nUnsupportedFmt++;
                if (firstUnsupportedFmt < 0) firstUnsupportedFmt = img.sourceFormat;
            }
            return false;
        }
        return CreateTexture(img, out);
    };

    m_tex.resize(scene.textures.size(), nullptr);
    int texOk = 0;
    for (size_t i = 0; i < scene.textures.size(); i++) {
        if (loadTex(scene.textures[i], &m_tex[i])) {
            m_texSlot[scene.textures[i]] = (int)i;
            texOk++;
        } else {
            DbgLog(L"mpkg: tex fail #%d", (int)i);
        }
    }
    if (texOk == 0 && !scene.textures.empty()) {
        if (err) {
            if (nUnsupportedFmt > 0) {
                char buf[256];
                snprintf(buf, sizeof(buf),
                          "这个 mpkg 的贴图使用了当前不支持的纹理格式（format=%d，共 %d 张）。"
                          "这类包由第三方二次打包，公开工具（RePKG/unmpkg）也无法解码，无法显示画面。",
                          firstUnsupportedFmt, nUnsupportedFmt);
                *err = buf;
            } else {
                *err = "这个 mpkg 的贴图全部读取失败，无法显示画面。";
            }
        }
        return false;
    }
    DbgLog(L"mpkg: tex %d/%d loaded, layers=%d, canvas=%dx%d", texOk,
           (int)scene.textures.size(), (int)scene.layers.size(), scene.width, scene.height);

    // LUT：收集所有用到的名字
    for (const auto& L : scene.layers) {
        if (!L.hasLut) continue;
        for (int k = 0; k < 4; k++) {
            if (L.lut[k].empty()) continue;
            if (m_lutSlot.count(L.lut[k])) continue;
            ID3D11ShaderResourceView* srv = nullptr;
            if (loadTex(L.lut[k], &srv)) {
                m_lutSlot[L.lut[k]] = (int)m_lut.size();
                m_lut.push_back(srv);
            } else {
                m_lutSlot[L.lut[k]] = -1;
            }
        }
    }

    BuildGeometry(scene);
    if (m_layers.empty()) {
        if (err) *err = "没有可以渲染的图层";
        return false;
    }
    return true;
}

void MpkgRenderer::BuildGeometry(const MpkgScene& scene) {
    std::vector<Vertex> verts;
    verts.reserve(scene.layers.size() * 4);
    m_layers.clear();
    m_layers.resize(scene.layers.size());

    const float W = (float)scene.width;
    const float H = (float)scene.height;

    for (size_t i = 0; i < scene.layers.size(); i++) {
        const MpkgLayer& L = scene.layers[i];
        GpuLayer g;
        g.firstVertex = (int)verts.size();
        auto it = m_texSlot.find(L.tex);
        g.tex = (it == m_texSlot.end()) ? -1 : it->second;
        bool lutOk = L.hasLut;
        for (int k = 0; k < 4 && lutOk; k++) {
            auto lt = m_lutSlot.find(L.lut[k]);
            if (L.lut[k].empty() || lt == m_lutSlot.end() || lt->second < 0) lutOk = false;
            else g.lut[k] = lt->second;
        }
        // gLut.z 用 1 表示启用
        g.mult[0] = L.mult[0];
        g.mult[1] = L.mult[1];
        g.mult[2] = L.mult[2];
        g.mult[3] = L.mult[3];
        g.tc = L.tc;
        g.color[0] = L.cr;
        g.color[1] = L.cg;
        g.color[2] = L.cb;
        g.color[3] = L.alpha;
        if (!lutOk) {
            g.tc = 0;
            g.lut[0] = g.lut[1] = g.lut[2] = g.lut[3] = -1;
        }

        float hw = L.w * (L.sx == 0 ? 1.0f : L.sx) * 0.5f;
        float hh = L.h * (L.sy == 0 ? 1.0f : L.sy) * 0.5f;
        float cs = cosf(L.rot), sn = sinf(L.rot);
        const float lx[4] = {-hw, hw, -hw, hw};
        const float ly[4] = {-hh, -hh, hh, hh};
        const float uv[4][2] = {{0, 1}, {1, 1}, {0, 0}, {1, 0}};   // 贴图原点在左上，屏幕 +Y 向上
        for (int k = 0; k < 4; k++) {
            float px = L.ax + lx[k] * cs - ly[k] * sn;
            float py = L.ay + lx[k] * sn + ly[k] * cs;
            Vertex v;
            v.x = px / W * 2.0f - 1.0f;
            v.y = py / H * 2.0f - 1.0f;   // WE 场景 +Y 向上
            v.u = uv[k][0];
            v.v = uv[k][1];
            verts.push_back(v);
        }
        m_layers[i] = g;
    }

    if (verts.empty()) return;
    {
        float mnx = 1e9f, mxx = -1e9f, mny = 1e9f, mxy = -1e9f;
        for (auto& v : verts) {
            if (v.x < mnx) mnx = v.x;
            if (v.x > mxx) mxx = v.x;
            if (v.y < mny) mny = v.y;
            if (v.y > mxy) mxy = v.y;
        }
        DbgLog(L"mpkg: ndc bbox x %.3f..%.3f y %.3f..%.3f (W=%d H=%d)", mnx, mxx, mny, mxy,
               (int)W, (int)H);
    }
    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = (UINT)(verts.size() * sizeof(Vertex));
    bd.Usage = D3D11_USAGE_IMMUTABLE;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA sd = {};
    sd.pSysMem = verts.data();
    m_device->CreateBuffer(&bd, &sd, &m_vb);
    m_vbSize = (UINT)verts.size();
}

// 调试：回读纹理统计（仅 FJP_RT_DUMP=1 时启用，排查黑屏/花屏）
static void DumpStagingTex(ID3D11Device* dev, ID3D11DeviceContext* ctx, ID3D11Texture2D* tex, const wchar_t* tag) {
    if (!tex) return;
    D3D11_TEXTURE2D_DESC d = {};
    tex->GetDesc(&d);
    D3D11_TEXTURE2D_DESC sd = d;
    sd.Usage = D3D11_USAGE_STAGING;
    sd.BindFlags = 0;
    sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    sd.MiscFlags = 0;
    ID3D11Texture2D* st = nullptr;
    if (FAILED(dev->CreateTexture2D(&sd, nullptr, &st)) || !st) { DbgLog(L"%s: staging create fail", tag); return; }
    ctx->CopyResource(st, tex);
    D3D11_MAPPED_SUBRESOURCE ms;
    if (SUCCEEDED(ctx->Map(st, 0, D3D11_MAP_READ, 0, &ms))) {
        double sr = 0, sg = 0, sb = 0; int n = 0, nz = 0, mn = 255, mx = 0;
        for (UINT y = 0; y < d.Height; y += 4) {
            const BYTE* p = (const BYTE*)ms.pData + (size_t)y * ms.RowPitch;
            for (UINT x = 0; x < d.Width; x += 4) {
                BYTE b = p[x * 4], g = p[x * 4 + 1], r = p[x * 4 + 2];
                sr += r; sg += g; sb += b; n++;
                int l = (r * 3 + g * 6 + b) / 10;
                if (l < mn) mn = l; if (l > mx) mx = l; if (l > 16) nz++;
            }
        }
        const BYTE* c = (const BYTE*)ms.pData + (size_t)(d.Height / 2) * ms.RowPitch + (d.Width / 2) * 4;
        DbgLog(L"%s: %ux%u meanRGB=%.1f,%.1f,%.1f minL=%d maxL=%d lit=%d/%d center=%u,%u,%u", tag, d.Width, d.Height, sr / n, sg / n, sb / n, mn, mx, nz, n, c[2], c[1], c[0]);
        ctx->Unmap(st, 0);
    } else DbgLog(L"%s: map fail", tag);
    st->Release();
}

void MpkgRenderer::Render(const MpkgScene& scene, float stage) {
    if (!m_device || !m_ctx || !m_outRTV || !m_vb) return;

    static bool s_logged = false;
    if (!s_logged) {
        s_logged = true;
        RECT rc = {};
        GetClientRect(m_hwnd, &rc);
        DbgLog(L"mpkg: render target %ux%u, client %dx%d", m_width, m_height,
               rc.right - rc.left, rc.bottom - rc.top);
    }
    static int s_noLut = -1;
    static bool s_dump = true;
    static int s_solid = -1;
    if (s_solid < 0) {
        wchar_t v[8] = {};
        s_solid = GetEnvironmentVariableW(L"FJP_DEBUG_SOLID", v, 8) ? 1 : 0;
        DbgLog(L"mpkg: clear=%d %.2f %.2f %.2f solid=%d", scene.clearEnabled ? 1 : 0,
               scene.clearR, scene.clearG, scene.clearB, s_solid);
    }
    if (s_noLut < 0) {
        wchar_t v[8] = {};
        s_noLut = GetEnvironmentVariableW(L"FJP_NO_LUT", v, 8) ? 1 : 0;
    }

    float clear[4] = {0, 0, 0, 1};
    if (scene.clearEnabled) {
        clear[0] = scene.clearR;
        clear[1] = scene.clearG;
        clear[2] = scene.clearB;
    }
    if (!m_sceneRTV || !m_sceneSRV || !m_postVB || !m_psPost || !m_outRTV) return;
    m_ctx->ClearRenderTargetView(m_sceneRTV, clear);

    D3D11_VIEWPORT vp = {};
    vp.Width = (float)m_width;
    vp.Height = (float)m_height;
    vp.MaxDepth = 1.0f;
    m_ctx->RSSetViewports(1, &vp);
    ID3D11RenderTargetView* rtv = m_sceneRTV;
    m_ctx->OMSetRenderTargets(1, &rtv, nullptr);

    float blendFactor[4] = {0, 0, 0, 0};
    m_ctx->OMSetBlendState(m_blend, blendFactor, 0xFFFFFFFF);
    m_ctx->RSSetState(m_raster);
    m_ctx->IASetInputLayout(m_layout);
    m_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    UINT stride = sizeof(Vertex), offset = 0;
    m_ctx->IASetVertexBuffers(0, 1, &m_vb, &stride, &offset);
    m_ctx->VSSetShader(m_vs, nullptr, 0);
    m_ctx->PSSetShader(m_ps, nullptr, 0);
    m_ctx->PSSetSamplers(0, 1, &m_sampLinear);

    ID3D11ShaderResourceView* white = nullptr;
    static ID3D11ShaderResourceView* s_white = nullptr;
    if (!s_white) s_white = CreateSolidTex(m_device, 255, 255, 255);
    white = s_white;

    const MpkgLayer* gradeLayer = nullptr;
    for (size_t i = 0; i < m_layers.size(); i++) {
        if (i < scene.visible.size() && !scene.visible[i]) continue;
        const MpkgLayer& Lm = scene.layers[i];
        if (Lm.grade) {
            // projectlayer + color_grading：记录为全屏后期参数，不当作普通贴图画
            if (!Lm.gradeProp.empty()) {
                std::string pv = scene.GetUserProp(Lm.gradeProp);
                if (pv == "false" || pv == "0" || pv.empty()) continue;   // 开关关闭：不叠加调色
            }
            gradeLayer = &Lm;
            continue;
        }
        const GpuLayer& g = m_layers[i];
        ID3D11ShaderResourceView* base = (g.tex >= 0 && g.tex < (int)m_tex.size()) ? m_tex[g.tex] : nullptr;
        if (!base) continue;
        if (s_dump) {
            const MpkgLayer& L = scene.layers[i];
            DbgLog(L"mpkg draw: tex=%d %.0fx%.0f @%.0f,%.0f a=%.2f rgb=%.2f,%.2f,%.2f lut=%d",
                   g.tex, L.w, L.h, L.ax, L.ay, L.alpha, L.cr, L.cg, L.cb, L.hasLut ? 1 : 0);
        }

        D3D11_MAPPED_SUBRESOURCE ms;
        if (SUCCEEDED(m_ctx->Map(m_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
            float* cb = (float*)ms.pData;
            cb[0] = s_solid ? 1.0f : g.color[0];
            cb[1] = s_solid ? 0.0f : g.color[1];
            cb[2] = s_solid ? 1.0f : g.color[2];
            cb[3] = s_solid ? 1.0f : g.color[3];
            bool lut = g.lut[0] >= 0 && g.lut[1] >= 0 && g.lut[2] >= 0 && g.lut[3] >= 0;
            if (s_noLut || s_solid) lut = false;
            cb[4] = stage;
            cb[5] = g.tc;
            cb[6] = lut ? 1.0f : 0.0f;
            cb[7] = 0;
            cb[8] = g.mult[0];
            cb[9] = g.mult[1];
            cb[10] = g.mult[2];
            cb[11] = g.mult[3];
            m_ctx->Unmap(m_cb, 0);
        }
        m_ctx->PSSetConstantBuffers(0, 1, &m_cb);

        ID3D11ShaderResourceView* srvs[5] = {s_solid ? white : base, white, white, white, white};
        if (g.lut[0] >= 0) {
            for (int k = 0; k < 4; k++) {
                int idx = g.lut[k];
                srvs[k + 1] = (idx >= 0 && idx < (int)m_lut.size()) ? m_lut[idx] : white;
            }
        }
        m_ctx->PSSetShaderResources(0, 5, srvs);
        m_ctx->Draw(4, (UINT)g.firstVertex);
    }

    static int s_rtDump = -1;
    if (s_rtDump < 0) { wchar_t vv[8] = {}; s_rtDump = GetEnvironmentVariableW(L"FJP_RT_DUMP", vv, 8) ? 1 : 0; }
    if (s_rtDump) DumpStagingTex(m_device, m_ctx, m_sceneTex, L"mpkg dump sceneRT");

    // ---- 后期通道：场景 RT → 输出 RT，附带 color_grading（若有可见的黄昏/夜晚叠层）----
    ID3D11ShaderResourceView* none[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
    m_ctx->PSSetShaderResources(0, 5, none);
    ID3D11RenderTargetView* brtv = m_outRTV;
    m_ctx->OMSetRenderTargets(1, &brtv, nullptr);
    m_ctx->OMSetBlendState(nullptr, blendFactor, 0xFFFFFFFF);
    m_ctx->RSSetViewports(1, &vp);
    m_ctx->IASetInputLayout(m_layout);
    m_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    UINT pstride = sizeof(Vertex), poffset = 0;
    m_ctx->IASetVertexBuffers(0, 1, &m_postVB, &pstride, &poffset);
    m_ctx->VSSetShader(m_vs, nullptr, 0);
    m_ctx->PSSetShader(m_psPost, nullptr, 0);
    m_ctx->PSSetSamplers(0, 1, &m_sampPoint);
    {
        D3D11_MAPPED_SUBRESOURCE ms;
        if (SUCCEEDED(m_ctx->Map(m_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) {
            float* cb = (float*)ms.pData;
            if (gradeLayer) {
                cb[0] = gradeLayer->gradeChroma;
                cb[1] = gradeLayer->gradeHue;
                cb[2] = gradeLayer->gradeOpacity;
                cb[3] = 1.0f;
                cb[4] = gradeLayer->gradeFilter[0];
                cb[5] = gradeLayer->gradeFilter[1];
                cb[6] = gradeLayer->gradeFilter[2];
                cb[7] = gradeLayer->gradeGrey ? 1.0f : 0.0f;
            } else {
                cb[0] = cb[1] = cb[2] = 0.0f; cb[3] = 0.0f;
                cb[4] = cb[5] = cb[6] = cb[7] = 0.0f;
            }
            m_ctx->Unmap(m_cb, 0);
        }
    }
    m_ctx->PSSetConstantBuffers(0, 1, &m_cb);
    m_ctx->PSSetShaderResources(0, 1, &m_sceneSRV);
    m_ctx->Draw(4, 0);
    ID3D11ShaderResourceView* none1[1] = {nullptr};
    m_ctx->PSSetShaderResources(0, 1, none1);
    m_ctx->OMSetRenderTargets(0, nullptr, nullptr);
    if (s_rtDump) DumpStagingTex(m_device, m_ctx, m_outTex, L"mpkg dump outTex");
    PresentViaGDI();
    s_dump = false;
}

void MpkgRenderer::Resize(UINT w, UINT h) {
    if (!m_device || !m_ctx) return;   // 窗口刚创建、Init 尚未完成时 WM_SIZE 会先到，直接忽略
    if (w < 8 || h < 8) return;
    if (w == m_width && h == m_height) return;
    m_width = w;
    m_height = h;
    m_ctx->OMSetRenderTargets(0, nullptr, nullptr);
    CreateSceneRT();
}

void MpkgRenderer::Shutdown() {
    ReleaseScene();
    SafeRelease(m_blend);
    SafeRelease(m_raster);
    SafeRelease(m_sampLinear);
    SafeRelease(m_sampPoint);
    SafeRelease(m_cb);
    SafeRelease(m_layout);
    SafeRelease(m_vs);
    SafeRelease(m_ps);
    SafeRelease(m_psPost);
    SafeRelease(m_sceneSRV);
    SafeRelease(m_sceneRTV);
    SafeRelease(m_outRTV);
    SafeRelease(m_outTex);
    SafeRelease(m_staging);
    SafeRelease(m_sceneTex);
    SafeRelease(m_postVB);
    if (m_ctx) { m_ctx->ClearState(); m_ctx->Flush(); }
    SafeRelease(m_ctx);
    SafeRelease(m_device);
}
