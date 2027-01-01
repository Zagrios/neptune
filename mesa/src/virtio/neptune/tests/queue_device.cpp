/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Run against the guest d3d12.dll with the D3D12 render server.
 * clang++ -std=c++17 queue_device.cpp -o queue_device.exe -ld3d12
 */
#include <windows.h>
#include <d3d12.h>
#include <cstdio>
#include <cstdlib>

static void check(HRESULT hr, const char *operation)
{
   if (FAILED(hr)) {
      std::fprintf(stderr, "%s failed (%#lx)\n", operation, (unsigned long)hr);
      std::exit(EXIT_FAILURE);
   }
}

int main()
{
   ID3D12Device *device = nullptr;
   check(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)),
         "D3D12CreateDevice");
   const LUID luid = device->GetAdapterLuid();
   D3D12_COMMAND_QUEUE_DESC desc = {};
   desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
   ID3D12CommandQueue *queue = nullptr;
   check(device->CreateCommandQueue(&desc, IID_PPV_ARGS(&queue)), "CreateCommandQueue");

   IUnknown *original = nullptr;
   check(device->QueryInterface(IID_PPV_ARGS(&original)), "device identity");
   ID3D12Device *returned = nullptr;
   check(queue->GetDevice(IID_PPV_ARGS(&returned)), "first GetDevice");
   IUnknown *identity = nullptr;
   check(returned->QueryInterface(IID_PPV_ARGS(&identity)), "returned identity");
   const bool same = original == identity;
   identity->Release();
   returned->Release();
   original->Release();
   device->Release();

   // The queue must keep the creator alive after the caller drops its references.
   returned = nullptr;
   check(queue->GetDevice(IID_PPV_ARGS(&returned)), "second GetDevice");
   queue->Release();
   const LUID again = returned->GetAdapterLuid();
   ID3D12Fence *fence = nullptr;
   check(returned->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)),
         "CreateFence");
   fence->Release();
   returned->Release();
   if (!same || luid.LowPart != again.LowPart || luid.HighPart != again.HighPart) {
      std::fprintf(stderr, "Queue device identity or adapter LUID changed\n");
      return EXIT_FAILURE;
   }
   return EXIT_SUCCESS;
}
