#include "text.hpp"

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <cmath>
#include <map>
#include <tuple>

namespace shadows {
using Microsoft::WRL::ComPtr;
namespace {
struct Line {
    ComPtr<IDWriteTextLayout> layout;
    ImVec2 size{};
    float left = 0;
    ImFontAtlasRectId tile = ImFontAtlasRectId_Invalid;
    int frame = 0;
};

constexpr int padding = 3;

// Draw a white grayscale mask. ImGui tints it like a glyph, including during fades.
bool rasterize(Line& line, ID2D1DCRenderTarget* target, ID2D1Brush* brush) {
    const int w = static_cast<int>(line.size.x)+2*padding;
    const int h = static_cast<int>(line.size.y)+2*padding;
    auto* atlas = ImGui::GetIO().Fonts;
    if (w>=atlas->TexMaxWidth || h>=atlas->TexMaxHeight) return false;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* data = nullptr;
    const auto dc = CreateCompatibleDC(nullptr);
    if (!dc) return false;
    const auto bitmap = CreateDIBSection(dc,&info,DIB_RGB_COLORS,&data,nullptr,0);
    if (!bitmap) { DeleteDC(dc); return false; }
    const auto previous = SelectObject(dc,bitmap);
    const RECT area{0,0,w,h};
    if (SUCCEEDED(target->BindDC(dc,&area))) {
        target->BeginDraw();
        target->Clear(D2D1::ColorF(D2D1::ColorF::Black));
        target->DrawTextLayout({padding-line.left,padding},line.layout.Get(),brush);
        if (SUCCEEDED(target->EndDraw())) {
            ImFontAtlasRect rect;
            line.tile = atlas->AddCustomRect(w,h,&rect);
            if (line.tile!=ImFontAtlasRectId_Invalid) {
                for (int y=0; y<h; ++y) {
                    auto* dst = static_cast<unsigned char*>(atlas->TexData->GetPixelsAt(rect.x,rect.y+y));
                    const auto* src = static_cast<const unsigned char*>(data)+y*w*4;
                    for (int x=0; x<w; ++x) {
                        if (atlas->TexData->BytesPerPixel==4)
                            reinterpret_cast<ImU32*>(dst)[x] = IM_COL32(255,255,255,src[x*4]);
                        else dst[x] = src[x*4];
                    }
                }
            }
        }
    }
    SelectObject(dc,previous);
    DeleteObject(bitmap);
    DeleteDC(dc);
    return line.tile!=ImFontAtlasRectId_Invalid;
}
} // namespace

struct TextRenderer::Storage {
    Language language = Language::English;
    ImFont *medium{}, *bold{};
    std::map<std::string,std::string,std::less<>> labels;
    std::map<std::tuple<std::string,float,float,DWRITE_FONT_WEIGHT>,Line> lines;
    ComPtr<IDWriteFactory> write;
    ComPtr<ID2D1Factory> factory;
    ComPtr<ID2D1DCRenderTarget> target;
    ComPtr<ID2D1SolidColorBrush> brush;

    bool initialize() {
        if (brush) return true;
        if (!write && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                             reinterpret_cast<IUnknown**>(write.GetAddressOf())))) return false;
        if (!factory && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf()))) return false;
        const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
        if (FAILED(factory->CreateDCRenderTarget(&props,&target))) return false;
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        return SUCCEEDED(target->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White),&brush));
    }

    Line* get(ImFont* font, float pixels, const char* text, float wrap) {
        if (!TextRenderer::needsShaping(text) || !initialize()) return nullptr;
        const auto weight = font==bold ? DWRITE_FONT_WEIGHT_BOLD :
                            font==medium ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL;
        auto& line = lines[{text,pixels,wrap,weight}];
        line.frame = ImGui::GetFrameCount();
        if (line.layout) return &line;
        const auto chars = wide(text);
        const auto has = [&](wchar_t first,wchar_t last) {
            return std::ranges::any_of(chars,[&](wchar_t c){ return c>=first && c<=last; });
        };
        const bool rtl = has(0x0600,0x08ff);
        const bool indic = has(0x0900,0x09ff);
        const bool chinese = has(0x3400,0x9fff);
        const auto name = indic ? L"Nirmala UI" : chinese ? L"Microsoft YaHei UI" : L"Segoe UI";
        const auto tag = chinese ? L"zh-CN" : locales[static_cast<size_t>(language)].tag;
        ComPtr<IDWriteTextFormat> format;
        if (FAILED(write->CreateTextFormat(name,nullptr,weight,DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,pixels*(chinese ? .83f : .90f),tag,&format))) return nullptr;
        if (rtl) format->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
        if (wrap<=0) format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        if (FAILED(write->CreateTextLayout(chars.data(),static_cast<UINT32>(chars.size()),format.Get(),
                wrap>0 ? wrap : 16384.f,16384,&line.layout))) return nullptr;
        DWRITE_TEXT_METRICS metrics{};
        if (FAILED(line.layout->GetMetrics(&metrics))) { line.layout.Reset(); return nullptr; }
        line.size = {std::ceil(metrics.widthIncludingTrailingWhitespace),std::ceil(metrics.height)};
        line.left = metrics.left;
        return &line;
    }
};

TextRenderer::TextRenderer() : storage(std::make_unique<Storage>()) {}
TextRenderer::~TextRenderer() = default;

