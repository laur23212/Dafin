#pragma once

// Dafin, plain C++ (no Qt): when a Linux hybrid laptop should draw on its NVIDIA card. There the
// OpenGL driver is picked from environment variables (what prime-run sets), read when the first
// context is made, so main() has to decide before QApplication. GpuPreference.cpp gathers the facts.
namespace drift::gpu {

struct OffloadFacts
{
    bool powerSaving = false;       // Settings › Preview › Graphics card: Power saving
    bool nvidiaDriver = false;      // NVIDIA's kernel driver is running and its GLX library loads
    bool otherGpu = false;          // a second GPU from another vendor
    bool nvidiaIsPrimary = false;   // the firmware's boot card is the NVIDIA one: nothing to redirect
    bool chosenByLauncher = false;  // prime-run, DRI_PRIME or a GLX vendor already in the environment
    bool softwareGl = false;        // low-spec mode's copy on software OpenGL
    bool safeMode = false;
    bool disabled = false;          // DAFIN_NO_GPU_OFFLOAD, also set after OpenGL failed on the card
};

inline bool hybridWithNvidia(const OffloadFacts &f)
{
    return f.nvidiaDriver && f.otherGpu && !f.nvidiaIsPrimary;
}

inline bool shouldOffload(const OffloadFacts &f)
{
    return hybridWithNvidia(f) && !f.powerSaving && !f.chosenByLauncher && !f.softwareGl && !f.safeMode
        && !f.disabled;
}

} // namespace drift::gpu
