#pragma once

#include <d3d11.h>
#include <wincodec.h>
#include <unordered_map>
#include <string>

#pragma comment(lib, "windowscodecs.lib")

namespace textures {

class texture_manager {
private:
    std::unordered_map<std::string, ID3D11ShaderResourceView*> cache;
    bool com_initialized = false;

    ID3D11ShaderResourceView* create_from_memory(ID3D11Device* device, LPCVOID data, UINT size) {
        if (!device || !data || !size) return nullptr;

        if (!com_initialized) {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            com_initialized = true;
        }

        IWICImagingFactory* factory = nullptr;
        IWICStream* stream = nullptr;
        IWICBitmapDecoder* decoder = nullptr;
        IWICBitmapFrameDecode* frame = nullptr;
        IWICBitmapScaler* scaler = nullptr;
        IWICFormatConverter* converter = nullptr;
        ID3D11Texture2D* texture = nullptr;
        ID3D11ShaderResourceView* srv = nullptr;
        BYTE* pixels = nullptr;

        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_IWICImagingFactory, (LPVOID*)&factory))) goto done;
        if (FAILED(factory->CreateStream(&stream))) goto done;
        if (FAILED(stream->InitializeFromMemory((BYTE*)data, size))) goto done;
        if (FAILED(factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, &decoder))) goto done;
        if (FAILED(decoder->GetFrame(0, &frame))) goto done;
        if (FAILED(factory->CreateBitmapScaler(&scaler))) goto done;
        if (FAILED(scaler->Initialize(frame, 30, 30, WICBitmapInterpolationModeHighQualityCubic))) goto done;
        if (FAILED(factory->CreateFormatConverter(&converter))) goto done;
        if (FAILED(converter->Initialize(scaler, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                                         nullptr, 0.0, WICBitmapPaletteTypeCustom))) goto done;

        {
            UINT width = 30, height = 30;
            UINT stride = width * 4;
            UINT buffer_size = stride * height;
            pixels = new BYTE[buffer_size];
            if (FAILED(converter->CopyPixels(nullptr, stride, buffer_size, pixels))) {
                delete[] pixels;
                pixels = nullptr;
                goto done;
            }

            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = width;
            desc.Height = height;
            desc.MipLevels = 1;
            desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

            D3D11_SUBRESOURCE_DATA init{};
            init.pSysMem = pixels;
            init.SysMemPitch = stride;

            HRESULT hr = device->CreateTexture2D(&desc, &init, &texture);
            delete[] pixels;
            pixels = nullptr;
            if (FAILED(hr)) goto done;

            D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc{};
            srv_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            srv_desc.Texture2D.MostDetailedMip = 0;
            srv_desc.Texture2D.MipLevels = 1;
            if (FAILED(device->CreateShaderResourceView(texture, &srv_desc, &srv))) srv = nullptr;
        }

    done:
        if (texture) texture->Release();
        if (converter) converter->Release();
        if (scaler) scaler->Release();
        if (frame) frame->Release();
        if (decoder) decoder->Release();
        if (stream) stream->Release();
        if (factory) factory->Release();
        return srv;
    }

public:
    ID3D11ShaderResourceView* get(ID3D11Device* device, const std::string& name, LPCVOID data, UINT size) {
        if (!device || !data || !size) return nullptr;
        auto it = cache.find(name);
        if (it != cache.end() && it->second) return it->second;
        ID3D11ShaderResourceView* srv = create_from_memory(device, data, size);
        if (srv) cache[name] = srv;
        return srv;
    }

    void clear() {
        for (auto& pair : cache) if (pair.second) pair.second->Release();
        cache.clear();
    }

    ~texture_manager() { clear(); }
};

}

inline textures::texture_manager g_textures;