void TextRenderer::begin(Language language, ImFont* medium, ImFont* bold) {
    auto& cache = *storage;
    const bool reset = language!=cache.language;
    cache.language = language;
    cache.medium = medium;
    cache.bold = bold;
    if (reset || cache.labels.size()>750) cache.labels.clear();
    // Reclaim old sizes, changing timestamps and search edits on the next frame.
    const int cutoff = ImGui::GetFrameCount()-3;
    std::erase_if(cache.lines,[&](const auto& item) {
        const auto& line = item.second;
        if (!reset && line.frame>=cutoff) return false;
        if (line.tile!=ImFontAtlasRectId_Invalid) ImGui::GetIO().Fonts->RemoveCustomRect(line.tile);
        return true;
    });
}

const char* TextRenderer::label(const char* english) {
    if (storage->language==Language::English) return english;
    auto& labels = storage->labels;
    if (auto it=labels.find(english); it!=labels.end()) return it->second.c_str();
    return labels.emplace(english,translate(storage->language,english)).first->second.c_str();
}

bool TextRenderer::needsShaping(const char* utf8) {
    // Latin, common punctuation and product IDs use the existing Segoe UI atlas.
    for (const auto* p=reinterpret_cast<const unsigned char*>(utf8); *p; ++p)
        if (*p>=0xd6 && *p!=0xe2) return true;
    return false;
}

ImVec2 TextRenderer::measure(ImFont* font, float pixels, const char* text, float wrap) {
    if (auto line=storage->get(font,pixels,text,wrap)) return line->size;
    return font->CalcTextSizeA(pixels,FLT_MAX,wrap,text);
}

void TextRenderer::draw(ImDrawList* list, ImFont* font, float pixels, ImVec2 point, ImU32 color,
                        const char* text, float wrap) {
    if (auto line=storage->get(font,pixels,text,wrap)) {
        if (point.y+line->size.y+padding<list->GetClipRectMin().y || point.y-padding>list->GetClipRectMax().y) return;
        auto atlas = ImGui::GetIO().Fonts;
        ImFontAtlasRect rect;
        if ((line->tile!=ImFontAtlasRectId_Invalid || rasterize(*line,storage->target.Get(),storage->brush.Get())) &&
            atlas->GetCustomRect(line->tile,&rect)) {
            const ImVec2 origin{point.x-padding,point.y-padding};
            list->AddImage(atlas->TexRef,origin,{origin.x+rect.w,origin.y+rect.h},rect.uv0,rect.uv1,color);
            return;
        }
    }
    list->AddText(font,pixels,point,color,text,nullptr,wrap);
}

float TextRenderer::caret(ImFont* font, float pixels, const char* text, size_t byteIndex) {
    const auto prefix = std::string_view(text).substr(0,byteIndex);
    if (auto line=storage->get(font,pixels,text,0)) {
        FLOAT x{},y{};
        DWRITE_HIT_TEST_METRICS hit{};
        if (SUCCEEDED(line->layout->HitTestTextPosition(static_cast<UINT32>(wide(prefix).size()),FALSE,&x,&y,&hit)))
            return x-line->left;
    }
    return font->CalcTextSizeA(pixels,FLT_MAX,0,text,text+prefix.size()).x;
}

int TextRenderer::hitTest(ImFont* font, float pixels, const char* text, float x) {
    auto line = storage->get(font,pixels,text,0);
    if (!line) return -1;
    BOOL trailing{}, inside{};
    DWRITE_HIT_TEST_METRICS hit{};
    if (FAILED(line->layout->HitTestPoint(x+line->left,line->size.y*.5f,&trailing,&inside,&hit))) return -1;
    // DirectWrite returns UTF-16 cluster offsets. ImGui indexes its UTF-8 buffer by byte.
    const auto units = hit.textPosition+(trailing ? hit.length : 0);
    if (!units) return 0;
    const auto chars = wide(text);
    if (units>chars.size()) return -1;
    const int bytes = WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,chars.data(),
                                           static_cast<int>(units),nullptr,0,nullptr,nullptr);
    return bytes ? bytes : -1;
}

void TextRenderer::selection(ImDrawList* list, ImFont* font, float pixels, const char* text,
                             int start, int end, ImVec2 origin, float halfHeight, ImU32 color) {
    if (start>end) std::swap(start,end);
    const auto rect = [&](float left,float right) {
        list->AddRectFilled({origin.x+left,origin.y-halfHeight},{origin.x+right,origin.y+halfHeight},color);
    };
    if (auto line=storage->get(font,pixels,text,0)) {
        // A single logical selection can span separate visual runs in mixed-direction text.
        const std::string_view value(text);
        const auto offset = static_cast<UINT32>(wide(value.substr(0,start)).size());
        const auto length = static_cast<UINT32>(wide(value.substr(start,end-start)).size());
        DWRITE_HIT_TEST_METRICS runs[sizeof(Filter::query)];
        UINT32 count{};
        if (SUCCEEDED(line->layout->HitTestTextRange(offset,length,-line->left,0,runs,
                                                      static_cast<UINT32>(std::size(runs)),&count))) {
            for (UINT32 i=0; i<count; ++i) rect(runs[i].left,runs[i].left+runs[i].width);
            return;
        }
    }
    const float a = caret(font,pixels,text,start), b = caret(font,pixels,text,end);
    rect(std::min(a,b),std::max(a,b));
}
} // namespace shadows
