#include "ui/Renderer.h"
#include "core/Common.h"

#include <d2d1_3.h>

#include <algorithm>

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dcomp.lib")

namespace ui {

Renderer::~Renderer() { Shutdown(); }

bool Renderer::Init(HWND hwnd) {
  hwnd_ = hwnd;
  if (!CreateDeviceResources()) return false;
  UINT dpi = GetDpiForWindow(hwnd);
  dpiScale_ = dpi ? static_cast<float>(dpi) / 96.f : 1.f;
  RECT rc{};
  GetClientRect(hwnd, &rc);
  width_ = std::max(1L, rc.right - rc.left);
  height_ = std::max(1L, rc.bottom - rc.top);
  if (!CreateSwapChain()) return false;
  ok_ = true;
  return true;
}

bool Renderer::CreateDeviceResources() {
  UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
  D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
                                D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
  HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels,
                                 static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION, &d3d_,
                                 nullptr, nullptr);
  if (FAILED(hr)) {
    // WARP keeps the app usable over RDP and in VMs.
    hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels,
                           static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION, &d3d_,
                           nullptr, nullptr);
  }
  if (FAILED(hr)) {
    CLog::Write(L"renderer: D3D11CreateDevice failed 0x%08lX", static_cast<unsigned long>(hr));
    return false;
  }

  if (FAILED(d3d_.As(&dxgiDevice_))) return false;

  if (FAILED(DCompositionCreateDevice(dxgiDevice_.Get(), IID_PPV_ARGS(&comp_)))) {
    CLog::Write(L"renderer: DirectComposition unavailable");
    return false;
  }

  D2D1_FACTORY_OPTIONS opts{};
  hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &opts,
                         reinterpret_cast<void**>(factory_.GetAddressOf()));
  if (FAILED(hr)) return false;

  if (FAILED(factory_->CreateDevice(dxgiDevice_.Get(), &d2dDevice_))) return false;
  if (FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc_)))
    return false;

  hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                           reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf()));
  if (FAILED(hr)) return false;

  if (SUCCEEDED(dwrite_->CreateTypography(&typo_))) {
    DWRITE_FONT_FEATURE feature{DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1};
    typo_->AddFontFeature(feature);
  }

  D2D1_STROKE_STYLE_PROPERTIES ssp = D2D1::StrokeStyleProperties(
      D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND,
      10.f, D2D1_DASH_STYLE_SOLID, 0.f);
  factory_->CreateStrokeStyle(ssp, nullptr, 0, &stroke_);
  return true;
}

bool Renderer::CreateSwapChain() {
  ComPtr<IDXGIAdapter> adapter;
  if (FAILED(dxgiDevice_->GetAdapter(&adapter))) return false;
  ComPtr<IDXGIFactory2> factory;
  if (FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) return false;

  DXGI_SWAP_CHAIN_DESC1 desc{};
  desc.Width = static_cast<UINT>(width_);
  desc.Height = static_cast<UINT>(height_);
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  desc.BufferCount = 2;
  desc.Scaling = DXGI_SCALING_STRETCH;
  desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
  desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;

  HRESULT hr = factory->CreateSwapChainForComposition(d3d_.Get(), &desc, nullptr, &swap_);
  if (FAILED(hr)) {
    CLog::Write(L"renderer: CreateSwapChainForComposition failed 0x%08lX",
                static_cast<unsigned long>(hr));
    return false;
  }

  ComPtr<IDXGISurface> surface;
  if (FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(&surface)))) return false;

  D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
      D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.f, 96.f);
  if (FAILED(dc_->CreateBitmapFromDxgiSurface(surface.Get(), &props, &target_))) return false;
  dc_->SetTarget(target_.Get());

  if (FAILED(dc_->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), &brush_))) return false;

  hr = comp_->CreateTargetForHwnd(hwnd_, TRUE, &compTarget_);
  if (FAILED(hr)) return false;
  hr = comp_->CreateVisual(&compVisual_);
  if (FAILED(hr)) return false;
  compVisual_->SetContent(swap_.Get());
  compTarget_->SetRoot(compVisual_.Get());
  comp_->Commit();
  return true;
}

void Renderer::ReleaseSizeResources() {
  if (dc_) dc_->SetTarget(nullptr);
  target_.Reset();
}

bool Renderer::Resize(int pixelWidth, int pixelHeight) {
  if (!ok_ || !swap_) return false;
  if (pixelWidth <= 0 || pixelHeight <= 0) return false;
  if (pixelWidth == width_ && pixelHeight == height_) return false;

  dc_->SetTarget(nullptr);
  target_.Reset();
  if (FAILED(swap_->ResizeBuffers(0, static_cast<UINT>(pixelWidth), static_cast<UINT>(pixelHeight),
                                  DXGI_FORMAT_UNKNOWN, 0))) {
    CLog::Write(L"renderer: ResizeBuffers failed");
    return false;
  }
  width_ = pixelWidth;
  height_ = pixelHeight;

  ComPtr<IDXGISurface> surface;
  if (FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(&surface)))) return false;
  D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
      D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.f, 96.f);
  if (FAILED(dc_->CreateBitmapFromDxgiSurface(surface.Get(), &props, &target_))) return false;
  dc_->SetTarget(target_.Get());
  return true;
}

