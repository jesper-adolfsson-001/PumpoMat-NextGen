[CmdletBinding()]
param([switch]$Release)

$ErrorActionPreference = 'Stop'
$configuration = if ($Release) { 'Release' } else { 'Debug' }
$target = Join-Path $PSScriptRoot "build\$configuration\PumpoMat.exe"
$session = [System.Diagnostics.Process]::GetCurrentProcess().SessionId
$instances = @(Get-Process -Name PumpoMat -ErrorAction SilentlyContinue |
    Where-Object { $_.SessionId -eq $session -and $_.Path -eq $target })

if (!$instances.Count) { return }
if ($instances.Count -gt 1) {
    Write-Warning "Multiple windows are running from $target. Leaving them open."
    return
}

# Process.MainWindowHandle skips hidden windows. Locate the Qt top-level
# window even when the simulator was launched by a background build.
if (-not ('PumpoMat.WindowSignal' -as [type])) {
    Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;

namespace PumpoMat {
    public static class WindowSignal {
        [DllImport("user32.dll", CharSet=CharSet.Unicode)]
        static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string className, string title);
        [DllImport("user32.dll")]
        static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
        [DllImport("user32.dll")]
        static extern bool IsWindowEnabled(IntPtr window);
        [DllImport("user32.dll", CharSet=CharSet.Unicode)]
        static extern bool PostMessage(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);

        public static bool RequestClose(uint process) {
            const uint WM_CLOSE = 0x0010;
            IntPtr window = IntPtr.Zero;
            while ((window = FindWindowEx(IntPtr.Zero, window, null,
                    "PumpoMat  |  Virtual controller")) != IntPtr.Zero) {
                uint owner;
                GetWindowThreadProcessId(window, out owner);
                if (owner == process && IsWindowEnabled(window))
                    return PostMessage(window, WM_CLOSE, IntPtr.Zero, IntPtr.Zero);
            }
            return false;
        }
    }
}
"@
}

$simulator = $instances[0]
try {
    # WM_CLOSE follows the same Qt shutdown path as the window's close button.
    # A dialog, a busy UI or a rejected close must never lead to a forced exit.
    if (![PumpoMat.WindowSignal]::RequestClose($simulator.Id)) {
        Write-Warning "Cannot request a normal close of $target. Leaving the session alone."
    } elseif ($simulator.WaitForExit(5000)) {
        Write-Host "Closed $configuration simulator (PID $($simulator.Id))."
    } else {
        Write-Warning 'Simulator did not exit within five seconds. No forced shutdown.'
    }
} catch [System.InvalidOperationException] {
    if (!$simulator.HasExited) { Write-Warning $_.Exception.Message }
} catch [System.ComponentModel.Win32Exception] {
    Write-Warning $_.Exception.Message
} finally {
    $simulator.Dispose()
}
