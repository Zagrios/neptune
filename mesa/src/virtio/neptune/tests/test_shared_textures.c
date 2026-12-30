/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Exercise the guest's shared texture overrides, wrapper cache and COM
 * lifetimes without a GPU. Run scripts/test-shared-textures.sh.
 */

#include "npt_common.h"

/* Use Mesa's native threads and process-local object id allocator. Enable
 * the Wine guest paths only for the device and resource overrides. No
 * D3D12 private data is used, but its storage needs a lock type. */
typedef mtx_t SRWLOCK;
#define __WINE__
#include "npt_com.h"
#include "neptune-protocol/npt_protocol_guest_id3d11device.h"

static HRESULT import_texture(struct npt_ring *ring, npt_object_id device,
                              HANDLE handle, const IID *iid, void **out);

#define npt_call_ID3D11Device_OpenSharedResource import_texture
#include "npt_overrides_d3d11_device.c"
#undef npt_call_ID3D11Device_OpenSharedResource
#include "npt_resource.c"
#undef __WINE__

/* Test contexts live on the test's side of the singleton interface. */
#define npt_device_release unused_singleton_release
#include "npt_device.c"
#undef npt_device_release
#include "npt_com.c"
#include "neptune-protocol/npt_protocol_client_id3d11device.c"
#include "neptune-protocol/npt_protocol_client_id3d11texture2d.c"
#include "neptune-protocol/npt_protocol_client_idxgiresource.c"

/* A shared texture must answer GetDevice locally. */
#define npt_call_ID3D11DeviceChild_GetDevice(...) abort()
#define npt_async_ID3D11DeviceChild_GetDevice(...) abort()
#include "neptune-protocol/npt_protocol_client_id3d11devicechild.c"
#undef npt_async_ID3D11DeviceChild_GetDevice
#undef npt_call_ID3D11DeviceChild_GetDevice

