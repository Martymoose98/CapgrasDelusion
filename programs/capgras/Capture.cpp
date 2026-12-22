#include "Capture.h"

#include <cstdio>
#include <vector>

#include "capgras/Log.h"

static constexpr WORD kBmpMagic = 0x4D42; // "BM"
static constexpr WORD kBitsPerPixel = 24;
static constexpr uint32_t kSourcePixelSize = 4;
static constexpr uint32_t kTargetPixelSize = 3;
static constexpr uint32_t kBmpRowAlignment = 4;

bool CaptureBackBuffer(tp::rhi::Device& Device, tp::rhi::Swapchain& Swapchain, const char* Path)
{
    tp::rhi::TextureDesc Desc = Swapchain.GetBackBuffer().GetDesc();
    Desc.m_Flags = 0;
    Desc.m_Usage = tp::rhi::TextureUsage::Readback;

    const tp::rhi::RefPtr<tp::rhi::Texture> Copy = Device.CreateTexture("capture", Desc);

    if (!Copy)
    {
        return false;
    }

    ID3D11DeviceContext& Context = Device.GetImmediateContext();
    D3D11_MAPPED_SUBRESOURCE Mapped = {};
    Context.CopyResource(Copy->GetResource(), Swapchain.GetBackBuffer().GetResource());

    if (FAILED(Context.Map(Copy->GetResource(), 0, D3D11_MAP_READ, 0, &Mapped)))
    {
        return false;
    }

    const uint32_t RowSize = (Desc.m_Width * kTargetPixelSize + kBmpRowAlignment - 1) / kBmpRowAlignment * kBmpRowAlignment;
    std::vector<uint8_t> Pixels(size_t{ RowSize } * Desc.m_Height);

    for (uint32_t Y = 0; Y < Desc.m_Height; ++Y)
    {
        const uint8_t* From = static_cast<const uint8_t*>(Mapped.pData) + size_t{ Mapped.RowPitch } * Y;
        uint8_t* To = Pixels.data() + size_t{ RowSize } * (Desc.m_Height - 1 - Y); // a BMP starts at the bottom

        for (uint32_t X = 0; X < Desc.m_Width; ++X)
        {
            To[0] = From[2]; // RGBA to BGR
            To[1] = From[1];
            To[2] = From[0];
            From += kSourcePixelSize;
            To += kTargetPixelSize;
        }
    }

    Context.Unmap(Copy->GetResource(), 0);

    BITMAPFILEHEADER File = {};
    File.bfType = kBmpMagic;
    File.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    File.bfSize = static_cast<DWORD>(File.bfOffBits + Pixels.size());

    BITMAPINFOHEADER Info = {};
    Info.biSize = sizeof(Info);
    Info.biWidth = static_cast<LONG>(Desc.m_Width);
    Info.biHeight = static_cast<LONG>(Desc.m_Height);
    Info.biPlanes = 1;
    Info.biBitCount = kBitsPerPixel;

    FILE* Out = nullptr;

    if (fopen_s(&Out, Path, "wb") != 0)
    {
        capgras::Log("cannot write %s", Path);
        return false;
    }

    const bool IsWritten = fwrite(&File, sizeof(File), 1, Out) == 1 && fwrite(&Info, sizeof(Info), 1, Out) == 1 &&
                           fwrite(Pixels.data(), Pixels.size(), 1, Out) == 1;

    return (fclose(Out) == 0) && IsWritten;
}
