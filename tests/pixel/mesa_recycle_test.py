#!/usr/bin/env python3
"""Run the patched Zink lifetime and synchronization code without a GPU."""
import os
from pathlib import Path
import subprocess
import tempfile

SOURCE = r"""
#include <assert.h>
#include <stddef.h>
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
struct zink_batch_state { struct zink_batch_state *next; void *ctx; int clears; };
struct zink_context {
   struct zink_batch_state *batch_states, *free_batch_states, *last_free_batch_state, *bs;
};
struct zink_screen {
   struct zink_batch_state *free_batch_states, *last_free_batch_state;
   int free_batch_states_lock;
};
static void simple_mtx_lock(int *lock) { assert(!*lock); *lock = 1; }
static void simple_mtx_unlock(int *lock) { assert(*lock); *lock = 0; }
static void zink_clear_batch_state(struct zink_context *ctx, struct zink_batch_state *bs) {
   (void)ctx;
   ++bs->clears;
   bs->next = NULL;
}
static void zink_batch_state_append(struct zink_batch_state **list,
                                    struct zink_batch_state **last,
                                    struct zink_batch_state *bs) {
   if (*last) (*last)->next = bs;
   else *list = bs;
   *last = bs;
   bs->next = NULL;
}
@FUNCTION@
int main(void) {
   for (int old = 0; old <= 2; ++old)
   for (int sent = 0; sent <= 4; ++sent)
   for (int free_count = 0; free_count <= 3; ++free_count)
   for (int current = -1; current <= sent + free_count; ++current) {
      struct zink_context ctx = {0};
      struct zink_screen screen = {0};
      struct zink_batch_state nodes[10] = {0}, *last = NULL;
      for (int i = 0; i < old; ++i)
         zink_batch_state_append(&screen.free_batch_states, &screen.last_free_batch_state, &nodes[i]);
      for (int i = 0; i < sent; ++i)
         zink_batch_state_append(&ctx.batch_states, &last, &nodes[old + i]);
      for (int i = 0; i < free_count; ++i)
         zink_batch_state_append(&ctx.free_batch_states, &ctx.last_free_batch_state, &nodes[old + sent + i]);
      if (current >= 0) ctx.bs = &nodes[old + current];
      int total = old + sent + free_count + (current == sent + free_count);
      for (int i = old; i < total; ++i) nodes[i].ctx = &ctx;
      zink_recycle_context_batches(&ctx, &screen);
      struct zink_batch_state *p = screen.free_batch_states;
      for (int i = 0; i < total; ++i) {
         assert(p == &nodes[i] && !p->ctx && p->clears == (i >= old));
         p = p->next;
      }
      assert(!p && !screen.free_batch_states_lock);
      assert(screen.last_free_batch_state == (total ? &nodes[total - 1] : NULL));
   }
   return 0;
}
"""


SYNC = r"""
#include <assert.h>
#include <stdbool.h>
#define MSH_OHOS
#define DETECT_OS_LINUX 1
struct mem { bool exportable_dmabuf; };
struct zink_resource { struct mem *obj; };
@SYNC@
/* Also verify the branch that can import implicit dma-buf fences. */
#define HAVE_LIBDRM 1
#define zink_needs_dmabuf_sync with_drm
@SYNC@
#undef zink_needs_dmabuf_sync
typedef int VkResult;
enum { VK_SUCCESS = 0, VK_ERROR_DEVICE_LOST = -4, KOPPER_OHOS = 7 };
struct zink_screen { bool device_lost; int *queue_lock; int queue; };
struct kopper_displaytarget { int type; bool swapchain; };
static int locked, waits, reports, result;
static void simple_mtx_lock(int *m) { assert(!*m); *m = 1; }
static void simple_mtx_unlock(int *m) { assert(*m); *m = 0; }
#define VKSCR(name) name
static VkResult QueueWaitIdle(int queue) {
   assert(locked && queue == 42);
   waits++;
   return result;
}
static void zink_screen_handle_vkresult(struct zink_screen *s, VkResult r) {
   assert(!locked && r == result);
   reports++;
   s->device_lost = (r == VK_ERROR_DEVICE_LOST);
}
@FINISH@
int main(void) {
   struct mem obj = {false};
   struct zink_resource resource = {&obj};
   assert(!zink_needs_dmabuf_sync(&resource) && !with_drm(&resource));
   obj.exportable_dmabuf = true;
   assert(!zink_needs_dmabuf_sync(&resource) && with_drm(&resource));
   struct zink_screen s = {false, &locked, 42};
   struct kopper_displaytarget target = {0, true};
   assert(kopper_finish_ohos_window(&s, &target) == VK_SUCCESS);
   target.type = KOPPER_OHOS;
   target.swapchain = false;
   assert(kopper_finish_ohos_window(&s, &target) == VK_SUCCESS);
   assert(!waits && !reports);
   target.swapchain = true;
   assert(kopper_finish_ohos_window(&s, &target) == VK_SUCCESS);
   assert(waits == 1 && reports == 1 && !locked);
   result = VK_ERROR_DEVICE_LOST;
   assert(kopper_finish_ohos_window(&s, &target) == result);
   assert(s.device_lost && !locked);
   assert(kopper_finish_ohos_window(&s, &target) == VK_SUCCESS);
   assert(waits == 2 && reports == 2 && !locked);
   return 0;
}
"""


def run(source):
    with tempfile.TemporaryDirectory() as d:
        exe = Path(d) / "recycle"
        subprocess.run([os.environ.get("CC", "clang"), "-std=c11", "-O0", "-Wall",
                        "-Wextra", "-Werror", "-Wno-unused-parameter", "-x", "c", "-", "-o", str(exe)],
                       input=source, text=True, check=True)
        subprocess.run([str(exe)], check=True, timeout=3)


def extract(patch, module, signature, use, count):
    hunk = patch.split(f"+++ b/src/gallium/drivers/zink/zink_{module}.c\n", 1)[1].split("\n--- a/", 1)[0]
    lines = "\n".join(line[1:] for line in hunk.splitlines() if line.startswith((" ", "+")))
    start = lines.index(signature)
    assert lines.count(use) == count, use
    return lines[start:lines.index("\n}", start) + 2]


if __name__ == "__main__":
    patch = Path("drivers/mesa/pixel.patch").read_text()
    recycle = extract(patch, "context", "static void\nzink_recycle_context_batches(",
                      "zink_recycle_context_batches(ctx, screen);", 1)
    sync = extract(patch, "batch", "static bool\nzink_needs_dmabuf_sync(",
                   "zink_needs_dmabuf_sync(res)", 3)
    finish = extract(patch, "kopper", "static VkResult\nkopper_finish_ohos_window(",
                     "kopper_finish_ohos_window(screen, cdt);", 2)
    run(SOURCE.replace("@FUNCTION@", recycle))
    run(SYNC.replace("@SYNC@", sync).replace("@FINISH@", finish))
    print("Zink batch recycling, dma-buf fences and window retirement passed")
