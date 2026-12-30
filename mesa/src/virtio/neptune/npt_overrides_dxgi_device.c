/*
 * SPDX-License-Identifier: MIT
 *
 * IDXGIDevice .. IDXGIDevice4 are one object with one vtable on Windows.
 * Unreal Engine 4 (Halo: The Master Chief Collection) asks for IDXGIDevice
 * and calls IDXGIDevice1::SetMaximumFrameLatency through that pointer, which
 * runs off the end of a vtable that stops at IDXGIDevice.  A version chain
 * gives every wrapper the vtable of the highest version its host object has.
 */

#include "npt_com.h"
#include "npt_overrides.h"

#include "neptune-protocol/npt_protocol_client_idxgidevice.h"

static const GUID *const dxgi_device_tiers[] = {
   &NPT_IID_IDXGIDevice,  &NPT_IID_IDXGIDevice1, &NPT_IID_IDXGIDevice2,
   &NPT_IID_IDXGIDevice3, &NPT_IID_IDXGIDevice4, NULL,
};

void
npt_overrides_dxgi_device_init(void)
{
   static const struct npt_com_chain dxgi_device_chain = {
      dxgi_device_tiers, 4
   };
   npt_com_register_chain(&dxgi_device_chain);
}
