#include <competitive16/image.h>

#include <algorithm>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <wincodec.h>
#include <wrl/client.h>

namespace competitive16
{
    namespace
    {
        using Microsoft::WRL::ComPtr;

        // A picture larger than this a side is refused before any pixel is decoded.
        constexpr UINT kMaxSourceSide = 8192;

        // Keeps COM initialized on this thread for the object's lifetime, unless the thread already
        // runs COM in another mode, which serves as well.
        class ComScope
        {
            bool owns_{};

        public:
            ComScope() :
                owns_(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
            {
            }

            ~ComScope()
            {
                if (owns_)
                {
                    CoUninitialize();
                }
            }

            ComScope(const ComScope&) = delete;
            ComScope& operator=(const ComScope&) = delete;
        };

        bool Decode(std::string_view file, int max_side, Image& out)
        {
            ComPtr<IWICImagingFactory> factory;
            ComPtr<IWICStream> stream;
            ComPtr<IWICBitmapDecoder> decoder;
            ComPtr<IWICBitmapFrameDecode> frame;
            ComPtr<IWICBitmapScaler> scaler;
            ComPtr<IWICFormatConverter> converter;
            UINT width = 0;
            UINT height = 0;

            if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                    IID_PPV_ARGS(&factory))) ||
                FAILED(factory->CreateStream(&stream)) ||
                FAILED(stream->InitializeFromMemory((BYTE*)file.data(), (DWORD)file.size())) ||
                FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand,
                    &decoder)) ||
                FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&width, &height)))
            {
                return false;
            }

            if (width == 0 || height == 0 || width > kMaxSourceSide || height > kMaxSourceSide)
            {
                return false;
            }

            UINT longest = std::max(width, height);
            UINT target_width = width;
            UINT target_height = height;

            if (longest > (UINT)max_side)
            {
                target_width = std::max(width * (UINT)max_side / longest, 1u);
                target_height = std::max(height * (UINT)max_side / longest, 1u);
            }

            if (FAILED(factory->CreateBitmapScaler(&scaler)) ||
                FAILED(scaler->Initialize(frame.Get(), target_width, target_height, WICBitmapInterpolationModeFant)) ||
                FAILED(factory->CreateFormatConverter(&converter)) ||
                FAILED(converter->Initialize(scaler.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                    nullptr, 0.0, WICBitmapPaletteTypeCustom)))
            {
                return false;
            }

            std::vector<uint8_t> rgba((size_t)target_width * target_height * 4);

            if (FAILED(converter->CopyPixels(nullptr, target_width * 4, (UINT)rgba.size(), rgba.data())))
            {
                return false;
            }

            out.width = (int)target_width;
            out.height = (int)target_height;
            out.rgba = std::move(rgba);

            return true;
        }
    } // namespace

    bool DecodeImage(std::string_view file, int max_side, Image& out)
    {
        out = Image{};

        if (file.empty() || max_side <= 0)
        {
            return false;
        }

        ComScope com;

        return Decode(file, max_side, out);
    }
} // namespace competitive16
