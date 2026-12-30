// SPDX-License-Identifier: MIT
// Checks that every private data buffer our driver sent (see layout_capture.c) is
// byte for byte what Mesa's own replay.c builds for the same sizes and command
// buffers. replay.c runs here unmodified, except that its fixed allocation size
// is made a variable; its ioctls go to mock_ioctl. No GPU is used.
#include "freedreno_pm4.h" // before replay.c defines __KERNEL__
#define FD_REPLAY_WSL 1
#define main static replay_main
#define ioctl mock_ioctl
#define open mock_open
#include REPLAY_C
#undef main

static uint8_t ref[1 << 16];
static uint32_t ref_size;
static int want;
static struct device *dev;
static void *mem;

static void keep(int type, const void *data, uint32_t size) {
   if (type == want) {
      assert(size <= sizeof(ref));
      memcpy(ref, data, size);
      ref_size = size;
   }
}

int mock_open(const char *path, int flags, ...) { return 0; }

int mock_ioctl(int fd, unsigned long req, ...) {
   va_list ap;
   va_start(ap, req);
   void *arg = va_arg(ap, void *);
   va_end(ap);
   if (req == LX_DXENUMADAPTERS3) {
      ((struct d3dkmt_enumadapters3 *)arg)->adapter_count = 1;
   } else if (req == LX_DXCREATECONTEXTVIRTUAL) {
      struct d3dkmt_createcontextvirtual *a = arg;
      keep(0, a->priv_drv_data, a->priv_drv_data_size);
   } else if (req == LX_DXCREATEALLOCATION) {
      struct d3dkmt_createallocation *a = arg;
      struct alloc_priv_info *p = a->allocation_info[0].priv_drv_data;
      keep(1, p, a->allocation_info[0].priv_drv_data_size);
      p->allocated_size = p->size;
   } else if (req == LX_DXMAPGPUVIRTUALADDRESS) {
      ((struct d3dddi_mapgpuvirtualaddress *)arg)->virtual_address = 1ull << 32;
      return 259;
   } else if (req == LX_DXMAKERESIDENT) {
      return 259;
   } else if (req == LX_DXLOCK2) {
      ((struct d3dkmt_lock2 *)arg)->data = mem;
   } else if (req == LX_DXSUBMITCOMMAND) {
      struct d3dkmt_submitcommand *a = arg;
      keep(2, a->priv_drv_data, a->priv_drv_data_size);
      *dev->fence = 1;
   }
   return 0;
}

static struct device *create(uint32_t size) {
   FAKE_ADDRESS_SPACE_SIZE = size;
   mem = mmap(NULL, size, PROT_READ | PROT_WRITE,
              MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
   assert(mem != MAP_FAILED);
   return device_create(0);
}

int main(int argc, char **argv) {
   FILE *f = fopen(argv[1], "rb");
   uint32_t head[2], n[3] = {0}, bad = 0, most = 0;
   static uint8_t got[1 << 16];
   if (!f)
      return 2;
   freopen("/dev/null", "w", stdout);
   while (fread(head, 4, 2, f) == 2) {
      if (head[0] > 2 || head[1] > sizeof(got) || fread(got, 1, head[1], f) != head[1])
         return fprintf(stderr, "bad capture file\n"), 2;
      want = -1;
      ref_size = 0;
      if (head[0] < 2) {
         want = head[0];
         uint32_t size = head[0] ? ((struct alloc_priv_info *)got)->size : 1 << 20;
         if (size < 4096 || size % 4096)
            return fprintf(stderr, "unexpected allocation size\n"), 1;
         dev = create(size);
         munmap(mem, size);
      } else {
         struct submit_priv_data *p = (void *)got;
         uint32_t count = (head[1] - sizeof(*p)) / sizeof(p->data0.cmdbuf.ibs[0]);
         if (head[1] < sizeof(*p) || !count)
            return fprintf(stderr, "submit too short\n"), 1;
         dev = create(1 << 20);
         want = 2;
         for (uint32_t i = 0; i < count - 1; i++) {
            struct cmdstream *c = u_vector_add(&dev->cmdstreams);
            c->iova = p->data0.cmdbuf.ibs[i].iova;
            c->size = p->data0.cmdbuf.ibs[i].size_dwords * 4ull;
         }
         // replay.c returns early without command streams, so none is an error here
         if (count == 1) {
            struct cmdstream *c = u_vector_add(&dev->cmdstreams);
            c->iova = p->data0.cmdbuf.ibs[0].iova;
            c->size = p->data0.cmdbuf.ibs[0].size_dwords * 4ull;
         }
         dev->fence_ib_iova = p->data0.cmdbuf.ibs[count - 1].iova;
         device_submit_cmdstreams(dev);
         munmap(mem, 1 << 20);
         struct submit_priv_data *r = (void *)ref;
         if (count == 1) { // fence only: drop the extra entry again
            ref_size -= sizeof(r->data0.cmdbuf.ibs[0]);
            r->struct_size = ref_size;
            r->data0.data_size -= sizeof(r->data0.cmdbuf.ibs[0]);
            r->data0.cmdbuf.cmdbuf_size -= sizeof(r->data0.cmdbuf.ibs[0]);
            r->data0.cmdbuf.ib_count = 1;
         }
         // Our fence command buffer may have another length than theirs.
         r->data0.cmdbuf.ibs[count - 1].size_dwords = p->data0.cmdbuf.ibs[count - 1].size_dwords;
         most = MAX2(most, count);
      }
      n[head[0]]++;
      if (ref_size != head[1] || memcmp(ref, got, ref_size)) {
         uint32_t i = 0;
         while (i < ref_size && i < head[1] && ref[i] == got[i])
            i++;
         if (bad++ < 5)
            fprintf(stderr, "type %u differs at byte %#x (size %u, reference %u)\n", head[0], i,
                    head[1], ref_size);
      }
   }
   fprintf(stderr, "%u contexts, %u allocations, %u submits (up to %u IBs), %u differ\n", n[0],
           n[1], n[2], most, bad);
   return bad || !n[0] || !n[1] || !n[2];
}
