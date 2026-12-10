// The 2600 file hook: a raw image is written through the cart window while the machine is held, a too-large image is refused,
// and a zip of several images asks which one to load. Stored and deflated members both load.
#include "check.h"
#include "fakes.h"
#include "boot.h"
#include "cores.h"
#include "a2600_regs.h"
extern const CoreDesc a2600_desc;   // cores.h lists the shared app's cores; the Atari 2600 is its own app (cores/a2600/app/lib)
#include "ops_glue.h"
#include "desc_check.h"
#include "menuctl.h"
#include "keyboard.h"
#include "pad.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

static int run_file(CoreCtx *c, const char *path, char *msg, int n)
{
    const FileAction &a = a2600_desc.filetypes[0].actions[0];
    OpResult r;
    int rc = ops_run_bound(c, a.op, a.bind, a.nbind, path, &r);
    snprintf(msg, n, "%s", r.msg);
    return rc;
}

static std::vector<uint8_t> read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    std::vector<uint8_t> v;
    if (!f) return v;
    int ch;
    while ((ch = fgetc(f)) != EOF) v.push_back((uint8_t)ch);
    fclose(f);
    return v;
}

static const char *mounted(CoreCtx *c)
{
    const char *s = a2600_desc.mount_slots->spec(c, 0);
    return s ? s : "";
}

static bool cart_data(const FakeIo &io, const std::vector<uint8_t> &image)
{
    std::vector<uint8_t> got;
    bool addr0 = false;
    for (const auto &w : io.log) {
        if (w.reg == A2600_CART_ADDR && w.v == 0) addr0 = true;
        if (w.reg == A2600_CART_DATA) got.push_back(w.v);
    }
    return addr0 && got == image && io.regs[A2600_CART_SIZE] == (uint8_t)image.size()
        && io.regs[A2600_CART_SIZE + 1] == (uint8_t)(image.size() >> 8);
}

static bool cart_bytes(const FakeIo &io, const std::vector<uint8_t> &image)
{
    std::vector<uint8_t> got;
    bool addr0 = false;
    for (const auto &w : io.log) {
        if (w.reg == A2600_CART_ADDR && w.v == 0) addr0 = true;
        if (w.reg == A2600_CART_DATA) got.push_back(w.v);
    }
    return addr0 && got == image && io.regs[A2600_CART_SIZE] == (uint8_t)image.size()
        && io.regs[A2600_CART_SIZE + 1] == (uint8_t)(image.size() >> 8)
        && io.regs[A2600_CTRL] == 0;
}

