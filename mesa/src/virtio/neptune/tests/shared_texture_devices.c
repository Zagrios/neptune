/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Exercise the shipped D3D11 and DXGI vtables and the render server.
 * Run scripts/test-shared-texture-devices.sh on macOS.
 */

#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr)                                                         \
   do {                                                                     \
      HRESULT hr = (expr);                                                  \
      if (FAILED(hr)) {                                                     \
         fprintf(stderr, "FAIL  %s:%d: %s failed: %#lx\n",                  \
                 __FILE__, __LINE__, #expr, (unsigned long)hr);              \
         exit(EXIT_FAILURE);                                                \
      }                                                                     \
   } while (0)

enum { SIDE = 32 };

static const D3D11_TEXTURE2D_DESC shared_desc = {
   .Width = SIDE,
   .Height = SIDE,
   .MipLevels = 1,
   .ArraySize = 1,
   .Format = DXGI_FORMAT_B8G8R8A8_UNORM,
   .SampleDesc.Count = 1,
   .Usage = D3D11_USAGE_DEFAULT,
   .BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE,
   .MiscFlags = D3D11_RESOURCE_MISC_SHARED,
};

static void
create_device(ID3D11Device **device, ID3D11DeviceContext **context)
{
   CHECK(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL,
                           0, D3D11_SDK_VERSION, device, NULL, context));
}

static int
read_pixels(ID3D11Device *device, ID3D11DeviceContext *context,
            ID3D11Texture2D *texture, const uint32_t *pixels)
{
   D3D11_TEXTURE2D_DESC desc = shared_desc;
   desc.Usage = D3D11_USAGE_STAGING;
   desc.BindFlags = 0;
   desc.MiscFlags = 0;
   desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
   ID3D11Texture2D *staging;
   CHECK(ID3D11Device_CreateTexture2D(device, &desc, NULL, &staging));
   ID3D11DeviceContext_CopyResource(context, (ID3D11Resource *)staging,
                                    (ID3D11Resource *)texture);
   D3D11_MAPPED_SUBRESOURCE mapped;
   CHECK(ID3D11DeviceContext_Map(context, (ID3D11Resource *)staging,
                                 0, D3D11_MAP_READ, 0, &mapped));
   int match = 1;
   for (unsigned y = 0; y < SIDE; y++) {
      const uint8_t *row = (uint8_t *)mapped.pData + y * mapped.RowPitch;
      if (memcmp(row, pixels + y * SIDE, SIDE * sizeof(*pixels))) {
         match = 0;
         break;
      }
   }
   ID3D11DeviceContext_Unmap(context, (ID3D11Resource *)staging, 0);
   ID3D11Texture2D_Release(staging);
   return match;
}

/* Flush submits the writes. A blocking staging read on the writer waits
 * for completion before the other device reads the same backing memory.
 */
static int
write_pixels(ID3D11Device *device, ID3D11DeviceContext *context,
             ID3D11Texture2D *texture, uint32_t *pixels, uint32_t color)
{
   for (unsigned i = 0; i < SIDE * SIDE; i++)
      pixels[i] = color ^ i;
   ID3D11DeviceContext_UpdateSubresource(context, (ID3D11Resource *)texture,
                                         0, NULL, pixels,
                                         SIDE * sizeof(*pixels), 0);
   ID3D11DeviceContext_Flush(context);
   return read_pixels(device, context, texture, pixels);
}

static int
check_import(ID3D11Texture2D *texture, ID3D11Device *device)
{
   D3D11_TEXTURE2D_DESC desc = {0};
   ID3D11Texture2D_GetDesc(texture, &desc);
   int correct_desc = desc.Width == shared_desc.Width &&
                      desc.Height == shared_desc.Height &&
                      desc.Format == shared_desc.Format &&
                      desc.MipLevels == shared_desc.MipLevels &&
                      desc.ArraySize == shared_desc.ArraySize &&
                      desc.BindFlags == shared_desc.BindFlags;
   if (!correct_desc)
      fprintf(stderr, "Unexpected GetDesc: %ux%u format %u mips %u array %u "
              "bind %#x\n", desc.Width, desc.Height, desc.Format,
              desc.MipLevels, desc.ArraySize, desc.BindFlags);

   ID3D11Device *owner = NULL;
   ID3D11Texture2D_GetDevice(texture, &owner);
   int correct_device = owner == device;
   if (owner)
      ID3D11Device_Release(owner);
   if (!correct_device)
      fputs("GetDevice on the imported texture did not return B\n", stderr);
   return correct_desc && correct_device;
}

