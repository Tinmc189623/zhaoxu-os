/*
 * Zhaoxu OS - minimal Wayland core server (M2).
 *
 * Speaks the Wayland wire format over the M0 AF_UNIX transport and passes
 * wl_shm pool descriptors with SCM_RIGHTS.  Supported interfaces:
 * wl_display, wl_registry, wl_callback, wl_compositor, wl_surface,
 * wl_shm, wl_shm_pool and wl_buffer.  The committed buffer is validated and
 * logged; KMS composition is the next milestone.
 */
#include <types.h>
#include <userlib.h>

#define SOCK_PATH "/run/wayland-0"
#define MAX_OBJECTS 64
#define MAX_MESSAGE 4096

enum object_type {
    OBJ_DISPLAY = 1,
    OBJ_REGISTRY,
    OBJ_CALLBACK,
    OBJ_COMPOSITOR,
    OBJ_SURFACE,
    OBJ_SHM,
    OBJ_POOL,
    OBJ_BUFFER,
    OBJ_XDG_WM_BASE,
    OBJ_XDG_SURFACE,
    OBJ_XDG_TOPLEVEL,
    OBJ_SEAT,
    OBJ_POINTER,
    OBJ_KEYBOARD,
    OBJ_REGION,
    OBJ_OUTPUT
};

struct object {
    int used;
    u32 id;
    int type;
    int fd;
    u32 size;
    u32 offset;
    u32 width;
    u32 height;
    u32 stride;
    u32 format;
    u32 pool_id;
    u32 buffer_id;
    u64 map_address;
    u64 map_size;
};

static struct object g_objects[MAX_OBJECTS];
static int g_listen = -1;
static int g_client = -1;
static int g_pending_fd = -1;

struct display_mode {
    u32 magic;
    u32 width;
    u32 height;
    u32 stride;
    u32 bytes;
};

struct display_commit {
    u32 magic;
    u32 index;
};

#define DISPLAY_MODE_MAGIC 0x5A444D44u
#define DISPLAY_COMMIT_MAGIC 0x5A434D54u

static int g_display_fd = -1;
static u32 g_out_width;
static u32 g_out_height;
static u32 g_out_stride;
static u32 *g_out[2];
static u32 g_out_active;

static u32 g_surface_id;
static u32 g_toplevel_id;
static u32 g_pointer_id;
static u32 g_keyboard_id;
/* The client's frame callback from wl_surface.frame(), and the buffer it
 * attached most recently (released after the next composite). */
static u32 g_frame_callback;
static u32 g_attached_buffer;
static u32 g_configure_serial;
static const u32 *g_client_pixels;
static u32 g_client_width;
static u32 g_client_height;
static u32 g_client_stride;
static int g_window_x = 120;
static int g_window_y = 90;
static int g_dragging;
static int g_drag_dx;
static int g_drag_dy;
static int g_content_pressed;
static int g_pointer_inside;
static int g_last_buttons;
static int g_last_mouse_x = -1;
static int g_last_mouse_y = -1;

static u32 str_len(const char *text);
static int str_equal(const char *a, const char *b);
static void copy_bytes(void *destination, const void *source, u32 length);
static void zero_bytes(void *destination, u32 length);

static int connect_display(void)
{
    for (int attempt = 0; attempt < 100; attempt++) {
        int fd = (int)sys_socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd < 0)
            return -1;
        struct sockaddr_un address;
        zero_bytes(&address, sizeof(address));
        address.sun_family = AF_UNIX;
        u32 length = str_len("/run/display") + 1;
        copy_bytes(address.sun_path, "/run/display", length);
        if (sys_connect(fd, &address, 2 + length) == 0)
            return fd;
        sys_close(fd);
        sys_sleep(10);
    }
    return -1;
}