int main()
{
    const char *why = desc_check(&a2600_desc);
    if (why) printf("desc_check: %s\n", why);
    CHECK(!why);
    CHECK(!memcmp(a2600_desc.id, "2600", 4));
    CHECK_EQ(a2600_desc.video.w, 160u);
    CHECK_EQ(a2600_desc.video.h, 342u);
    CHECK_EQ(a2600_desc.video.fb_base, A2600_FB_ADDR);
    CHECK_EQ(a2600_desc.video.scale, 3);
    CHECK_EQ(a2600_desc.video.x0, 560);
    CHECK_EQ(a2600_desc.video.aspect_x, 8);
    CHECK_EQ(a2600_desc.video.aspect_y, 5);
    CHECK_EQ(a2600_desc.freeze.mask, A2600_ST_HELD);
    CHECK(a2600_desc.needs_program && a2600_desc.nfiletypes == 3);

    FakeIo io; FakeFs fs; PxRec px;
    CoreCtx c; memset(&c, 0, sizeof(c));
    c.desc = &a2600_desc; c.io = &io; c.fs = &fs;
    Settings st(a2600_desc.settings, a2600_desc.nsettings, a2600_desc.store, &fs, "/sd/a2600.cfg", 0);
    st.load();
    c.settings = &st;
    Video vid(a2600_desc.video, &px, &io);
    c.video = &vid;
    char msg[300];

    struct U : BootUi { void message(const char *, const char *, bool) { } void clear() { } void tick() { } } ui;
    CHECK_EQ(boot_start(&c, &ui), BOOT_WAITING_PROGRAM);
    CHECK_EQ(io.reset_releases, 0);
    CHECK_EQ(io.regs[A2600_SW_TOGGLES], 0x07);
    CHECK_EQ(io.regs[A2600_PADDLE], 0x00);
    OpResult sw;
    CHECK_EQ(ops_call(&c, "a2600.console_reset", 0, 0, &sw), 0);
    CHECK_EQ(io.regs[A2600_SW_PULSE], 0x01);
    CHECK_EQ(ops_call(&c, "a2600.console_select", 0, 0, &sw), 0);
    CHECK_EQ(io.regs[A2600_SW_PULSE], 0x02);
    CHECK_EQ(io.regs[A2600_SW_TOGGLES], 0x07);
    CHECK_EQ(boot_cold_reset(&c, msg, sizeof(msg)), 1);
    CHECK(strstr(msg, "cartridge") != 0);

    std::vector<uint8_t> image;
    for (int i = 0; i < 4096; i++) image.push_back((uint8_t)(i * 3 + 1));
    fs.put("/usb0/game.a26", image);
    io.log.clear();
    CHECK_EQ(run_file(&c, "/usb0/game.a26", msg, sizeof(msg)), 0);
    if (msg[0]) printf("run: %s\n", msg);
    CHECK(c.program_loaded && c.started);
    CHECK(cart_bytes(io, image));
    CHECK_STR(ops_state(&c, "a2600.cartridge.image"), "game.a26");
    CHECK_STR(mounted(&c), "/usb0/game.a26");
    CHECK_STR(io.events.front().c_str(), "mode_reset");
    CHECK_STR(io.events.back().c_str(), "mode_unreset");

    std::vector<uint8_t> big(A2600_CART_MAX + 1, 0x11);
    fs.put("/usb0/big.bin", big);
    size_t ev = io.events.size();
    size_t writes = io.log.size();
    CHECK(run_file(&c, "/usb0/big.bin", msg, sizeof(msg)) != 0);
    CHECK(strstr(msg, "32 KiB") != 0);
    CHECK_EQ(io.events.size(), ev);
    CHECK_EQ(io.log.size(), writes);
    CHECK_STR(ops_state(&c, "a2600.cartridge.image"), "game.a26");

    CHECK_EQ(system("python3 - <<'PY'\n"
                    "import zipfile\n"
                    "z=zipfile.ZipFile('/tmp/a2600_one.zip','w',zipfile.ZIP_DEFLATED)\n"
                    "z.writestr('note.txt','hello')\n"
                    "z.writestr('carts/one.a26', bytes(range(256)))\n"
                    "z.close()\n"
                    "z=zipfile.ZipFile('/tmp/a2600_two.zip','w',zipfile.ZIP_STORED)\n"
                    "z.writestr('readme.txt','x')\n"
                    "z.writestr('a.a26', b'AAA')\n"
                    "z.writestr('dir/b.bin', b'BBB')\n"
                    "z.close()\n"
                    "z=zipfile.ZipFile('/tmp/a2600_none.zip','w')\n"
                    "z.writestr('readme.txt','x')\n"
                    "z.close()\n"
                    "PY"), 0);
    fs.put("/usb0/one.zip", read_file("/tmp/a2600_one.zip"));
    fs.put("/usb0/two.zip", read_file("/tmp/a2600_two.zip"));
    fs.put("/usb0/none.zip", read_file("/tmp/a2600_none.zip"));
    CHECK(!read_file("/tmp/a2600_one.zip").empty());

    io.log.clear();
    CHECK_EQ(run_file(&c, "/usb0/one.zip", msg, sizeof(msg)), 0);
    if (msg[0]) printf("zip: %s\n", msg);
    std::vector<uint8_t> ramp;
    for (int i = 0; i < 256; i++) ramp.push_back((uint8_t)i);
    CHECK(cart_bytes(io, ramp));
    CHECK_STR(ops_state(&c, "a2600.cartridge.image"), "carts/one.a26");
    CHECK_STR(mounted(&c), "/usb0/one.zip");

    CHECK(run_file(&c, "/usb0/none.zip", msg, sizeof(msg)) != 0);
    CHECK(strstr(msg, "no .a26") != 0);
    CHECK_STR(ops_state(&c, "a2600.cartridge.image"), "carts/one.a26");
    CHECK_STR(mounted(&c), "/usb0/one.zip");

    c.want_prompt.kind = 0;
    CHECK_EQ(run_file(&c, "/usb0/two.zip", msg, sizeof(msg)), 0);
    CHECK_EQ(c.want_prompt.kind, 3);
    CHECK_STR(c.want_prompt.op, "a2600.pick");
    CHECK_STR(mounted(&c), "/usb0/one.zip");
    const char *rows = ops_state(&c, "a2600.zip.members");
    CHECK(rows && strstr(rows, "a.a26") && strstr(rows, "dir/b.bin") && !strstr(rows, "readme"));
    OpIn bad[2] = { in_int("phase", 1), in_str("answer", "9") };
    OpResult r;
    CHECK(ops_call(&c, "a2600.pick", bad, 2, &r) != 0);
    CHECK_STR(mounted(&c), "/usb0/one.zip");
    CHECK_STR(ops_state(&c, "a2600.cartridge.image"), "carts/one.a26");
    OpIn in[2] = { in_int("phase", 1), in_str("answer", "1") };
    io.log.clear();
    CHECK_EQ(ops_call(&c, "a2600.pick", in, 2, &r), 0);
    CHECK(cart_bytes(io, std::vector<uint8_t>{'B', 'B', 'B'}));
    CHECK_STR(ops_state(&c, "a2600.cartridge.image"), "dir/b.bin");
    CHECK_STR(mounted(&c), "/usb0/two.zip|dir/b.bin");

    // Keys 1-5 are the switches with no modifier, once per press. W is up (bit 0) and
    // Space is fire (bit 4), the host joystick's order.
    OpResult pic;
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    io.key(56, true);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.regs[A2600_SW_TOGGLES], 0x06);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.regs[A2600_SW_TOGGLES], 0x06);
    io.key(56, false);
    io.key(59, true);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.regs[A2600_SW_TOGGLES], 0x04);
    io.key(59, false);
    io.key(8, true);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.regs[A2600_SW_TOGGLES], 0x00);
    io.key(8, false);
    io.key(11, true);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.regs[A2600_SW_PULSE], 0x02);
    io.key(11, false);
    io.key(16, true);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.regs[A2600_SW_PULSE], 0x01);
    CHECK_EQ(io.regs[A2600_SW_TOGGLES], 0x00);
    io.key(16, false);
    io.key(9, true);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.joy[0], 0x01);
    io.key(9, false);
    io.key(13, true);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.joy[0], 0x02);
    io.key(13, false);
    io.key(18, true);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.joy[0], 0x08);
    io.key(18, false);
    io.key(60, true);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.joy[0], 0x10);
    io.key(60, false);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.joy[0], 0);

    // Software Joystick defaults to Keyboard (the lines above). USB Controller(s) and None
    // do not put the keyboard on port 1. Leaving USB releases both ports.
    int si = st.find("Software Joystick");
    CHECK(si >= 0);
    CHECK_EQ(st.value(si), 1);
    CHECK_STR(st.item(si).values[0], "USB Controller(s)");
    CHECK_STR(st.item(si).values[1], "Keyboard");
    CHECK_STR(st.item(si).values[2], "None");
    io.key(9, true);
    st.set(si, 0);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.joy[0], 0);
    CHECK_EQ(io.joy[1], 0);
    st.set(si, 2);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.joy[0], 0);
    st.set(si, 1);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.joy[0], 0x01);
    io.key(9, false);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.joy[0], 0);

    // No saved choice: a plugged-in controller selects USB Controller(s) for this run and writes
    // nothing. Unplugging returns to Keyboard. A chosen value stays while a controller is there.
    static const uint8_t hat_pad[] = {
        0x05, 0x01, 0x09, 0x05, 0xA1, 0x01,
        0x15, 0x00, 0x25, 0x01, 0x35, 0x00, 0x45, 0x01, 0x75, 0x01, 0x95, 0x0E, 0x05, 0x09, 0x19, 0x01, 0x29, 0x0E, 0x81, 0x02,
        0x95, 0x02, 0x81, 0x01,
        0x05, 0x01, 0x25, 0x07, 0x46, 0x3B, 0x01, 0x75, 0x04, 0x95, 0x01, 0x65, 0x14, 0x09, 0x39, 0x81, 0x42,
        0x65, 0x00, 0x95, 0x01, 0x81, 0x01,
        0x26, 0xFF, 0x00, 0x46, 0xFF, 0x00, 0x09, 0x30, 0x09, 0x31, 0x09, 0x32, 0x09, 0x35, 0x75, 0x08, 0x95, 0x04, 0x81, 0x02,
        0x06, 0x00, 0xFF, 0x09, 0x20, 0x95, 0x01, 0x81, 0x02,
        0xC0 };
    static int pad_key;
    Settings live(a2600_desc.settings, a2600_desc.nsettings, a2600_desc.store, &fs, "/sd/a2600-stick.cfg", 0);
    live.load();
    c.settings = &live;
    int live_i = live.find("Software Joystick");
    CHECK_EQ(live.layer(live_i), Settings::L_DEFAULT);
    CHECK_EQ(live.value(live_i), 1);
    io.key(9, true);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(io.joy[0], 0x01);
    CHECK(pad_attach(&pad_key, "pad", 0x1234, 0x0001, hat_pad, (int)sizeof(hat_pad)));
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(live.value(live_i), 0);
    CHECK_EQ(live.layer(live_i), Settings::L_DEFAULT);
    CHECK(fs.text("/sd/a2600-stick.cfg").find("Software Joystick") == std::string::npos);
    CHECK_EQ(io.joy[0], 0);
    pad_detach(&pad_key);
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(live.value(live_i), 1);
    CHECK_EQ(io.joy[0], 0x01);
    live.set(live_i, 2);
    CHECK(pad_attach(&pad_key, "pad", 0x1234, 0x0001, hat_pad, (int)sizeof(hat_pad)));
    CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    CHECK_EQ(live.value(live_i), 2);
    CHECK_EQ(io.joy[0], 0);
    pad_detach(&pad_key);
    io.key(9, false);
    c.settings = &st;

    // The buffer is 342; stabilize's NTSC window is 240. A capture that filled the pad still shows 240.
    vid.set_gateware(true);
    io.regs[A2600_FRAME_LINES] = 342 & 0xFF;
    io.regs[A2600_FRAME_LINES + 1] = (uint8_t)(342 >> 8);
    for (int i = 0; i < 4; i++) {
        CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    }
    CHECK_EQ(vid.view_h(), 240u);
    io.regs[A2600_FRAME_LINES] = 240;
    io.regs[A2600_FRAME_LINES + 1] = 0;
    for (int i = 0; i < 4; i++) {
        CHECK_EQ(ops_call(&c, "a2600.picture", 0, 0, &pic), 0);
    }
    CHECK_EQ(vid.view_h(), 240u);

    // A stored zip with no member is not a successful mount. A spec that names the member loads that member.
    c.media_restoring = true;
    c.want_prompt.kind = 0;
    writes = io.log.size();
    CHECK(a2600_desc.mount_slots->mount(&c, 0, "/usb0/two.zip", msg, sizeof(msg)) != 0);
    CHECK(strstr(msg, "several") != 0);
    CHECK_EQ(c.want_prompt.kind, 0);
    CHECK_EQ(io.log.size(), writes);
    CHECK_STR(mounted(&c), "/usb0/two.zip|dir/b.bin");
    io.log.clear();
    CHECK_EQ(a2600_desc.mount_slots->mount(&c, 0, "/usb0/two.zip|a.a26", msg, sizeof(msg)), 0);
    CHECK_EQ(c.want_prompt.kind, 0);
    CHECK(cart_data(io, std::vector<uint8_t>{'A', 'A', 'A'}));
    CHECK_STR(mounted(&c), "/usb0/two.zip|a.a26");
    writes = io.log.size();
    CHECK(a2600_desc.mount_slots->mount(&c, 0, "/usb0/two.zip|missing.bin", msg, sizeof(msg)) != 0);
    CHECK(strstr(msg, "missing.bin") != 0);
    CHECK_EQ(io.log.size(), writes);
    CHECK_STR(mounted(&c), "/usb0/two.zip|a.a26");
    c.media_restoring = false;

    // Run on a zip of several images leaves the menu up on the member list. Cancel keeps the cartridge that is loaded.
    // The chosen member then closes the menu. A zip of one image never asks, and closes the menu as before.
    struct Host : MenuHost {
        void info(int, char *out, int n) { if (n > 0) out[0] = 0; }
        bool return_to_host(char *, int) { return false; }
    } host;
    auto row_at = [](MenuCtl &m, int i, char *left, int n) {
        char right[80];
        bool act = false;
        m.row(i, left, n, right, sizeof(right), &act);
    };
    auto go_to = [&](MenuCtl &m, const char *name) {
        char left[200];
        for (int i = 0; i < m.rows(); i++) {
            row_at(m, i, left, sizeof(left));
            if (!strcmp(left, name)) {
                while (m.selected() > i) m.key(KEY_UP);
                while (m.selected() < i) m.key(KEY_DOWN);
                return true;
            }
        }
        printf("no row \"%s\" under \"%s\" (%d rows)\n", name, m.title(), m.rows());
        for (int i = 0; i < m.rows() && i < 24; i++) {
            row_at(m, i, left, sizeof(left));
            printf("  [%s]\n", left);
        }
        return false;
    };
    auto run_named = [&](MenuCtl &m, const char *file) {
        m.open();
        m.key(KEY_F3);
        if (strcmp(m.title(), "/usb0") != 0) {
            CHECK(go_to(m, "usb0/"));
            m.key(KEY_RETURN);
        }
        CHECK(go_to(m, file));
        m.key(KEY_RETURN);
        CHECK(m.chooser());
        CHECK(go_to(m, "Run"));
        return m.key(KEY_RETURN);
    };
    io.log.clear();
    CHECK_EQ(run_file(&c, "/usb0/game.a26", msg, sizeof(msg)), 0);
    CHECK_STR(mounted(&c), "/usb0/game.a26");
    MenuCtl menu(&c, &host);
    CHECK_EQ(run_named(menu, "two.zip"), MenuCtl::R_REDRAW);
    CHECK(menu.picking());
    CHECK_STR(mounted(&c), "/usb0/game.a26");
    CHECK_EQ(menu.key(KEY_ESCAPE), MenuCtl::R_REDRAW);
    CHECK(!menu.picking());
    CHECK_STR(mounted(&c), "/usb0/game.a26");
    CHECK_STR(ops_state(&c, "a2600.cartridge.image"), "game.a26");
    CHECK_EQ(run_named(menu, "two.zip"), MenuCtl::R_REDRAW);
    CHECK(menu.picking());
    CHECK(go_to(menu, "dir/b.bin"));
    io.log.clear();
    CHECK_EQ(menu.key(KEY_RETURN), MenuCtl::R_CLOSE);
    CHECK(!menu.picking());
    CHECK(cart_bytes(io, std::vector<uint8_t>{'B', 'B', 'B'}));
    CHECK_STR(mounted(&c), "/usb0/two.zip|dir/b.bin");
    io.log.clear();
    CHECK_EQ(run_named(menu, "one.zip"), MenuCtl::R_CLOSE);
    CHECK(!menu.picking());
    CHECK(cart_bytes(io, ramp));
    CHECK_STR(mounted(&c), "/usb0/one.zip");

    DONE("test_a2600");
}
