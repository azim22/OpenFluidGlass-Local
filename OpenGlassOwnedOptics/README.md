# OpenGlassOwnedOptics
Standalone GPL-3.0-only proof for application-owned scenes; **does not refract arbitrary desktop windows**. No capture, external GPU resource handles, hooks, service, registry, or installation.

The original HLSL files are taken directly from the parent OpenGlass directory at build time, with no duplicate source in this repository. Source provenance: azim22/OpenFluidGlass-Local winrust-integration, original DreY85/OpenFluidGlass f98945e5445acf15ea17682657380960394f6036. The root GPL license is copied into the build output. Keep this separate from MIT/Apache source.

Windows x64 MSVC + SDK:
```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
 # Optional self-test (own synthetic texture only):
ctest --test-dir build -C Release --output-on-failure
.\build\Release\OwnedOpticsPreview.exe
```
The real shader is compiled at runtime by D3DCompileFromFile. Minimal controlled proof replaces horizontal blur with a one-tap pass: both inputs are the private source texture; original optical compose, per-channel shifts, saturation, mask and rim remain in Blur.PS_BlurV. Normal preview does not map GPU textures. --self-test uses WARP, reads only its own generated synthetic output, and checks change at the lens edge, motion and no exterior changes. Thresholds are candidate criteria, not a measured result until the test is executed on Windows. Input provenance is intentionally constrained: the renderer allocates its private texture internally and accepts only own RGBA data, not a D3D11 resource/imported handle or HWND source.

The native window belongs to our process; its swapchain is output only. Closing it exits. No privileges required.