void Renderer::OnDpiChanged(UINT dpi) {
  dpiScale_ = dpi ? static_cast<float>(dpi) / 96.f : 1.f;
  formats_.clear();
}

void Renderer::Begin() {
  if (!ok_) return;
  dc_->BeginDraw();
  dc_->SetTransform(D2D1::Matrix3x2F::Scale(dpiScale_, dpiScale_));
  dc_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
  dc_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
}

bool Renderer::End() {
  if (!ok_) return false;
  const HRESULT hr = dc_->EndDraw();
  if (FAILED(hr)) {
    CLog::Write(L"renderer: EndDraw 0x%08lX", static_cast<unsigned long>(hr));
    return false;
  }
  if (swap_) swap_->Present(1, 0);
  if (comp_) comp_->Commit();
  return true;
}

void Renderer::Shutdown() {
  ReleaseSizeResources();
  formats_.clear();
  gradients_.clear();
  brush_.Reset();
  stroke_.Reset();
  typo_.Reset();
  dwrite_.Reset();
  dc_.Reset();
  d2dDevice_.Reset();
  factory_.Reset();
  compVisual_.Reset();
  compTarget_.Reset();
  comp_.Reset();
  swap_.Reset();
  dxgiDevice_.Reset();
  d3d_.Reset();
  ok_ = false;
}

ID2D1SolidColorBrush* Renderer::Brush(Col c) {
  if (!brush_) return nullptr;
  brush_->SetColor(c.ToD2D());
  return brush_.Get();
}

ID2D1StrokeStyle* Renderer::Style() { return stroke_.Get(); }

ID2D1LinearGradientBrush* Renderer::Gradient(Col a, Col b, D2D1_POINT_2F p0,
                                             D2D1_POINT_2F p1) {
  if (!dc_) return nullptr;
  auto pack = [](Col c) {
    auto q = [](float v) { return static_cast<uint32_t>(v * 255.f + 0.5f) & 0xFFu; };
    return (static_cast<uint64_t>(q(c.r)) << 24) | (static_cast<uint64_t>(q(c.g)) << 16) |
           (static_cast<uint64_t>(q(c.b)) << 8) | static_cast<uint64_t>(q(c.a));
  };
  const uint64_t key = (pack(a) << 32) ^ pack(b);
  auto it = gradients_.find(key);
  if (it == gradients_.end()) {
    D2D1_GRADIENT_STOP stops[2] = {{0.f, a.ToD2D()}, {1.f, b.ToD2D()}};
    ComPtr<ID2D1GradientStopCollection> coll;
    if (FAILED(dc_->CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP,
                                                 &coll)))
      return nullptr;
    ComPtr<ID2D1LinearGradientBrush> brush;
    if (FAILED(dc_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(p0, p1),
                                              coll.Get(), &brush)))
      return nullptr;
    if (gradients_.size() > 64) gradients_.clear();
    it = gradients_.emplace(key, std::move(brush)).first;
  }
  it->second->SetStartPoint(p0);
  it->second->SetEndPoint(p1);
  return it->second.Get();
}

IDWriteTextFormat* Renderer::Format(float size, DWRITE_FONT_WEIGHT weight,
                                    DWRITE_TEXT_ALIGNMENT align,
                                    DWRITE_PARAGRAPH_ALIGNMENT valign, bool wrap, bool ellipsis) {
  if (!dwrite_) return nullptr;
  FormatKey key{static_cast<int>(size * 10.f + 0.5f), static_cast<int>(weight),
                static_cast<int>(align), static_cast<int>(valign), wrap, ellipsis};
  auto it = formats_.find(key);
  if (it != formats_.end()) return it->second.Get();

  ComPtr<IDWriteTextFormat> fmt;
  if (FAILED(dwrite_->CreateTextFormat(L"Segoe UI Variable Display", nullptr, weight,
                                       DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size,
                                       L"en-us", &fmt)) ||
      !fmt) {
    if (FAILED(dwrite_->CreateTextFormat(L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                         DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", &fmt)))
      return nullptr;
  }
  fmt->SetTextAlignment(align);
  fmt->SetParagraphAlignment(valign);
  fmt->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
  if (ellipsis) {
    DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    ComPtr<IDWriteInlineObject> sign;
    if (SUCCEEDED(dwrite_->CreateEllipsisTrimmingSign(fmt.Get(), &sign))) {
      fmt->SetTrimming(&trimming, sign.Get());
    }
  }
  auto [inserted, ok] = formats_.emplace(key, std::move(fmt));
  (void)ok;
  return inserted->second.Get();
}

}  // namespace ui
