# Cathedral Flight

Run python -B pd2rx/tools/check_cathedral_clock.py NEW_SCRATCH_DIRECTORY with Visual Studio 2022 Build Tools and Windows SDK. This copies the 12D.15 source and 12D.6 SDK 0.5.0 headers and embedded tracks into a disposable directory. It compares the rebuilt dll with the pinned sibling cathedral-flight.dll, excluding only the two PE timestamps. The build also runs the widget retry tests with mock services. Do not run build.cmd in the checkout.

The ABI 5 companion gates its overlay, at any resolution, on CharacterCreatePanel, MC5_0_0 and MC5Reveal. It draws the embedded flock and moon tracks using D2RLoader Widget, Thread and Overlay services. See ../../docs/moonlit-cathedral.md for integration and scope.


Each visible visit allows up to 60 child lookups and 60 reveal dismissal attempts. A successful lookup starts the original animation timing. Leaving the panel resets the counters. The frame callback no longer writes per-frame diagnostics to disk. This changes the companion binary and requires fresh live qualification before release.
