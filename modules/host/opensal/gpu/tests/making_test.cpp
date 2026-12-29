// The device of a window whose first frames the CPU draws is made on a thread of its own, and goes on when that thread has
// ended: the provider of the card is bound to the program that started it, not to the thread. A program of its own, since the
// first device of a program starts the provider.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.rhi;
import mlibs.rhi.cts;
import omui.host.desktop;
import omui.host.opensal.gpu;

using namespace mcpplibs::mtest;

static UTest cases{"host.opensal.gpu.making", [] {
    "a device goes on when the thread that made it has ended"_test = [] {
        if (!mcpplibs::os::env::get("OPENHAL_GPU")) skip("OPENHAL_GPU names no provider");
        auto making = omui::host::opensal::gpu::service().begin({});
        auto device = making->get();
        expect(fatal(device.has_value())) << (device ? "" : device.error().message);
        auto renderer = making->renderer();
        making.reset();
        mlibs::rhi::cts::declare(**device, {.subject = "mvulkan, its device made on another thread"});
        renderer.reset();  // before the device it draws with
    };
}};
