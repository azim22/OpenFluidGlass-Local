# WinRust integration (development branch)

This public GPLv3 fork preserves the upstream source and attribution. The
WinRust application remains a separate repository; no OpenFluidGlass code is
linked into it. The branch is not a product release. The CI job builds the
Legacy library only, never runs a service or installs a hook.

## Integration contract

- Target the exact x64 GA Windows build/revision and verified uDWM/dwmcore
  binary identities. 26200 is in upstream's tested Legacy range; individual
  binary compatibility is not yet proven.
- Start with a dedicated WinRust-owned backing window. The companion requests
  normal native accent; a versioned opt-in via an authenticated window ownership
  contract is required before enabling the external renderer. Do not treat an
  HWND class, public property or executable basename alone as authorization.
- Other windows must follow unmodified Windows paths. Upstream AccentOverrider
  uses an exclusion list; that is not sufficient. Audit independent
  GlassEngine, GlassKernel, GlassIntegrity, GlassRenderer and frame/caption/
  theme/motion/reflection hooks; disable unrelated global behavior.
- No monitor capture or transfer of pixels to WinRust. Treat protected or
  unknown graphics-resource protection as ineligible before any custom copy
  or rendering. Preserve stock Windows behavior for either. The existing
  GetDescAndHwProtectionStateFromTexture boolean can report false when the
  swapchain could not be identified; that is not positive proof.
- Keep native Windows blur as fallback, do not start the existing upstream
  service, taskbar/Explorer/Start injection, update-check task or updater.
  First isolated Windows validation must establish visual effect, exclusion of
  unrelated windows and stable compositor lifecycle; compile alone is not proof.

The WinRust preview branch qa/openfluidglass-20261230 disables both legacy
desktop-background capture and WGC for glass. Until the external renderer is
connected it uses existing compositor blur for the dock and translucent local
foregrounds for other panels. That build is not a completed optical effect.
