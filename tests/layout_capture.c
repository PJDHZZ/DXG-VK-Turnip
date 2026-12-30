// SPDX-License-Identifier: MIT
// LD_PRELOAD library. Appends the driver-private data that our own driver passes
// to /dev/dxg to the file $DXG_CAPTURE, for layout_compare.c.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <linux/types.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#define __KERNEL__
#include "d3dkmthk.h"
#undef __KERNEL__

static void save(uint32_t type, const void *data, uint32_t size) {
   static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
   static FILE *f;
   pthread_mutex_lock(&lock);
   if (!f && !(f = fopen(getenv("DXG_CAPTURE"), "ab")))
      abort();
   fwrite(&type, 4, 1, f);
   fwrite(&size, 4, 1, f);
   fwrite(data, size, 1, f);
   fflush(f);
   pthread_mutex_unlock(&lock);
}

int ioctl(int fd, unsigned long req, ...) {
   static int (*next)(int, unsigned long, ...);
   va_list ap;
   va_start(ap, req);
   void *arg = va_arg(ap, void *);
   va_end(ap);
   if (!next)
      next = dlsym(RTLD_NEXT, "ioctl");
   if (req == LX_DXCREATECONTEXTVIRTUAL) {
      struct d3dkmt_createcontextvirtual *a = arg;
      save(0, a->priv_drv_data, a->priv_drv_data_size);
   } else if (req == LX_DXCREATEALLOCATION) {
      struct d3dkmt_createallocation *a = arg;
      save(1, a->allocation_info[0].priv_drv_data, a->allocation_info[0].priv_drv_data_size);
   } else if (req == LX_DXSUBMITCOMMAND) {
      struct d3dkmt_submitcommand *a = arg;
      save(2, a->priv_drv_data, a->priv_drv_data_size);
   }
   return next(fd, req, arg);
}
