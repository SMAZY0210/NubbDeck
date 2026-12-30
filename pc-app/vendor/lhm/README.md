# Sensor library for the CPU temperature helper

Unchanged DLLs from nuget.org, used by `streamdeck_companion/cpu_temp_helper.py`:

| File | Package | Licence |
|---|---|---|
| `x64/LibreHardwareMonitorLib.dll`, `arm64/LibreHardwareMonitorLib.dll` | LibreHardwareMonitorLib 0.9.6 (net10.0) | MPL-2.0, https://github.com/LibreHardwareMonitor/LibreHardwareMonitor |
| `System.Management.dll` | System.Management 10.0.2 (net10.0, win) | MIT, Microsoft |
| `System.CodeDom.dll` | System.CodeDom 10.0.2 (net10.0) | MIT, Microsoft |

The library reads the CPU's sensors through the PawnIO driver (https://pawnio.eu), which is installed
separately (the settings window offers it, via `winget install namazso.PawnIO`).

`runtimeconfig.json` tells pythonnet to load the .NET 10 runtime.