static int display_setup(void)
{
    g_display_fd = connect_display();
    if (g_display_fd < 0)
        return -1;

    struct display_mode mode;
    struct iovec iov;
    iov.iov_base = &mode;
    iov.iov_len = sizeof(mode);
    u8 control[CMSG_SPACE(2 * sizeof(int))];
    zero_bytes(control, sizeof(control));
    struct msghdr message;
    zero_bytes(&message, sizeof(message));
    message.msg_iov = &iov;
    message.msg_iovlen = 1;
    message.msg_control = control;
    message.msg_controllen = sizeof(control);
    long length = sys_recvmsg(g_display_fd, &message, 0);
    if (length != (long)sizeof(mode) || mode.magic != DISPLAY_MODE_MAGIC ||
        message.msg_controllen < CMSG_LEN(2 * sizeof(int)))
        return -1;
    struct cmsghdr *cmsg = (struct cmsghdr *)control;
    if (cmsg->cmsg_level != SOL_SOCKET || cmsg->cmsg_type != SCM_RIGHTS)
        return -1;
    int *fds = (int *)CMSG_DATA(cmsg);
    for (u32 i = 0; i < 2; i++) {
        struct zos_mmap_args args;
        args.address = 0;
        args.length = mode.bytes;
        args.protection = 3;
        args.flags = 1;
        args.fd = fds[i];
        args.offset = 0;
        long mapped = sys_mmap(&args);
        if (mapped < 0)
            return -1;
        g_out[i] = (u32 *)(uintptr_t)mapped;
    }
    g_out_width = mode.width;
    g_out_height = mode.height;
    g_out_stride = mode.stride;
    u_puts("[wayland] display mode ");
    u_putn((long)g_out_width);
    u_puts("x");
    u_putn((long)g_out_height);
    u_puts("\n");
    return 0;
}

static void composite(void)
{
    if (g_display_fd < 0 || !g_out[0] || !g_out[1])
        return;
    u32 index = g_out_active ^ 1u;
    u32 *target = g_out[index];
    u32 out_stride = g_out_stride / 4u;
    for (u32 y = 0; y < g_out_height; y++)
        for (u32 x = 0; x < g_out_width; x++)
            target[(u64)y * out_stride + x] = 0xFF16283Au;

    u32 width = g_client_width;
    u32 height = g_client_height;
    u32 title = 24;
    if (g_client_pixels && width && height) {
        u32 source_stride = g_client_stride ? g_client_stride / 4u : width;
        for (u32 y = 0; y < title && (u32)g_window_y + y < g_out_height; y++)
            for (u32 x = 0; x < width &&
                            (u32)g_window_x + x < g_out_width; x++)
                target[(u64)(g_window_y + y) * out_stride +
                       g_window_x + x] = 0xFF334E68u;
        /* Close button: a small red disc in the title bar. */
        for (int dy = -6; dy <= 6; dy++) {
            for (int dx = -6; dx <= 6; dx++) {
                if (dx * dx + dy * dy > 36)
                    continue;
                int px = g_window_x + 14 + dx;
                int py = g_window_y + 12 + dy;
                if (px >= 0 && py >= 0 && px < (int)g_out_width &&
                    py < (int)g_out_height)
                    target[(u64)py * out_stride + px] = 0xFFE9685Cu;
            }
        }
        for (u32 y = 0; y < height; y++) {
            int py = g_window_y + (int)title + (int)y;
            if (py < 0 || py >= (int)g_out_height)
                continue;
            for (u32 x = 0; x < width; x++) {
                int px = g_window_x + (int)x;
                if (px < 0 || px >= (int)g_out_width)
                    continue;
                target[(u64)py * out_stride + px] =
                    g_client_pixels[(u64)y * source_stride + x];
            }
        }
    }

    struct display_commit commit;
    commit.magic = DISPLAY_COMMIT_MAGIC;
    commit.index = index;
    if (sys_write(g_display_fd, &commit, sizeof(commit)) ==
        (long)sizeof(commit))
        g_out_active = index;
}

static u32 str_len(const char *text)
{
    u32 length = 0;
    while (text[length])
        length++;
    return length;
}