#define EXPECT(cond)                                                        \
   do {                                                                     \
      if (!(cond)) {                                                        \
         fprintf(stderr, "%s:%d: %s failed\n", __FILE__, __LINE__, #cond);  \
         exit(EXIT_FAILURE);                                                \
      }                                                                     \
   } while (0)

/* Track each guest id separately so a premature release of the private
 * export cannot be hidden by a balanced total reference count. */
enum { OPEN_COUNT = 1000 };
enum object_kind { MISSING, DEVICE, TEXTURE, DXGI, EXPORT };
static _Atomic enum object_kind host[2 * OPEN_COUNT + 128];
static _Atomic unsigned objects, releases;
static uint64_t consumer_id;
static bool fail_export, fail_import;

static void
register_object(uint64_t id, enum object_kind kind)
{
   EXPECT(id && id < ARRAY_SIZE(host));
   EXPECT(atomic_exchange(&host[id], kind) == MISSING);
   objects++;
}

HRESULT
npt_dispatch_com_query_interface(struct npt_ring *ring, uint64_t src,
                                 const GUID *iid, uint64_t guest)
{
   EXPECT(ring && src < ARRAY_SIZE(host));
   enum object_kind source = host[src];
   EXPECT(source == TEXTURE || source == DXGI);
   if (npt_com_iid_equal(iid, &NPT_IID_ID3D11Texture2D)) {
      if (fail_export)
         return NPT_E_FAIL;
      register_object(guest, source == TEXTURE ? EXPORT : TEXTURE);
   } else if (npt_com_iid_equal(iid, &NPT_IID_ID3D11Texture2D1)) {
      register_object(guest, TEXTURE);
   } else {
      EXPECT(npt_com_iid_equal(iid, &NPT_IID_IDXGIResource) ||
             npt_com_iid_equal(iid, &NPT_IID_IDXGIResource1));
      register_object(guest, DXGI);
   }
   return NPT_S_OK;
}

static HRESULT
import_texture(struct npt_ring *ring, npt_object_id device, HANDLE handle,
               const IID *iid, void **out)
{
   EXPECT(ring && device == consumer_id && host[device] == DEVICE);
   EXPECT(handle < ARRAY_SIZE(host) && host[handle] == EXPORT);
   EXPECT(npt_com_iid_equal(iid, &NPT_IID_ID3D11Texture2D));
   /* The real encoder assigns an id before the host accepts the import. */
   uint64_t id = npt_com_allocate_next_id();
   *out = (void *)(uintptr_t)id;
   if (fail_import)
      return NPT_E_FAIL;
   register_object(id, TEXTURE);
   return NPT_S_OK;
}

void
npt_ring_send_com_release(struct npt_device *dev, uint64_t id)
{
   EXPECT(id < ARRAY_SIZE(host));
   EXPECT(atomic_exchange(&host[id], MISSING) != MISSING);
   releases++;
}

void
npt_privdata_free(void *self)
{
   EXPECT(!((struct npt_com_base *)self)->base.privdata);
}

void
npt_ifacedata_free(void *self)
{
   EXPECT(!((struct npt_com_base *)self)->base.ifacedata);
}

void
npt_device_release(void)
{
   abort();
}

void
npt_ring_destroy(struct npt_ring *ring)
{
   abort();
}

void
npt_ring_get_layout(size_t n, size_t e, struct npt_ring_layout *layout)
{
   abort();
}

struct npt_ring *
npt_ring_create(struct npt_device *dev, const struct npt_ring_layout *layout,
                uint64_t id, bool tls)
{
   abort();
}

struct npt_ring *
npt_tls_get_ring(struct npt_device *dev)
{
   abort();
}

uint32_t
npt_dispatch_com_query_version(struct npt_ring *ring, uint64_t id,
                               const GUID *const *iids, uint32_t count)
{
   abort();
}

bool
npt_dispatch_resource_update(struct npt_ring *ring, uint64_t id, uint32_t sub,
                             uint32_t row, uint32_t depth, const D3D11_BOX *box,
                             const void *data, uint64_t size, uint64_t copy)
{
   abort();
}

/* Install the generated COM slots used here and the production overrides.
 * The other slots would pull in unrelated driver entry points. */
#define REGISTER_INTERFACE(iface, iid)                                      \
   do {                                                                     \
      npt_com_register_default_ctor(&NPT_IID_##iid,                         \
                                    npt_##iface##_client_create);           \
      NPT_REGISTER_OVERRIDE(iface, QueryInterface,                          \
                            npt_##iface##_default_QueryInterface);          \
      NPT_REGISTER_OVERRIDE(iface, AddRef, npt_##iface##_default_AddRef);   \
      NPT_REGISTER_OVERRIDE(iface, Release, npt_##iface##_default_Release); \
   } while (0)

static void
register_wrappers(void)
{
   mtx_init(&g_qi_memo_mutex, mtx_plain);
   REGISTER_INTERFACE(id3d11device, ID3D11Device);
   REGISTER_INTERFACE(id3d11texture2d, ID3D11Texture2D);
   REGISTER_INTERFACE(id3d11texture2d1, ID3D11Texture2D1);
   REGISTER_INTERFACE(idxgiresource, IDXGIResource);
   REGISTER_INTERFACE(idxgiresource1, IDXGIResource1);
   const GUID *const devices[] = { &NPT_IID_ID3D11Device, NULL };
   npt_com_register_family(devices, sizeof(struct npt_d3d11_device_aux),
                           npt_d3d11_device_aux_init);
   const GUID *const textures[] = {
      &NPT_IID_ID3D11Texture2D, &NPT_IID_ID3D11Texture2D1, NULL,
   };
   npt_com_register_family(textures, sizeof(struct npt_d3d11_texture_aux),
                           npt_d3d11_texture_aux_init);
   install_shared_texture_overrides();
}

#define VTBL(iface, obj)                       \
   ((const struct npt_##iface##_client_vtbl *) \
      ((struct npt_com_base *)(obj))->lpVtbl)

static struct npt_com_base *
new_device(struct npt_device *context)
{
   uint64_t id = npt_com_allocate_next_id();
   register_object(id, DEVICE);
   return npt_com_get_or_wrap(context, &NPT_IID_ID3D11Device, id, NULL);
}

/* Enter at the same point as a successful host CreateTexture2D reply. */
static void *
new_texture(void *device, uint32_t flags, void **dxgi)
{
   const struct npt_d3d11_texture_desc desc = {
      .width = 4, .height = 4, .depth = 1, .mip_levels = 1, .array_size = 1,
      .sample_count = 1, .format = DXGI_FORMAT_R8G8B8A8_UNORM,
      .misc_flags = flags,
   };
   void *texture = NULL;
   uint64_t id = npt_com_allocate_next_id();
   register_object(id, TEXTURE);
   finish_create_texture(device, &NPT_IID_ID3D11Texture2D,
                         (void *)(uintptr_t)id, NULL, &desc, &texture);
   EXPECT(texture);
   EXPECT(VTBL(id3d11texture2d, texture)->QueryInterface(
      texture, &NPT_IID_IDXGIResource, dxgi) == NPT_S_OK);
   return texture;
}

static HANDLE
get_handle(void *dxgi)
{
   HANDLE token = 0;
   EXPECT(VTBL(idxgiresource, dxgi)->GetSharedHandle(dxgi, &token) == NPT_S_OK);
   EXPECT(token && token <= INT32_MAX);
   return token;
}

static void
expect_owner(void *texture, void *expected)
{
   ID3D11Device *owner = NULL;
   VTBL(id3d11texture2d, texture)->GetDevice(texture, &owner);
   EXPECT(owner == expected);
   VTBL(id3d11device, owner)->Release(owner);
}

static void
expect_rejected(void *device, HANDLE token)
{
   void *out = device;
   EXPECT(VTBL(id3d11device, device)->OpenSharedResource(
      device, token, &NPT_IID_ID3D11Texture2D, &out) == NPT_E_INVALIDARG);
   EXPECT(!out);
}

static void
test_context_scope(void *producer, void *consumer, void *foreign)
{
   void *dxgi, *out = NULL;
   void *texture = new_texture(producer, D3D11_RESOURCE_MISC_SHARED, &dxgi);
   HANDLE token = get_handle(dxgi);
   EXPECT(get_handle(dxgi) == token);
   expect_rejected(foreign, token);
   expect_rejected(consumer, 0);
   expect_rejected(consumer, token | (UINT64_C(1) << 32));
   expect_rejected(consumer, (HANDLE)(uintptr_t)texture);
   expect_owner(texture, producer);

   /* Only the DXGI interface keeps the source alive during this import. */
   EXPECT(npt_com_vtbl_release(texture) == 0);
   EXPECT(get_handle(dxgi) == token);
   EXPECT(VTBL(id3d11device, consumer)->OpenSharedResource(
      consumer, token, &NPT_IID_ID3D11Texture2D, &out) == NPT_S_OK);
   EXPECT(out && out != texture);
   expect_owner(out, consumer);
   npt_com_vtbl_release(dxgi);

   /* After the source is gone, the import still owns the same token. */
   EXPECT(VTBL(id3d11texture2d, out)->QueryInterface(
      out, &NPT_IID_IDXGIResource1, &dxgi) == NPT_S_OK);
   HANDLE reexported = 0;
   EXPECT(VTBL(idxgiresource1, dxgi)->GetSharedHandle(
      dxgi, &reexported) == NPT_S_OK && reexported == token);
   void *identity = NULL;
   EXPECT(VTBL(idxgiresource1, dxgi)->QueryInterface(
      dxgi, &NPT_IID_IUnknown, &identity) == NPT_S_OK && identity == out);
   npt_com_vtbl_release(identity);
   npt_com_vtbl_release(dxgi);
   void *again = NULL;
   EXPECT(VTBL(id3d11device, consumer)->OpenSharedResource(
      consumer, token, &NPT_IID_IDXGIResource, &again) == NPT_S_OK);
   EXPECT(npt_com_vtbl_release(out) == 0);
   EXPECT(get_handle(again) == token);
   EXPECT(VTBL(idxgiresource, again)->QueryInterface(
      again, &NPT_IID_ID3D11Texture2D, &out) == NPT_S_OK);
   npt_com_vtbl_release(again);
   expect_owner(out, consumer);
   EXPECT(npt_com_vtbl_release(out) == 0);
   expect_rejected(consumer, token);
   puts("PASS  shared texture lifetime, device identity and context scope");
}

static void
test_dxgi_upgrade(void *producer, void *consumer)
{
   void *dxgi, *upgraded = NULL;
   void *texture = new_texture(producer, D3D11_RESOURCE_MISC_SHARED, &dxgi);
   HANDLE token = get_handle(dxgi);
   EXPECT(npt_com_vtbl_release(texture) == 0);
   EXPECT(VTBL(idxgiresource, dxgi)->QueryInterface(
      dxgi, &NPT_IID_IDXGIResource1, &upgraded) == NPT_S_OK);
   EXPECT(npt_com_vtbl_release(dxgi) == 0);

   HANDLE again = 0;
   EXPECT(VTBL(idxgiresource1, upgraded)->GetSharedHandle(
      upgraded, &again) == NPT_S_OK && again == token);
   void *texture1 = NULL;
   EXPECT(VTBL(idxgiresource1, upgraded)->QueryInterface(
      upgraded, &NPT_IID_ID3D11Texture2D1, &texture1) == NPT_S_OK);
   EXPECT(npt_com_vtbl_release(upgraded) == 0);
   expect_owner(texture1, producer);
   EXPECT(VTBL(id3d11texture2d1, texture1)->QueryInterface(
      texture1, &NPT_IID_IDXGIResource, &dxgi) == NPT_S_OK);
   EXPECT(npt_com_vtbl_release(texture1) == 0);
   EXPECT(get_handle(dxgi) == token);

   void *out = NULL;
   EXPECT(VTBL(id3d11device, consumer)->OpenSharedResource(
      consumer, again, &NPT_IID_ID3D11Texture2D, &out) == NPT_S_OK);
   expect_owner(out, consumer);
   npt_com_vtbl_release(out);
   EXPECT(npt_com_vtbl_release(dxgi) == 0);
   expect_rejected(consumer, token);
   puts("PASS  IDXGIResource1 and ID3D11Texture2D1 retain the allocation");
}

static void
test_device_lifetime(struct npt_device *context)
{
   void *producer = new_device(context);
   void *dxgi;
   void *texture = new_texture(producer, D3D11_RESOURCE_MISC_SHARED, &dxgi);
   uint64_t device_id = npt_com_self_id(producer);
   npt_com_vtbl_release(texture);
   npt_com_vtbl_release(producer);
   EXPECT(host[device_id] == DEVICE);
   void *back = NULL;
   EXPECT(VTBL(idxgiresource, dxgi)->QueryInterface(
      dxgi, &NPT_IID_ID3D11Texture2D, &back) == NPT_S_OK);
   EXPECT(back == texture);
   npt_com_vtbl_release(dxgi);
   expect_owner(back, producer);
   npt_com_vtbl_release(back);
   EXPECT(host[device_id] == MISSING);
   puts("PASS  DXGI retains the texture and its original device");
}

static void
test_failures(void *producer, void *consumer)
{
   void *dxgi, *out = consumer;
   void *texture = new_texture(producer, D3D11_RESOURCE_MISC_SHARED, &dxgi);
   HANDLE token = 1;
   fail_export = true;
   EXPECT(VTBL(idxgiresource, dxgi)->GetSharedHandle(
      dxgi, &token) == NPT_E_FAIL);
   EXPECT(!token);
   fail_export = false;
   token = get_handle(dxgi);

   fail_import = true;
   EXPECT(VTBL(id3d11device, consumer)->OpenSharedResource(
      consumer, token, &NPT_IID_ID3D11Texture2D, &out) == NPT_E_FAIL);
   EXPECT(!out);
   fail_import = false;
   EXPECT(VTBL(id3d11device, consumer)->OpenSharedResource(
      consumer, token, &NPT_IID_ID3D11Buffer, &out) == NPT_E_NOINTERFACE);
   EXPECT(!out);
   npt_com_vtbl_release(dxgi);
   npt_com_vtbl_release(texture);
   expect_rejected(consumer, token);
   puts("PASS  export retry and failed import cleanup");
}

static void
test_flags(void *producer)
{
   const uint32_t flags[] = {
      0, D3D11_RESOURCE_MISC_SHARED_NTHANDLE,
      D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX,
      D3D11_RESOURCE_MISC_SHARED | D3D11_RESOURCE_MISC_SHARED_NTHANDLE,
   };
   for (unsigned i = 0; i < ARRAY_SIZE(flags); i++) {
      void *dxgi;
      void *texture = new_texture(producer, flags[i], &dxgi);
      HANDLE token = 1;
      EXPECT(VTBL(idxgiresource, dxgi)->GetSharedHandle(
         dxgi, &token) == NPT_E_INVALIDARG);
      EXPECT(!token);
      npt_com_vtbl_release(dxgi);
      npt_com_vtbl_release(texture);
   }
   puts("PASS  only legacy shared textures export a token");
}

struct open_args {
   void *device;
   void *texture;
   HANDLE token;
};

static int
open_repeatedly(void *data)
{
   const struct open_args *args = data;
   for (unsigned i = 0; i < OPEN_COUNT; i++) {
      void *out;
      EXPECT(VTBL(id3d11device, args->device)->OpenSharedResource(
         args->device, args->token, &NPT_IID_ID3D11Resource, &out) == NPT_S_OK);
      EXPECT(out && out != args->texture);
      expect_owner(out, args->device);
      npt_com_vtbl_release(out);
   }
   return 0;
}

static void
test_private_hold(void *producer, void *consumer)
{
   void *dxgi;
   void *texture = new_texture(producer, D3D11_RESOURCE_MISC_SHARED, &dxgi);
   HANDLE token = get_handle(dxgi);
   npt_com_vtbl_release(dxgi);
   npt_com_hold(texture); /* A view keeps the resource alive. */
   EXPECT(npt_com_vtbl_release(texture) == 0);
   struct open_args args = {consumer, texture, token};
   thrd_t worker;
   EXPECT(thrd_create(&worker, open_repeatedly, &args) == thrd_success);
   open_repeatedly(&args);
   EXPECT(thrd_join(worker, NULL) == thrd_success);

   /* Removing the older entry must leave the new one accessible. */
   void *second = new_texture(producer, D3D11_RESOURCE_MISC_SHARED, &dxgi);
   HANDLE next = get_handle(dxgi);
   EXPECT(next != token);
   npt_com_vtbl_release(dxgi);
   npt_com_unhold(texture);
   expect_rejected(consumer, token);
   void *out;
   EXPECT(VTBL(id3d11device, consumer)->OpenSharedResource(
      consumer, next, &NPT_IID_ID3D11Resource, &out) == NPT_S_OK);
   EXPECT(out && out != second);
   EXPECT(npt_com_vtbl_release(second) == 0);
   EXPECT(npt_com_vtbl_release(out) == 0);
   expect_rejected(consumer, next);
   puts("PASS  concurrent opens, view lifetime and token removal");
}

int
main(void)
{
   register_wrappers();
   static struct npt_device local, remote;
   npt_wrapper_cache_init(&local.wrapper_cache);
   npt_wrapper_cache_init(&remote.wrapper_cache);
   struct npt_ring ring = { 0 };
   local.ring = &ring;
   remote.ring = &ring;
   struct npt_com_base *producer = new_device(&local);
   struct npt_com_base *consumer = new_device(&local);
   struct npt_com_base *foreign = new_device(&remote);
   EXPECT(producer && consumer && foreign && producer != consumer);
   consumer_id = npt_com_self_id(consumer);

   test_context_scope(producer, consumer, foreign);
   test_dxgi_upgrade(producer, consumer);
   test_device_lifetime(&local);
   test_failures(producer, consumer);
   test_flags(producer);
   test_private_hold(producer, consumer);
   EXPECT(!local.shared_textures && !remote.shared_textures);
   EXPECT(npt_com_vtbl_release(producer) == 0);
   EXPECT(npt_com_vtbl_release(consumer) == 0);
   EXPECT(npt_com_vtbl_release(foreign) == 0);
   EXPECT(!local.wrapper_cache.count && !remote.wrapper_cache.count);
   EXPECT(releases == objects);
   npt_wrapper_cache_fini(&local.wrapper_cache);
   npt_wrapper_cache_fini(&remote.wrapper_cache);
   mtx_destroy(&g_qi_memo_mutex);
   puts("PASS  balanced references and empty wrapper caches");
   return EXIT_SUCCESS;
}
