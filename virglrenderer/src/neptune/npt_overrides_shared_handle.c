/*
 * Copyright 2026 Turing Software LLC
 * SPDX-License-Identifier: MIT
 *
 * Native shared handles never cross the wire. The one supported import
 * is a D3D11 texture id scoped to this renderer context. The backend
 * supplies its own descriptor and consumes it here, while the exporting
 * object is alive. All other shared-handle operations remain rejected.
 */

#include "npt_context.h"
#include "npt_overrides.h"

#include "neptune-protocol/npt_protocol_defs.h"
#include "neptune-protocol/npt_protocol_host_id3d11device.h"
#include "neptune-protocol/npt_protocol_host_id3d11fence.h"
#include "neptune-protocol/npt_protocol_host_idxgiresource.h"

/* -------------------------------------------------------------------- */
/* Outbound: Create*SharedHandle / GetSharedHandle                      */
/* -------------------------------------------------------------------- */

static HRESULT
reject_IDXGIResource_GetSharedHandle(
   UNUSED struct npt_dispatch_context *ctx,
   struct npt_command_IDXGIResource_GetSharedHandle *args,
   UNUSED PFN_IDXGIResource_GetSharedHandle original)
{
   if (args->pSharedHandle)
      *args->pSharedHandle = (HANDLE)0;
   args->ret = NPT_E_INVALIDARG;
   return args->ret;
}

static HRESULT
reject_IDXGIResource1_CreateSharedHandle(
   UNUSED struct npt_dispatch_context *ctx,
   struct npt_command_IDXGIResource1_CreateSharedHandle *args,
   UNUSED PFN_IDXGIResource1_CreateSharedHandle original)
{
   if (args->pHandle)
      *args->pHandle = (HANDLE)0;
   args->ret = NPT_E_INVALIDARG;
   return args->ret;
}

static HRESULT
reject_ID3D11Fence_CreateSharedHandle(
   UNUSED struct npt_dispatch_context *ctx,
   struct npt_command_ID3D11Fence_CreateSharedHandle *args,
   UNUSED PFN_ID3D11Fence_CreateSharedHandle original)
{
   if (args->pHandle)
      *args->pHandle = (HANDLE)0;
   args->ret = NPT_E_INVALIDARG;
   return args->ret;
}

/* -------------------------------------------------------------------- */
/* Inbound: OpenShared*                                                 */
/* -------------------------------------------------------------------- */

static HRESULT
open_shared_texture(
   struct npt_dispatch_context *ctx,
   struct npt_command_ID3D11Device_OpenSharedResource *args,
   PFN_ID3D11Device_OpenSharedResource original)
{
   if (!args->ppResource)
      return NPT_E_INVALIDARG;
   *args->ppResource = NULL;
   if (!original)
      return NPT_E_NOTIMPL;
   if (!args->ReturnedInterface ||
       memcmp(args->ReturnedInterface, &NPT_IID_ID3D11Texture2D, sizeof(IID)))
      return NPT_E_INVALIDARG;

   void *texture = npt_context_acquire_texture2d(
      npt_context_from_dispatch(ctx), (uintptr_t)args->hResource);
   if (!texture)
      return NPT_E_INVALIDARG;

   void *resource = NULL;
   HRESULT hr = npt_com_query_interface(texture, &NPT_IID_IDXGIResource,
                                         &resource);
   if (NPT_SUCCEEDED(hr) && resource) {
      HANDLE handle = 0;
      PFN_IDXGIResource_GetSharedHandle get_shared =
         NPT_COM_VTBL_FUNC(PFN_IDXGIResource_GetSharedHandle,
                           npt_com_vtable(resource),
                           NPT_VTBL_IDXGIResource_GetSharedHandle);
      hr = get_shared ? get_shared(resource, &handle) : NPT_E_NOTIMPL;
      if (NPT_SUCCEEDED(hr) && handle)
         hr = original(args->_self, handle, &NPT_IID_ID3D11Texture2D,
                       args->ppResource);
      npt_com_release(resource);
   }
   npt_com_release(texture);
   return NPT_SUCCEEDED(hr) && !*args->ppResource ? NPT_E_INVALIDARG : hr;
}

static HRESULT
reject_ID3D11Device1_OpenSharedResource1(
   UNUSED struct npt_dispatch_context *ctx,
   struct npt_command_ID3D11Device1_OpenSharedResource1 *args,
   UNUSED PFN_ID3D11Device1_OpenSharedResource1 original)
{
   if (args->ppResource)
      *args->ppResource = NULL;
   args->ret = NPT_E_INVALIDARG;
   return args->ret;
}

static HRESULT
reject_ID3D11Device1_OpenSharedResourceByName(
   UNUSED struct npt_dispatch_context *ctx,
   struct npt_command_ID3D11Device1_OpenSharedResourceByName *args,
   UNUSED PFN_ID3D11Device1_OpenSharedResourceByName original)
{
   if (args->ppResource)
      *args->ppResource = NULL;
   args->ret = NPT_E_INVALIDARG;
   return args->ret;
}

static HRESULT
reject_ID3D11Device5_OpenSharedFence(
   UNUSED struct npt_dispatch_context *ctx,
   struct npt_command_ID3D11Device5_OpenSharedFence *args,
   UNUSED PFN_ID3D11Device5_OpenSharedFence original)
{
   if (args->ppFence)
      *args->ppFence = NULL;
   args->ret = NPT_E_INVALIDARG;
   return args->ret;
}

/* -------------------------------------------------------------------- */
/* Override tables                                                      */
/* -------------------------------------------------------------------- */

struct npt_dispatch_idxgiresource_overrides npt_idxgiresource_overrides = {
   .GetSharedHandle = reject_IDXGIResource_GetSharedHandle,
};

struct npt_dispatch_idxgiresource1_overrides npt_idxgiresource1_overrides = {
   .CreateSharedHandle = reject_IDXGIResource1_CreateSharedHandle,
};

struct npt_dispatch_id3d11device_overrides npt_id3d11device_overrides = {
   .OpenSharedResource = open_shared_texture,
};

struct npt_dispatch_id3d11device1_overrides npt_id3d11device1_overrides = {
   .OpenSharedResource1 = reject_ID3D11Device1_OpenSharedResource1,
   .OpenSharedResourceByName = reject_ID3D11Device1_OpenSharedResourceByName,
};

struct npt_dispatch_id3d11device5_overrides npt_id3d11device5_overrides = {
   .OpenSharedFence = reject_ID3D11Device5_OpenSharedFence,
};

struct npt_dispatch_id3d11fence_overrides npt_id3d11fence_overrides = {
   .CreateSharedHandle = reject_ID3D11Fence_CreateSharedHandle,
};
