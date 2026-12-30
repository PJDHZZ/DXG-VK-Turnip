// Copyright © 2022 Igalia S.L. (private data layouts)
// SPDX-License-Identifier: MIT
// Minimal Adreno-over-/dev/dxg test. Private data layouts come from Mesa
// src/freedreno/decode/replay.c (MIT). Usage: submit_limit go <IBs> <extra bytes> [declared max] [ctx word 3]
#include <linux/types.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <assert.h>
#include <time.h>
#include <sys/ioctl.h>
#define __KERNEL__
#include "d3dkmthk.h"
#undef __KERNEL__
static int fd;
static int io(unsigned long r, void *a) {
   int x;
   do
      x = ioctl(fd, r, a);
   while (x == -1 && (errno == EINTR || errno == EAGAIN));
   return x;
}
#define DO(r, a)                                                                         \
   ({                                                                                    \
      int x_ = io(r, a);                                                                 \
      printf("%-28s ret=%d%s%s\n", #r, x_, x_ < 0 ? " " : "",                            \
            x_ < 0 ? strerror(errno) : "");                                              \
      if (x_ < 0)                                                                        \
         exit(1);                                                                        \
      x_;                                                                                \
   })
struct ap {
   __u32 ssz;
   char p0[4];
   __u32 unk0;
   char p1[4];
   __u64 size;
   __u32 align;
   char p2[20];
   __u64 asize;
   __u32 unk1;
   char p4[8];
   __u32 unk2;
   char p5[76];
   __u32 unk3;
   char p6[8];
   __u32 unk4;
   char p7[44];
   __u32 unk5;
   char p8[16];
   __u32 s2;
   __u32 unk6;
   __u32 s3, s4;
   __u32 unk7;
   char p9[56];
};
static_assert(sizeof(struct ap) == 304, "");
static_assert(offsetof(struct ap, unk5) == 208, "");
static unsigned par(unsigned v) {
   v ^= v >> 16;
   v ^= v >> 8;
   v ^= v >> 4;
   return (~0x6996 >> (v & 15)) & 1;
}
static uint32_t pkt7(unsigned op, unsigned n) {
   return 0x70000000 | n | par(n) << 15 | op << 16 | par(op) << 23;
}
static void w32(uint8_t *b, int o, uint32_t v) {
   memcpy(b + o, &v, 4);
}
static void w64(uint8_t *b, int o, uint64_t v) {
   memcpy(b + o, &v, 8);
}
static double now(void) {
   struct timespec t;
   clock_gettime(CLOCK_MONOTONIC, &t);
   return t.tv_sec * 1e6 + t.tv_nsec / 1e3;
}
int main(int c, char **v) {
   bool go = c > 1 && !strcmp(v[1], "go");
   setvbuf(stdout, 0, _IONBF, 0);
   fd = open("/dev/dxg", O_RDWR | O_CLOEXEC);
   if (fd < 0) {
      perror("open");
      return 1;
   }
   struct d3dkmt_adapterinfo ad[16] = {0};
   struct d3dkmt_enumadapters3 en = {.adapter_count = 16, .adapters = ad};
   DO(LX_DXENUMADAPTERS3, &en);
   struct d3dkmthandle A = {0};
   for (unsigned i = 0; i < en.adapter_count; i++) {
      __u32 id[7] = {0}, ty = 0;
      struct d3dkmt_queryadapterinfo q = {.adapter = ad[i].adapter_handle,
            .type = 31,
            .private_data = id,
            .private_data_size = sizeof id};
      int r = io(LX_DXQUERYADAPTERINFO, &q);
      struct d3dkmt_queryadapterinfo t = {.adapter = ad[i].adapter_handle,
            .type = 15,
            .private_data = &ty,
            .private_data_size = 4};
      io(LX_DXQUERYADAPTERINFO, &t);
      printf("adapter %u: r=%d vendor=%08x device=%08x rev=%x type=%x\n", i, r, id[1],
            id[2], id[5], ty);
      if (!r && (id[1] == 0x4d4f4351 || id[1] == 0x5143) && !A.v)
         A = ad[i].adapter_handle;
   }
   if (!A.v) {
      puts("no Qualcomm adapter");
      return 1;
   }
   struct d3dkmt_createdevice cd = {.adapter = A};
   DO(LX_DXCREATEDEVICE, &cd);
   uint8_t cp[64] = {0};
   w32(cp, 4, 1);
   w32(cp, 8, 2);
   uint32_t c7 = c > 4 ? strtoul(v[4], 0, 0) : 0xc1c,
            c3 = c > 5 ? strtoul(v[5], 0, 0) : 0x2000;
   w32(cp, 12, c3);
   w32(cp, 28, c7);
   struct d3dkmt_createcontextvirtual cc = {.device = cd.device,
         .engine_affinity = 1,
         .priv_drv_data = cp,
         .priv_drv_data_size = 64,
         .client_hint = 16};
   DO(LX_DXCREATECONTEXTVIRTUAL, &cc);
   struct d3dkmt_createpagingqueue pq = {
         .device = cd.device, .priority = _D3DDDI_PAGINGQUEUE_PRIORITY_NORMAL};
   DO(LX_DXCREATEPAGINGQUEUE, &pq);
   const uint32_t S = 1 << 20;
   struct ap p = {.ssz = 304,
         .unk0 = 1,
         .size = S,
         .align = 4096,
         .unk1 = 1,
         .unk2 = 61,
         .unk3 = 1,
         .unk4 = 1,
         .unk5 = 3,
         .s2 = S,
         .unk6 = 1,
         .s3 = S,
         .s4 = S,
         .unk7 = 1};
   struct d3dddi_allocationinfo2 ai = {
         .priv_drv_data = &p, .priv_drv_data_size = sizeof p};
   struct d3dkmt_createallocation ca = {
         .device = cd.device, .alloc_count = 1, .allocation_info = &ai};
   DO(LX_DXCREATEALLOCATION, &ca);
   printf("allocated_size=%llu\n", (unsigned long long)p.asize);
   if (p.asize < S)
      return 1;
   struct d3dddi_mapgpuvirtualaddress mv = {.paging_queue = pq.paging_queue,
         .maximum_address = ~0ull,
         .allocation = ai.allocation,
         .size_in_pages = S / 4096,
         .protection = {.write = 1, .execute = 1}};
   DO(LX_DXMAPGPUVIRTUALADDRESS, &mv);
   __u32 pr = 0;
   struct d3dddi_makeresident mr = {.paging_queue = pq.paging_queue,
         .alloc_count = 1,
         .allocation_list = &ai.allocation,
         .priority_list = &pr};
   DO(LX_DXMAKERESIDENT, &mr);
   uint64_t want = mv.paging_fence_value > mr.paging_fence_value ? mv.paging_fence_value
                                                                 : mr.paging_fence_value;
   volatile uint64_t *pf = pq.fence_cpu_virtual_address;
   for (int i = 0; i < 2000 && *pf < want; i++)
      usleep(1000);
   printf(
         "paging fence %llu / %llu\n", (unsigned long long)*pf, (unsigned long long)want);
   if (*pf < want)
      return 1;
   struct d3dkmt_lock2 lk = {.device = cd.device, .allocation = ai.allocation};
   DO(LX_DXLOCK2, &lk);
   volatile uint32_t *m = lk.data;
   uint64_t va = mv.virtual_address;
   m[0] = 0x12345678;
   printf("gpu va=%#llx cpu readback=%#x\n", (unsigned long long)va, m[0]);
   if (!go) {
      puts("ALLOC OK (nothing submitted)");
      return 0;
   }
   /* iblimit: n IBs in one submit, "tail" extra private bytes after the IB list */
   int n = atoi(v[2]), tail = atoi(v[3]);
   int SZ = 0x8c + 24 * n + tail;
   uint8_t *b = calloc(1, SZ);
   w32(b, 0, 0xccaabbee);
   w32(b, 8, SZ - tail);
   w32(b, 16, 1);
   w32(b, 0x34, 0xfadcab02);
   w32(b, 0x38, SZ - tail - 0x34);
   w32(b, 0x3c, 0xcccc0001);
   w32(b, 0x40, SZ - tail - 0x3c);
   w32(b, 0x64, n);
   for (int k = 0; k < n; k++) {
      m[1024 + 4 * k] = pkt7(0x3d, 3);
      m[1025 + 4 * k] = (uint32_t)va + 4 * k;
      m[1026 + 4 * k] = va >> 32;
      m[1027 + 4 * k] = k + 1;
      m[k] = 0;
      w32(b, 0x8c + 24 * k + 4, 4);
      w64(b, 0x8c + 24 * k + 8, va + 4096 + 16 * k);
   }
   __sync_synchronize();
   struct d3dkmt_submitcommand sc = {.command_buffer = va + 4096,
         .command_length = 16,
         .broadcast_context_count = 1,
         .priv_drv_data = b,
         .priv_drv_data_size = SZ};
   sc.broadcast_context[0] = cc.context;
   int r = io(LX_DXSUBMITCOMMAND, &sc), e = errno;
   double t = now();
   int bad = n;
   while (now() - t < 1.5e6) {
      bad = 0;
      for (int k = 0; k < n; k++)
         bad += m[k] != k + 1;
      if (!bad || r < 0)
         break;
      usleep(50);
   }
   struct d3dkmt_getdevicestate ds = {.device = cd.device, .state_type = 1};
   io(LX_DXGETDEVICESTATE, &ds);
   fprintf(stderr,
         "ctx7=%#x ctx3=%#x n=%d tail=%d priv=%d ioctl=%d%s%s missing=%d exec=%d %s\n",
         c7, c3, n, tail, SZ, r, r < 0 ? " " : "", r < 0 ? strerror(e) : "", bad,
         ds.execution_state, bad ? "FAIL" : "PASS");
   return !!bad;
}
