# Microsoft WebView2 SDK

Vendor SDK version 1.0.4314.35, obtained from the official Microsoft NuGet package.
Only native headers, loaders and license files are retained. The runtime is not
bundled: the installed Microsoft Edge WebView2 Runtime is required for the web
backend; the Win32 backend remains selectable.

Source URL, package SHA-512 and per-file SHA-256 are recorded in sdk-manifest.json.
CMake validates the header and copies the loader for the selected architecture.
No private JLScript sources are transmitted by this dependency setup.
