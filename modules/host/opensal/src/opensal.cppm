// omui.host.opensal — windows through opensal: installed, omui.host.desktop's windows are surfaces of the provider that
// OPENSAL names (a desktop's, `local:<path>`), or of the program `osal`, which is then started and shows them as this
// system can. Nothing here is a system's: the same file is a part of an image that runs upon several.
//
//     omui::host::opensal::install();   // before a host is made; omui.sdk does, with its feature `opensal`
export module omui.host.opensal;

import std;
export import omui.host.desktop;
import openhal.link;
import osal.client;

export namespace omui::host::opensal {

// At omui.host.desktop's slots: the windows, and the person's appearance as the provider says it.
void install();
// The same only where OPENSAL names who shows them: for a program that has another system's windows too, asked first. A
// desktop starts its programs so, and the same program elsewhere has the windows it always had. Whether it did.
bool install_where_named();
[[nodiscard]] bool named();

// Who shows the surfaces, instead of the one OPENSAL names: asked when the first window is opened, and again after the
// last was closed. For a program that shows them itself, and for tests.
using Reach = std::function<std::expected<openhal::link::Provider, std::string>()>;
void shown_by(Reach provider);

// A window's surface, for a device that draws its pictures: what SystemWindow::device_target says of one here (its address).
// `now`: the surface as it stands, everything heard that has come; from then on the host shows no picture in it itself.
struct Drawn {
    std::shared_ptr<osal::client::Surfaces>      of;
    std::uint32_t                                surface = 0;
    std::function<const osal::client::Window&()> now;
};
// Whether devices are given the windows: a provider at omui.host.desktop's GPU slot that knows `Drawn` says so
// (omui.host.opensal.gpu). Another's device cannot show in a surface, and the CPU draws.
void takes_devices(bool on);

}  // namespace omui::host::opensal
