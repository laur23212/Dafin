#pragma once

#include "engine/gpu/device/GpuDevice.h"

#include <QList>
#include <QString>

// Which GPU the process runs on, for hybrid laptops. On Windows it
// goes through the registry and the driver exports. Dafin: on Linux it is NVIDIA's render offload,
// the variables prime-run sets (applyRenderOffload); a choice made by whoever launches Dafin
// (prime-run, DRI_PRIME) still wins. hardwareAdapters() is Windows only and empty elsewhere.
//
// GPU *identity* — what each adapter is, and which one OpenGL draws on — lives in GpuDevice.h.
namespace drift::gpu {

// Hardware adapters in DXGI order, software rasterizers skipped. Cached for the process: the
// set of GPUs does not change under a running app in any way the decoders could follow anyway.
QList<Adapter> hardwareAdapters();

// DXGI index of the first hardware adapter with this PCI vendor id, or -1 when none is present.
// AMD is matched on 0x1022 as well: some APUs report the CPU vendor id on the graphics adapter.
int adapterIndexForVendorId(quint16 vendorId);

// DXGI index of the first hardware adapter from the vendor a GL_VENDOR string names, or -1 when
// the string is empty, names no vendor this recognises, or matches no adapter here.
int adapterIndexForGlVendor(const QString &glVendor);

enum class Preference {
    Auto,            // whatever Windows and the driver decide
    PowerSaving,     // the integrated GPU
    HighPerformance, // the discrete GPU
};

// Stable ids for settings and QML: "auto", "integrated", "discrete". Unknown ids are Auto.
QString preferenceId(Preference preference);
Preference preferenceFromId(const QString &id);

Preference storedPreference();

// Windows with at least two hardware adapters, or Linux with an NVIDIA card (its own driver) beside
// the GPU the computer starts on.
bool multipleAdapters();

// Running from an MSIX package (the Microsoft Store build). Its HKCU writes land in a private
// hive the graphics driver never reads, so the choice has to be made in Windows Settings instead.
bool packagedApp();

// True where choosing in Drift changes anything: multipleAdapters() and not packagedApp().
bool preferenceSupported();

// Persists the choice and writes it where Windows keeps per-application GPU preferences. The GPU
// is picked when the graphics driver loads, so this takes effect on the next launch.
void storePreference(Preference preference);

// For main(), before any graphics context exists. Re-asserts a stored non-Auto choice for the
// executable's current path — the registry is keyed on it, and an update that installs somewhere
// else would otherwise drop back to the Windows default — and returns the choice.
Preference applyStoredPreference();

// Dafin, Linux; no-ops elsewhere. The variables are inherited by a restarted copy, where they would
// look like the launcher's choice and outlive a switch to Power saving: this removes the ones an
// earlier Dafin set. First thing in main(), before the launch environment is captured.
void dropInheritedRenderOffload();

// Before any OpenGL context: sends OpenGL to the NVIDIA card of a hybrid laptop unless the stored
// preference is Power saving (GpuOffload.h has the rule). Child processes inherit it.
void applyRenderOffload(bool safeMode);

// applyRenderOffload() redirected this process.
bool renderOffloadActive();

} // namespace drift::gpu
