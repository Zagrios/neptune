/*
 * SPDX-License-Identifier: MIT
 *
 * ID3D11DeviceChild private data overrides.
 *
 * SetPrivateDataInterface takes a guest pointer, and the generated thunk
 * sends the host the id of a Neptune wrapper.  Apps attach their own or
 * d3dcompiler's objects, which have none: Halo 3 (MCC) attaches each vertex
 * shader's input signature ID3DBlob and creates input layouts from the blob
 * GetPrivateData returns, without checking it.  Interfaces stay in the
 * guest (npt_ifacedata_*); plain data still goes to the host.
 */
#include "npt_com.h"
#include "npt_overrides.h"
#include "npt_privdata.h"

#include "neptune-protocol/npt_protocol_client_id3d11asynchronous.h"
#include "neptune-protocol/npt_protocol_client_id3d11authenticatedchannel.h"
#include "neptune-protocol/npt_protocol_client_id3d11blendstate.h"
#include "neptune-protocol/npt_protocol_client_id3d11buffer.h"
#include "neptune-protocol/npt_protocol_client_id3d11classinstance.h"
#include "neptune-protocol/npt_protocol_client_id3d11classlinkage.h"
#include "neptune-protocol/npt_protocol_client_id3d11commandlist.h"
#include "neptune-protocol/npt_protocol_client_id3d11computeshader.h"
#include "neptune-protocol/npt_protocol_client_id3d11counter.h"
#include "neptune-protocol/npt_protocol_client_id3d11cryptosession.h"
#include "neptune-protocol/npt_protocol_client_id3d11depthstencilstate.h"
#include "neptune-protocol/npt_protocol_client_id3d11depthstencilview.h"
#include "neptune-protocol/npt_protocol_client_id3d11devicechild.h"
#include "neptune-protocol/npt_protocol_client_id3d11devicecontext.h"
#include "neptune-protocol/npt_protocol_client_id3d11domainshader.h"
#include "neptune-protocol/npt_protocol_client_id3d11fence.h"
#include "neptune-protocol/npt_protocol_client_id3d11geometryshader.h"
#include "neptune-protocol/npt_protocol_client_id3d11hullshader.h"
#include "neptune-protocol/npt_protocol_client_id3d11inputlayout.h"
#include "neptune-protocol/npt_protocol_client_id3d11pixelshader.h"
#include "neptune-protocol/npt_protocol_client_id3d11predicate.h"
#include "neptune-protocol/npt_protocol_client_id3d11query.h"
#include "neptune-protocol/npt_protocol_client_id3d11rasterizerstate.h"
#include "neptune-protocol/npt_protocol_client_id3d11rendertargetview.h"
#include "neptune-protocol/npt_protocol_client_id3d11resource.h"
#include "neptune-protocol/npt_protocol_client_id3d11samplerstate.h"
#include "neptune-protocol/npt_protocol_client_id3d11shaderresourceview.h"
#include "neptune-protocol/npt_protocol_client_id3d11texture1d.h"
#include "neptune-protocol/npt_protocol_client_id3d11texture2d.h"
#include "neptune-protocol/npt_protocol_client_id3d11texture3d.h"
#include "neptune-protocol/npt_protocol_client_id3d11unorderedaccessview.h"
#include "neptune-protocol/npt_protocol_client_id3d11vertexshader.h"
#include "neptune-protocol/npt_protocol_client_id3d11videocontext.h"
#include "neptune-protocol/npt_protocol_client_id3d11videodecoder.h"
#include "neptune-protocol/npt_protocol_client_id3d11videodecoderoutputview.h"
#include "neptune-protocol/npt_protocol_client_id3d11videoprocessor.h"
#include "neptune-protocol/npt_protocol_client_id3d11videoprocessorenumerator.h"
#include "neptune-protocol/npt_protocol_client_id3d11videoprocessorinputview.h"
#include "neptune-protocol/npt_protocol_client_id3d11videoprocessoroutputview.h"
#include "neptune-protocol/npt_protocol_client_id3d11view.h"
#include "neptune-protocol/npt_protocol_client_id3ddevicecontextstate.h"

static HRESULT NPT_STDMETHODCALLTYPE
child_GetPrivateData_override(void *self, const GUID *guid, UINT *pDataSize,
                              void *pData)
{
   HRESULT hr;
   if (npt_ifacedata_get(self, guid, pDataSize, pData, &hr))
      return hr;
   return npt_id3d11devicechild_default_GetPrivateData(self, guid, pDataSize,
                                                       pData);
}

static HRESULT NPT_STDMETHODCALLTYPE
child_SetPrivateData_override(void *self, const GUID *guid, UINT DataSize,
                              const void *pData)
{
   /* One entry per GUID: data replaces an interface. */
   if (guid)
      npt_ifacedata_set(self, guid, NULL);
   return npt_id3d11devicechild_default_SetPrivateData(self, guid, DataSize,
                                                       pData);
}

static HRESULT NPT_STDMETHODCALLTYPE
child_SetPrivateDataInterface_override(void *self, const GUID *guid,
                                       const IUnknown *pData)
{
   if (!guid)
      return NPT_E_INVALIDARG;
   if (!npt_ifacedata_set(self, guid, (IUnknown *)pData))
      return NPT_E_OUTOFMEMORY;
   /* And an interface replaces data the host may hold. */
   return npt_id3d11devicechild_default_SetPrivateData(self, guid, 0, NULL);
}

#define NPT_REGISTER_CHILD_PRIVDATA(iface)                                   \
   do {                                                                      \
      NPT_REGISTER_OVERRIDE(iface, GetPrivateData,                           \
                            child_GetPrivateData_override);                  \
      NPT_REGISTER_OVERRIDE(iface, SetPrivateData,                           \
                            child_SetPrivateData_override);                  \
      NPT_REGISTER_OVERRIDE(iface, SetPrivateDataInterface,                  \
                            child_SetPrivateDataInterface_override);         \
   } while (0)

void
npt_overrides_d3d11_privdata_init(void)
{
   NPT_REGISTER_CHILD_PRIVDATA(id3d11asynchronous);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11authenticatedchannel);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11blendstate);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11blendstate1);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11buffer);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11classinstance);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11classlinkage);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11commandlist);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11computeshader);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11counter);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11cryptosession);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11depthstencilstate);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11depthstencilview);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11devicechild);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11devicecontext);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11devicecontext1);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11devicecontext2);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11devicecontext3);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11devicecontext4);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11domainshader);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11fence);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11geometryshader);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11hullshader);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11inputlayout);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11pixelshader);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11predicate);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11query);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11query1);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11rasterizerstate);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11rasterizerstate1);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11rasterizerstate2);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11rendertargetview);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11rendertargetview1);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11resource);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11samplerstate);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11shaderresourceview);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11shaderresourceview1);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11texture1d);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11texture2d);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11texture2d1);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11texture3d);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11texture3d1);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11unorderedaccessview);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11unorderedaccessview1);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11vertexshader);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11videocontext);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11videocontext1);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11videocontext2);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11videocontext3);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11videodecoder);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11videodecoderoutputview);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11videoprocessor);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11videoprocessorenumerator);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11videoprocessorenumerator1);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11videoprocessorinputview);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11videoprocessoroutputview);
   NPT_REGISTER_CHILD_PRIVDATA(id3d11view);
   NPT_REGISTER_CHILD_PRIVDATA(id3ddevicecontextstate);
}
