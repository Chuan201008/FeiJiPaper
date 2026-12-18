// render.h - mpkg 场景的 D3D11 合成渲染器（静态图层 + LUT 时段调色）
#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <map>
#include <d3d11.h>
#include "scene.h"
#include "tex.h"

class MpkgRenderer {
public:
    ~MpkgRenderer();

    bool Init(HWND hwnd, std::string* err);
    void Shutdown();
    bool Ready() const { return m_device != nullptr; }

    // 上传场景用到的全部贴图（从解包目录的 materials\*.tex）
    bool UploadScene(const MpkgScene& scene, const std::wstring& dir, std::string* err);
    void ReleaseScene();

    // 按当前可见性 + 时段 stage（0..4）绘制一帧
    void Render(const MpkgScene& scene, float stage);

    void Resize(UINT w, UINT h);

private:
    struct GpuLayer {
        int firstVertex = 0;
        int tex = -1;
        int lut[4] = {-1, -1, -1, -1};
        float mult[4] = {1, 1, 1, 1};
        float tc = 0;
        float color[4] = {1, 1, 1, 1};
    };

    bool CompileShaders(std::string* err);
    bool CreateSceneRT();
    bool PresentViaGDI();
    bool CreateTexture(const TexImage& img, ID3D11ShaderResourceView** out);
    void BuildGeometry(const MpkgScene& scene);

    HWND m_hwnd = nullptr;
    ID3D11Device* m_device = nullptr;
    ID3D11DeviceContext* m_ctx = nullptr;
    // 说明：桌面壁纸窗口挂在 WorkerW 下，被桌面图标层整屏覆盖，DXGI 交换链 Present 会返回
    // DXGI_STATUS_OCCLUDED 而完全不显示，因此这里不用交换链：D3D11 离屏渲染 → 回读 → GDI 贴到窗口
    ID3D11Texture2D* m_outTex = nullptr;        // 后期输出
    ID3D11RenderTargetView* m_outRTV = nullptr;
    ID3D11Texture2D* m_staging = nullptr;       // CPU 回读
    ID3D11VertexShader* m_vs = nullptr;
    ID3D11PixelShader* m_ps = nullptr;
    ID3D11PixelShader* m_psPost = nullptr;      // 全屏后期（color_grading 时段调色）
    ID3D11Texture2D* m_sceneTex = nullptr;      // 场景先画到离屏 RT，再经后期通道画到 m_outTex
    ID3D11RenderTargetView* m_sceneRTV = nullptr;
    ID3D11ShaderResourceView* m_sceneSRV = nullptr;
    ID3D11Buffer* m_postVB = nullptr;           // 全屏四边形
    ID3D11InputLayout* m_layout = nullptr;
    ID3D11Buffer* m_cb = nullptr;
    ID3D11Buffer* m_vb = nullptr;
    ID3D11SamplerState* m_sampLinear = nullptr;
    ID3D11SamplerState* m_sampPoint = nullptr;
    ID3D11BlendState* m_blend = nullptr;
    ID3D11RasterizerState* m_raster = nullptr;

    std::vector<ID3D11ShaderResourceView*> m_tex;      // 按 scene.textures 顺序
    std::map<std::string, int> m_texSlot;
    std::vector<ID3D11ShaderResourceView*> m_lut;
    std::map<std::string, int> m_lutSlot;
    std::vector<GpuLayer> m_layers;
    UINT m_vbSize = 0;

    UINT m_width = 0, m_height = 0;
};
