// omui.host.opensal.gpu — a window that is a surface of opensal, drawn by a graphics card: mrender.rhi.vulkan over mvulkan,
// a Vulkan driver of no platform whose card is behind a provider (`openhal-gpu`, or the one OPENHAL_GPU names). Installed at
// omui.host.desktop's slot (`omui::gpu_slot`); without a provider, or where its card is the CPU, the CPU renderer draws.
//
//     omui::host::opensal::install();
//     omui::host::opensal::gpu::install();   // before a host is made
export module omui.host.opensal.gpu;

import omui.host.desktop;

export namespace omui::host::opensal::gpu {

void install();
// Only where OPENSAL names who shows the windows (omui::host::opensal::install_where_named): asked before another provider.
void install_where_named();
// The provider itself, not installed: for a composition that stands between the host and it.
[[nodiscard]] const GpuService& service();

}  // namespace omui::host::opensal::gpu