static IDXGIResource *
export_texture(ID3D11Texture2D *texture, HANDLE *handle)
{
   IDXGIResource *dxgi;
   CHECK(ID3D11Texture2D_QueryInterface(texture, &IID_IDXGIResource,
                                        (void **)&dxgi));
   CHECK(IDXGIResource_GetSharedHandle(dxgi, handle));
   return dxgi;
}

/* A must not submit any commands before B writes. If A's first use submits
 * a deferred zero-fill, it will erase the completed write from B.
 */
static int
consumer_writes_first(ID3D11Device *a, ID3D11DeviceContext *context_a,
                      ID3D11Device *b, ID3D11DeviceContext *context_b)
{
   ID3D11Texture2D *source, *opened;
   CHECK(ID3D11Device_CreateTexture2D(a, &shared_desc, NULL, &source));
   HANDLE handle;
   IDXGIResource *dxgi = export_texture(source, &handle);
   CHECK(ID3D11Device_OpenSharedResource(b, handle, &IID_ID3D11Texture2D,
                                         (void **)&opened));
   IDXGIResource_Release(dxgi);
   uint32_t pixels[SIDE * SIDE];
   int local = write_pixels(b, context_b, opened, pixels, 0xffcdef00u);
   int shared = read_pixels(a, context_a, source, pixels);
   if (!local || !shared)
      fprintf(stderr, "First write mismatch: B->B=%d B->A=%d\n", local, shared);
   ID3D11Texture2D_Release(opened);
   ID3D11Texture2D_Release(source);
   return local && shared;
}

static int
report(int passed, const char *name)
{
   fprintf(stderr, "%s  %s\n", passed ? "PASS" : "FAIL", name);
   return passed;
}

int
main(void)
{
   ID3D11Device *a, *b;
   ID3D11DeviceContext *context_a, *context_b;
   create_device(&a, &context_a);
   create_device(&b, &context_b);
   if (a == b) {
      fputs("Expected two independent devices\n", stderr);
      return EXIT_FAILURE;
   }

   int passed = report(consumer_writes_first(a, context_a, b, context_b),
                       "B writes before A's first use");
   ID3D11Texture2D *source, *opened;
   CHECK(ID3D11Device_CreateTexture2D(a, &shared_desc, NULL, &source));
   uint32_t pixels[SIDE * SIDE];
   if (!write_pixels(a, context_a, source, pixels, 0xffabcdefu)) {
      fputs("Initial write on A failed\n", stderr);
      return EXIT_FAILURE;
   }
   HANDLE handle;
   IDXGIResource *dxgi = export_texture(source, &handle);
   CHECK(ID3D11Device_OpenSharedResource(b, handle, &IID_ID3D11Texture2D,
                                         (void **)&opened));
   int direct = check_import(opened, b);
   int imported = read_pixels(b, context_b, opened, pixels);
   int local = write_pixels(b, context_b, opened, pixels, 0xff123400u);
   int shared = read_pixels(a, context_a, source, pixels);
   if (!imported || !local || !shared)
      fprintf(stderr, "Readback mismatch: A->B=%d B->B=%d B->A=%d\n",
              imported, local, shared);
   passed &= report(direct && imported && local && shared,
                    "D3D11 import on B and pixels A to B to A");

   /* Only the producer's DXGI interface survives the device release. */
   ID3D11Texture2D_Release(opened);
   ID3D11Texture2D_Release(source);
   ID3D11DeviceContext_Release(context_a);
   ID3D11Device_Release(a);
   HANDLE again;
   CHECK(IDXGIResource_GetSharedHandle(dxgi, &again));
   CHECK(ID3D11Device_OpenSharedResource(b, again, &IID_ID3D11Texture2D,
                                         (void **)&opened));
   ID3D11Texture2D_Release(opened);
   passed &= report(again == handle,
                    "Reopen after releasing the source texture, context and device");

   /* Import through DXGI and keep only the queried texture on B. */
   IDXGIResource *imported_dxgi;
   CHECK(ID3D11Device_OpenSharedResource(b, again, &IID_IDXGIResource,
                                         (void **)&imported_dxgi));
   IDXGIResource_Release(dxgi);
   CHECK(IDXGIResource_QueryInterface(imported_dxgi, &IID_ID3D11Texture2D,
                                       (void **)&opened));
   IDXGIResource_Release(imported_dxgi);
   int via_dxgi = check_import(opened, b);
   int retained = read_pixels(b, context_b, opened, pixels);
   passed &= report(via_dxgi && retained,
                    "DXGI import on B, texture description, device and pixels");
   ID3D11Texture2D_Release(opened);
   ID3D11DeviceContext_Release(context_b);
   ID3D11Device_Release(b);
   if (!passed)
      return EXIT_FAILURE;
   puts("DONE  all shared texture checks passed");
   return EXIT_SUCCESS;
}
