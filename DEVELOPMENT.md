# Development guide (for C beginners)

## How the code is organised

- `include/` holds the headers. Read `sys.h`, `gfx.h`, `wm.h`, `input.h`.
- A `.c` file contains functions; a `.h` file only declares them.
- `static` on a function or variable means "private to this file".
- The Makefile finds new `.c` files automatically in `applications/`,
  `desktop/`, `graphics/`, `input/`, `compositor/`, `window-manager/`,
  `kernel/arch/x86_64/` and `kernel/drivers/`. A new file in `kernel/lib/` or
  `kernel/memory/` must be added to the lists at the top of the `Makefile`.

## Rules that keep the kernel stable

1. **No standard library.** Use `kmalloc`, `ksnprintf`, `klog`, `memcpy`.
2. **Never call `kmalloc`, `kfree` or `klog` from an interrupt handler.** They
   are not interrupt-safe. IRQ handlers only read hardware and push events.
3. **Check every allocation.** `sys_alloc` returns NULL when memory runs out.
4. **Apps use only `sys.h`, `gfx.h`, `wm.h`, `theme.h`, `desktop.h`.** No
   `inb` or `outb` in apps; that keeps them testable on Linux.
5. **Do not leave a window's `state` pointer dangling.** `wm_close` frees it,
   so nothing may touch the state after calling it.
6. **When something changes on screen, mark it damaged**, using
   `wm_invalidate(window)` for a window or `damage_add(rect)`. If a part of the
   screen fails to update, a missing damage call is the usual cause.

## Adding an app (about 40 lines)

1. Create `applications/hello.c`:

```c
#include "desktop.h"
#include "theme.h"

static void hello_paint(struct window *w, struct surface *s, struct rect c)
{
    (void)w;
    gfx_text(s, c.x + 12, c.y + 12, "Hello!", theme()->text);
}

const struct app_info app_hello = {
    .name = "Hello",
    .w = 240, .h = 120, .min_w = 200, .min_h = 100,
    .ops = {.paint = hello_paint},
};
```

2. In `include/apps.h`: add `APP_HELLO` before `APP_COUNT` in the enum and
   `app_hello` to the `extern` list.
3. In `desktop/desktop.c`: add `[APP_HELLO] = &app_hello,` to `app_table`, and
   add a label (`"Hello"`) to the `labels` array in `paint_icons`.
4. In `applications/terminal.c`: add `"hello"` to the `names` array in
   `open_by_name`.
5. The start menu has room for **5 apps** and there are already 5, so the build
   stops at an `_Static_assert` in `desktop/desktop.c`. It explains what to
   change: enlarge `START_H`, move the Recent offsets, then raise the limit.
   The icon in `paint_icon_art` also falls back to a plain "i" until you add a
   case for your app.
6. `./test.sh`. The redraw test will open your app at random and compare
   screens, so it exercises the new code automatically.

## Debugging an OS

- Serial log: every `klog(...)` line also goes to the serial port.
- A kernel panic prints the CPU exception, address and fault address on
  serial and on screen.
- `./run.sh --debug` plus GDB (see `BUILD.md`) lets you stop at `kmain` and
  step. `nm build/kernel.elf | grep name` finds a function's address, and
  `addr2line -e build/kernel.elf ADDRESS` turns a panic address into a source
  line.
- Reproduce logic bugs in the host tests first. They run in seconds with
  AddressSanitizer, which catches memory errors that a kernel would hide.