static int str_equal(const char *a, const char *b)
{
    while (*a && *b && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static void copy_bytes(void *destination, const void *source, u32 length)
{
    u8 *dst = destination;
    const u8 *src = source;
    for (u32 i = 0; i < length; i++)
        dst[i] = src[i];
}

static void zero_bytes(void *destination, u32 length)
{
    u8 *dst = destination;
    for (u32 i = 0; i < length; i++)
        dst[i] = 0;
}

static struct object *object_find(u32 id)
{
    for (int i = 0; i < MAX_OBJECTS; i++)
        if (g_objects[i].used && g_objects[i].id == id)
            return &g_objects[i];
    return 0;
}

static struct object *object_new(u32 id, int type)
{
    for (int i = 0; i < MAX_OBJECTS; i++) {
        struct object *object = &g_objects[i];
        if (object->used)
            continue;
        zero_bytes(object, sizeof(*object));
        object->used = 1;
        object->id = id;
        object->type = type;
        object->fd = -1;
        return object;
    }
    return 0;
}

static u32 put_header(u8 *buffer, u32 id, u16 opcode)
{
    *(u32 *)buffer = id;
    *(u16 *)(buffer + 4) = opcode;
    *(u16 *)(buffer + 6) = 0;
    return 8;
}

static u32 put_u32(u8 *buffer, u32 at, u32 value)
{
    *(u32 *)(buffer + at) = value;
    return at + 4;
}

static u32 put_string(u8 *buffer, u32 at, const char *text)
{
    u32 length = str_len(text) + 1;
    u32 padded = (length + 3u) & ~3u;
    put_u32(buffer, at, length);
    at += 4;
    copy_bytes(buffer + at, text, length);
    for (u32 i = length; i < padded; i++)
        buffer[at + i] = 0;
    return at + padded;
}

static void finish_message(u8 *buffer, u32 size)
{
    *(u16 *)(buffer + 6) = (u16)size;
}

static int send_all(const void *data, u32 size)
{
    if (g_client < 0)
        return -1;
    return sys_write(g_client, data, size) == (long)size ? 0 : -1;
}

static void send_global(u32 registry, u32 name, const char *interface,
                        u32 version)
{
    u8 message[128];
    u32 at = put_header(message, registry, 0);
    at = put_u32(message, at, name);
    at = put_string(message, at, interface);
    at = put_u32(message, at, version);
    finish_message(message, at);
    send_all(message, at);
}

static void send_done(u32 callback, u32 data)
{
    u8 message[16];
    u32 at = put_header(message, callback, 0);
    at = put_u32(message, at, data);
    finish_message(message, at);
    send_all(message, at);
}

/* wl_shm.format: the server offers ARGB8888 (0) and XRGB8888 (1). */
static void send_shm_format(u32 shm, u32 format)
{
    u8 message[16];
    u32 at = put_header(message, shm, 0);
    at = put_u32(message, at, format);
    finish_message(message, at);
    send_all(message, at);
}

/* wl_buffer.release: the compositor is done with the client pixels. */
static void send_buffer_release(u32 buffer)
{
    u8 message[8];
    finish_message(message, put_header(message, buffer, 0));
    send_all(message, 8);
}

/* wl_callback.done: arm the client's frame callback for this commit. */
static void send_frame_done(u32 callback, u32 time_ms)
{
    send_done(callback, time_ms);
    g_frame_callback = 0;
}

static u32 g_serial = 1;

static void send_xdg_configure(u32 toplevel, u32 surface)
{
    u8 message[32];
    u32 at = put_header(message, toplevel, 0);
    at = put_u32(message, at, 320);
    at = put_u32(message, at, 240);
    at = put_u32(message, at, 0); /* empty states array */
    finish_message(message, at);
    send_all(message, at);

    g_configure_serial = g_serial++;
    at = put_header(message, surface, 0);
    at = put_u32(message, at, g_configure_serial);
    finish_message(message, at);
    send_all(message, at);
}

/* wl_keyboard.modifiers after enter so clients see a zeroed modifier state. */
static void send_keyboard_modifiers(u32 keyboard)
{
    u8 message[32];
    u32 at = put_header(message, keyboard, 4);
    at = put_u32(message, at, g_serial++);
    at = put_u32(message, at, 0);
    at = put_u32(message, at, 0);
    at = put_u32(message, at, 0);
    at = put_u32(message, at, 0);
    finish_message(message, at);
    send_all(message, at);
}

/* wl_output v1: geometry (opcode 0) and the current mode (opcode 1). */
static void send_output_description(u32 output)
{
    u8 message[128];
    u32 at = put_header(message, output, 0);
    at = put_u32(message, at, 0);        /* x */
    at = put_u32(message, at, 0);        /* y */
    at = put_u32(message, at, 300);      /* physical width, mm */
    at = put_u32(message, at, 200);      /* physical height, mm */
    at = put_u32(message, at, 0);        /* subpixel: unknown */
    at = put_string(message, at, "Zhaoxu");
    at = put_string(message, at, "Virtual");
    at = put_u32(message, at, 0);        /* transform: normal */
    finish_message(message, at);
    send_all(message, at);

    u32 width = g_out_width ? g_out_width : 1024;
    u32 height = g_out_height ? g_out_height : 768;
    at = put_header(message, output, 1);
    at = put_u32(message, at, 0x2);      /* current | preferred */
    at = put_u32(message, at, width);
    at = put_u32(message, at, height);
    at = put_u32(message, at, 60000);    /* refresh, mHz */
    finish_message(message, at);
    send_all(message, at);
}

static void send_seat_caps(u32 seat)
{
    u8 message[16];
    u32 at = put_header(message, seat, 0);
    at = put_u32(message, at, 3); /* pointer | keyboard */
    finish_message(message, at);
    send_all(message, at);
}

static void pointer_enter(int x, int y)
{
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    u8 message[32];
    u32 at = put_header(message, g_pointer_id, 0);
    at = put_u32(message, at, g_serial++);
    at = put_u32(message, at, g_surface_id);
    at = put_u32(message, at, (u32)x << 8);
    at = put_u32(message, at, (u32)y << 8);
    finish_message(message, at);
    send_all(message, at);
    g_pointer_inside = 1;
}

static void pointer_motion(int x, int y)
{
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    u8 message[24];
    u32 at = put_header(message, g_pointer_id, 2);
    at = put_u32(message, at, (u32)sys_uptime());
    at = put_u32(message, at, (u32)x << 8);
    at = put_u32(message, at, (u32)y << 8);
    finish_message(message, at);
    send_all(message, at);
}

static void pointer_leave(void)
{
    u8 message[16];
    u32 at = put_header(message, g_pointer_id, 1);
    at = put_u32(message, at, g_serial++);
    finish_message(message, at);
    send_all(message, at);
    g_pointer_inside = 0;
}

static void pointer_button(u32 state)
{
    u8 message[32];
    u32 at = put_header(message, g_pointer_id, 3);
    at = put_u32(message, at, g_serial++);
    at = put_u32(message, at, (u32)sys_uptime());
    at = put_u32(message, at, 0x110);
    at = put_u32(message, at, state);
    finish_message(message, at);
    send_all(message, at);
}

static int send_message_fd(u8 *buffer, u32 size, int fd)
{
    struct iovec iov;
    iov.iov_base = buffer;
    iov.iov_len = size;
    u8 control[CMSG_SPACE(sizeof(int))];
    zero_bytes(control, sizeof(control));
    struct msghdr message;
    zero_bytes(&message, sizeof(message));
    message.msg_iov = &iov;
    message.msg_iovlen = 1;
    message.msg_control = control;
    message.msg_controllen = sizeof(control);
    struct cmsghdr *cmsg = (struct cmsghdr *)control;
    cmsg->cmsg_len = CMSG_LEN(sizeof(int));
    cmsg->cmsg_level = SOL_SOCKET;
    cmsg->cmsg_type = SCM_RIGHTS;
    *(int *)CMSG_DATA(cmsg) = fd;
    return sys_sendmsg(g_client, &message, 0) == (long)size ? 0 : -1;
}

static void send_keyboard_keymap(u32 keyboard)
{
    static const char keymap[] =
        "xkb_keymap {\n"
        " xkb_keycodes { include \"evdev+aliases(qwerty)\" };\n"
        " xkb_types { include \"complete\" };\n"
        " xkb_compat { include \"complete\" };\n"
        " xkb_symbols { include \"pc+us+inet(evdev)\" };\n"
        "};\n";
    u32 length = str_len(keymap) + 1;
    int fd = (int)sys_memfd_create("wl-keymap", 0);
    if (fd < 0 || sys_ftruncate(fd, length) != 0)
        return;
    struct zos_mmap_args args;
    args.address = 0;
    args.length = length;
    args.protection = 3;
    args.flags = 1;
    args.fd = fd;
    args.offset = 0;
    long mapped = sys_mmap(&args);
    if (mapped < 0)
        return;
    copy_bytes((void *)(uintptr_t)mapped, keymap, length);

    u8 message[24];
    u32 at = put_header(message, keyboard, 0);
    at = put_u32(message, at, 1); /* WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 */
    at = put_u32(message, at, length);
    finish_message(message, at);
    send_message_fd(message, at, fd);
}

static void send_keyboard_enter(u32 keyboard)
{
    u8 message[24];
    u32 at = put_header(message, keyboard, 1);
    at = put_u32(message, at, g_serial++);
    at = put_u32(message, at, g_surface_id);
    at = put_u32(message, at, 0); /* empty pressed-keys array */
    finish_message(message, at);
    send_all(message, at);
}

static void send_keyboard_key(u32 key, u32 state)
{
    u8 message[32];
    u32 at = put_header(message, g_keyboard_id, 3);
    at = put_u32(message, at, g_serial++);
    at = put_u32(message, at, (u32)sys_uptime());
    at = put_u32(message, at, key);
    at = put_u32(message, at, state);
    finish_message(message, at);
    send_all(message, at);
}

static void handle_keyboard(void)
{
    if (!g_keyboard_id || g_client < 0)
        return;
    int key = (int)sys_key();
    if (key < 0)
        return;
    send_keyboard_key((u32)key, 1);
    send_keyboard_key((u32)key, 0);
}

static void toplevel_close(void)
{
    u8 message[8];
    put_header(message, g_toplevel_id, 1);
    finish_message(message, 8);
    send_all(message, 8);
}

static u32 get_u32(const u8 *message, u32 at)
{
    return *(const u32 *)(message + at);
}

static int get_string(const u8 *message, u32 size, u32 at, char *out,
                      u32 capacity)
{
    if (at + 4 > size)
        return -1;
    u32 length = get_u32(message, at);
    at += 4;
    if (!length || length > capacity || at + length > size)
        return -1;
    copy_bytes(out, message + at, length);
    out[length - 1] = 0;
    return 0;
}

static void handle_mouse(void)
{
    if (g_pointer_id == 0 || g_client < 0)
        return;
    unsigned long state[3];
    if (sys_mouse(state) != 0)
        return;
    int x = (int)state[0];
    int y = (int)state[1];
    int buttons = (int)state[2];
    if (x == g_last_mouse_x && y == g_last_mouse_y &&
        buttons == g_last_buttons)
        return;

    int width = (int)g_client_width;
    int height = (int)g_client_height;
    int inside = width && height && x >= g_window_x &&
                 x < g_window_x + width && y >= g_window_y &&
                 y < g_window_y + 24 + height;
    int content_x = x - g_window_x;
    int content_y = y - g_window_y - 24;

    if (inside) {
        if (!g_pointer_inside)
            pointer_enter(content_x, content_y);
        else if (x != g_last_mouse_x || y != g_last_mouse_y)
            pointer_motion(content_x, content_y);
    } else if (g_pointer_inside) {
        pointer_leave();
    }

    int pressed = (buttons & 1) && !(g_last_buttons & 1);
    int released = !(buttons & 1) && (g_last_buttons & 1);
    if (pressed) {
        int dx = x - (g_window_x + 14);
        int dy = y - (g_window_y + 12);
        if (dx * dx + dy * dy <= 36) {
            toplevel_close();
        } else if (y < g_window_y + 24 && inside) {
            g_dragging = 1;
            g_drag_dx = x - g_window_x;
            g_drag_dy = y - g_window_y;
        } else if (inside) {
            pointer_button(1);
            g_content_pressed = 1;
        }
    }
    if (released) {
        if (g_content_pressed) {
            pointer_button(0);
            g_content_pressed = 0;
        }
        g_dragging = 0;
    }

    if (g_dragging && (buttons & 1)) {
        int nx = x - g_drag_dx;
        int ny = y - g_drag_dy;
        if (nx < 0)
            nx = 0;
        if (ny < 0)
            ny = 0;
        if (nx + width > (int)g_out_width)
            nx = (int)g_out_width - width;
        if (ny + 24 + height > (int)g_out_height)
            ny = (int)g_out_height - 24 - height;
        if (ny < 0)
            ny = 0;
        if (nx != g_window_x || ny != g_window_y) {
            g_window_x = nx;
            g_window_y = ny;
            composite();
        }
    }
    g_last_buttons = buttons;
    g_last_mouse_x = x;
    g_last_mouse_y = y;
}

static int dispatch(u32 id, u16 opcode, const u8 *message, u32 size)
{
    struct object *object = object_find(id);
    if (!object)
        return -1;

    switch (object->type) {
    case OBJ_DISPLAY:
        if (opcode == 0 && size >= 12) {
            struct object *callback =
                object_new(get_u32(message, 8), OBJ_CALLBACK);
            if (callback)
                send_done(callback->id, 0);
        } else if (opcode == 1 && size >= 12) {
            u32 registry_id = get_u32(message, 8);
            if (object_new(registry_id, OBJ_REGISTRY)) {
                send_global(registry_id, 1, "wl_compositor", 1);
                send_global(registry_id, 2, "wl_shm", 1);
                send_global(registry_id, 3, "xdg_wm_base", 1);
                send_global(registry_id, 4, "wl_seat", 1);
                send_global(registry_id, 5, "wl_output", 1);
            }
        }
        break;
    case OBJ_REGISTRY:
        if (opcode == 0 && size >= 20) {
            u32 new_id = 0;
            char interface[64];
            u32 at = 8;
            at += 4;
            if (get_string(message, size, at, interface, sizeof(interface)))
                break;
            at += 4 + ((str_len(interface) + 1 + 3u) & ~3u);
            at += 4;
            if (at + 4 > size)
                break;
            new_id = get_u32(message, at);
            if (str_equal(interface, "wl_compositor"))
                object_new(new_id, OBJ_COMPOSITOR);
            else if (str_equal(interface, "wl_shm")) {
                object_new(new_id, OBJ_SHM);
                send_shm_format(new_id, 0);   /* ARGB8888 */
                send_shm_format(new_id, 1);   /* XRGB8888 */
            } else if (str_equal(interface, "xdg_wm_base"))
                object_new(new_id, OBJ_XDG_WM_BASE);
            else if (str_equal(interface, "wl_seat")) {
                object_new(new_id, OBJ_SEAT);
                send_seat_caps(new_id);
            } else if (str_equal(interface, "wl_output")) {
                object_new(new_id, OBJ_OUTPUT);
                send_output_description(new_id);
            }
        }
        break;
    case OBJ_COMPOSITOR:
        if (opcode == 0 && size >= 12)
            object_new(get_u32(message, 8), OBJ_SURFACE);
        else if (opcode == 1 && size >= 12)
            object_new(get_u32(message, 8), OBJ_REGION);
        break;
    case OBJ_REGION:
        /* wl_region.add/subtract are advisory: the compositor clips a single
         * toplevel to the output, so the region is accepted and ignored. */
        break;
    case OBJ_SHM:
        if (opcode == 0 && size >= 16) {
            u32 pool_id = get_u32(message, 8);
            u32 pool_size = get_u32(message, 12);
            struct object *pool = object_new(pool_id, OBJ_POOL);
            if (pool) {
                pool->fd = g_pending_fd;
                pool->size = pool_size;
                g_pending_fd = -1;
            }
        }
        break;
    case OBJ_POOL:
        if (opcode == 0 && size >= 32) {
            u32 buffer_id = get_u32(message, 8);
            struct object *buffer = object_new(buffer_id, OBJ_BUFFER);
            if (buffer) {
                buffer->pool_id = object->id;
                buffer->offset = get_u32(message, 12);
                buffer->width = get_u32(message, 16);
                buffer->height = get_u32(message, 20);
                buffer->stride = get_u32(message, 24);
                buffer->format = get_u32(message, 28);
            }
        } else if (opcode == 1 && size >= 12) {
            /* wl_shm_pool.resize: drop the mapping so commit remaps. */
            u32 new_size = get_u32(message, 8);
            if (object->map_address) {
                sys_munmap((void *)(uintptr_t)object->map_address, object->map_size);
                object->map_address = 0;
                object->map_size = 0;
            }
            object->size = new_size;
        } else if (opcode == 2) {
            if (object->map_address)
                sys_munmap((void *)(uintptr_t)object->map_address, object->map_size);
            if (object->fd >= 0)
                sys_close(object->fd);
            object->used = 0;
        }
        break;
    case OBJ_BUFFER:
        if (opcode == 0)
            object->used = 0;
        break;
    case OBJ_XDG_WM_BASE:
        if (opcode == 2 && size >= 16) {
            u32 new_id = get_u32(message, 8);
            u32 surface = get_u32(message, 12);
            struct object *xdg = object_new(new_id, OBJ_XDG_SURFACE);
            if (xdg)
                xdg->buffer_id = surface;
        } else if (opcode == 3) {
            /* xdg_wm_base.pong: the client is alive. */
            u_puts("[wayland] xdg pong\n");
        }
        break;
    case OBJ_XDG_SURFACE:
        if (opcode == 1 && size >= 12) {
            u32 new_id = get_u32(message, 8);
            if (object_new(new_id, OBJ_XDG_TOPLEVEL)) {
                g_toplevel_id = new_id;
                g_surface_id = object->buffer_id;
                send_xdg_configure(new_id, object->id);
            }
        } else if (opcode == 3) {
            /* set_window_geometry: accepted, the toplevel is output-clipped. */
        } else if (opcode == 4 && size >= 12) {
            u32 serial = get_u32(message, 8);
            if (serial != g_configure_serial)
                u_puts("[wayland] stale ack_configure\n");
            else
                u_puts("[wayland] xdg ack_configure\n");
        }
        break;
    case OBJ_XDG_TOPLEVEL:
        if (opcode == 2 && size >= 12) {
            char title[128];
            if (get_string(message, size, 8, title, sizeof(title)) == 0) {
                u_puts("[wayland] title ");
                u_puts(title);
                u_puts("\n");
            }
        } else if (opcode == 3 && size >= 12) {
            char app_id[128];
            if (get_string(message, size, 8, app_id, sizeof(app_id)) == 0) {
                u_puts("[wayland] app_id ");
                u_puts(app_id);
                u_puts("\n");
            }
        }
        break;
    case OBJ_SEAT:
        if (opcode == 0 && size >= 12) {
            u32 new_id = get_u32(message, 8);
            if (object_new(new_id, OBJ_POINTER)) {
                g_pointer_id = new_id;
                if (g_surface_id) {
                    pointer_enter(160, 120);
                    pointer_motion(160, 120);
                    pointer_button(1);
                    pointer_button(0);
                }
            }
        } else if (opcode == 1 && size >= 12) {
            u32 new_id = get_u32(message, 8);
            if (object_new(new_id, OBJ_KEYBOARD)) {
                g_keyboard_id = new_id;
                send_keyboard_keymap(new_id);
                if (g_surface_id) {
                    send_keyboard_enter(new_id);
                    send_keyboard_modifiers(new_id);
                }
            }
        } else if (opcode == 3) {
            /* wl_seat.release */
            object->used = 0;
        }
        break;
    case OBJ_POINTER:
        /* set_cursor (opcode 0) carries a serial, surface and hotspot; the
         * compositor keeps its own cursor.  release (opcode 1) drops the
         * object so a later get_pointer can recreate it. */
        if (opcode == 1) {
            g_pointer_id = 0;
            object->used = 0;
        }
        break;
    case OBJ_KEYBOARD:
        if (opcode == 0) {
            g_keyboard_id = 0;
            object->used = 0;
        }
        break;
    case OBJ_SURFACE:
        if (opcode == 1 && size >= 20) {
            object->buffer_id = get_u32(message, 8);
            g_attached_buffer = object->buffer_id;
        } else if (opcode == 3 && size >= 12) {
            /* wl_surface.frame: fire this callback at the next commit. */
            struct object *callback =
                object_new(get_u32(message, 8), OBJ_CALLBACK);
            if (callback)
                g_frame_callback = callback->id;
        } else if (opcode == 6) {
            struct object *buffer = object_find(object->buffer_id);
            if (!buffer)
                break;
            struct object *pool = object_find(buffer->pool_id);
            if (!pool || pool->fd < 0 || pool->size == 0)
                break;
            if (!pool->map_address || pool->map_size < pool->size) {
                if (pool->map_address)
                    sys_munmap((void *)(uintptr_t)pool->map_address, pool->map_size);
                struct zos_mmap_args args;
                args.address = 0;
                args.length = pool->size;
                args.protection = 1;
                args.flags = 1;
                args.fd = pool->fd;
                args.offset = 0;
                long mapped = sys_mmap(&args);
                if (mapped < 0)
                    break;
                pool->map_address = (u64)mapped;
                pool->map_size = pool->size;
            }
            const u32 *pixels = (const u32 *)(uintptr_t)pool->map_address;
            u32 pixel = pixels[buffer->offset / 4];
            u_puts("[wayland] commit ");
            u_putn((long)buffer->width);
            u_puts("x");
            u_putn((long)buffer->height);
            u_puts(" stride=");
            u_putn((long)buffer->stride);
            u_puts(" first=0x");
            u_puthex(pixel);
            u_puts("\n");
            g_client_pixels = pixels;
            g_client_width = buffer->width;
            g_client_height = buffer->height;
            g_client_stride = buffer->stride;
            composite();
            if (g_attached_buffer) {
                send_buffer_release(g_attached_buffer);
                g_attached_buffer = 0;
            }
            if (g_frame_callback)
                send_frame_done(g_frame_callback, (u32)sys_uptime());
        }
        break;
    default:
        break;
    }
    return 0;
}

static void serve_client(void)
{
    u8 buffer[MAX_MESSAGE];
    u32 have = 0;
    for (;;) {
        struct pollfd pfd;
        pfd.fd = g_client;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int ready = sys_poll(&pfd, 1, 10);
        handle_mouse();
        handle_keyboard();
        if (ready <= 0)
            continue;
        struct iovec iov;
        struct msghdr message;
        u8 control[256];
        iov.iov_base = buffer + have;
        iov.iov_len = sizeof(buffer) - have;
        zero_bytes(&message, sizeof(message));
        message.msg_iov = &iov;
        message.msg_iovlen = 1;
        message.msg_control = control;
        message.msg_controllen = sizeof(control);
        long length = sys_recvmsg(g_client, &message, 0);
        if (length <= 0)
            return;
        if (message.msg_controllen >= sizeof(struct cmsghdr)) {
            struct cmsghdr *cmsg = (struct cmsghdr *)control;
            if (cmsg->cmsg_level == SOL_SOCKET &&
                cmsg->cmsg_type == SCM_RIGHTS)
                g_pending_fd = *(int *)CMSG_DATA(cmsg);
        }
        have += (u32)length;

        u32 at = 0;
        while (have - at >= 8) {
            u32 id = get_u32(buffer + at, 0);
            u16 opcode = *(u16 *)(buffer + at + 4);
            u16 size = *(u16 *)(buffer + at + 6);
            if (size < 8 || size > have - at)
                break;
            dispatch(id, opcode, buffer + at, size);
            at += size;
        }
        if (at) {
            for (u32 i = at; i < have; i++)
                buffer[i - at] = buffer[i];
            have -= at;
        }
    }
}

int user_main(long *stack)
{
    (void)stack;

    for (int i = 0; i < MAX_OBJECTS; i++)
        g_objects[i].used = 0;

    g_listen = (int)sys_socket(AF_UNIX, SOCK_STREAM, 0);
    if (g_listen < 0) {
        u_puts("[wayland] socket failed\n");
        return 1;
    }
    struct sockaddr_un address;
    zero_bytes(&address, sizeof(address));
    address.sun_family = AF_UNIX;
    u32 length = str_len(SOCK_PATH) + 1;
    copy_bytes(address.sun_path, SOCK_PATH, length);
    if (sys_bind(g_listen, &address, 2 + length) != 0 ||
        sys_listen(g_listen, 4) != 0) {
        u_puts("[wayland] bind/listen failed\n");
        return 1;
    }
    if (display_setup() != 0) {
        u_puts("[wayland] /bin/display unavailable; commit-only mode\n");
        g_display_fd = -1;
    }
    u_puts("[wayland] listening on /run/wayland-0\n");

    object_new(1, OBJ_DISPLAY);
    for (;;) {
        int client = (int)sys_accept(g_listen, 0, 0);
        if (client < 0) {
            sys_sleep(10);
            continue;
        }
        g_client = client;
        g_pending_fd = -1;
        u_puts("[wayland] client connected\n");
        serve_client();
        if (g_pending_fd >= 0)
            sys_close(g_pending_fd);
        sys_close(client);
        g_client = -1;
        u_puts("[wayland] client disconnected\n");
    }
}
