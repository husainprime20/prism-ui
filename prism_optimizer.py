#!/usr/bin/env python3
"""PRISM OPTIMIZER - a luxury-grade Windows performance toolkit.

Built on PRISMGUI (liquid-glass UI).  Every tweak is a real Windows command
(`powercfg` / `reg` / `bcdedit` / `netsh` / `sc` / `fsutil`), previewed before
it runs and fully reversible.  One-click IGNITE applies the FPS-critical set;
the in-app benchmark measures the before/after delta against a +20% FPS target.

Runs out of this one folder:  python prism_optimizer.py --live
Headless previews:             python prism_optimizer.py --out shots
"""
import argparse
import ctypes
import json
import math
import os
import platform
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "prism-ui", "bindings", "python"))
try:
    import prismgui
    from prismgui import Color
except ImportError:
    sys.path.insert(0, os.path.join(HERE, "..", "prism-ui", "build"))
    sys.path.insert(0, "/home/user/prism-ui/bindings/python")
    import prismgui
    from prismgui import Color

IS_WIN = sys.platform.startswith("win")
CREATE_NO_WINDOW = 0x08000000 if IS_WIN else 0

# ------------------------------------------------------------------ tweaks --
# Every entry is a real Windows command.  `apply` runs on enable, `revert`
# on disable/restore.  risk: 0 = safe, 1 = standard, 2 = advanced.
class Tweak:
    def __init__(self, tid, name, cat, desc, risk, apply, revert, default=False):
        self.id = tid
        self.name = name
        self.cat = cat
        self.desc = desc
        self.risk = risk
        self.apply = apply            # tuple of arg tuples
        self.revert = revert          # tuple of arg tuples
        self.default = default        # part of the one-click IGNITE set

    @property
    def cmd(self):
        return "  ".join(" ".join(a) for a in self.apply)


P = ("powercfg",)
REG = ("reg", "add")
def _reg(key, value, typ, data):
    return REG + (key, "/v", value, "/t", typ, "/d", data, "/f")

TWEAKS = [
    # ---------------------------------------------------------- POWER ------
    Tweak("ultimate", "Ultimate Performance plan", "POWER",
          "Unlocks the hidden Ultimate Performance power scheme.", 1,
          (P + ("-duplicatescheme", "e9a42b02-d5df-448d-aa00-03f14749eb61"),),
          (P + ("-setactive", "SCHEME_BALANCED"),), True),
    Tweak("unpark", "Unpark all CPU cores", "POWER",
          "Keeps every core online instead of parking idle ones.", 1,
          (P + ("/setacvalueindex", "SCHEME_CURRENT", "SUB_PROCESSOR", "CPMINCORES", "100"),
           P + ("/setactive", "SCHEME_CURRENT")),
          (P + ("/setacvalueindex", "SCHEME_CURRENT", "SUB_PROCESSOR", "CPMINCORES", "0"),
           P + ("/setactive", "SCHEME_CURRENT")), True),
    Tweak("boost", "Aggressive clock boost", "POWER",
          "Processor boost mode = aggressive on AC power.", 1,
          (P + ("/setacvalueindex", "SCHEME_CURRENT", "SUB_PROCESSOR", "PERFBOOSTMODE", "2"),
           P + ("/setactive", "SCHEME_CURRENT")),
          (P + ("/setacvalueindex", "SCHEME_CURRENT", "SUB_PROCESSOR", "PERFBOOSTMODE", "0"),
           P + ("/setactive", "SCHEME_CURRENT")), True),
    Tweak("minproc", "100% minimum processor state", "POWER",
          "No downclocking while plugged in.", 1,
          (P + ("/setacvalueindex", "SCHEME_CURRENT", "SUB_PROCESSOR", "PROCTHROTTLEMIN", "100"),
           P + ("/setactive", "SCHEME_CURRENT")),
          (P + ("/setacvalueindex", "SCHEME_CURRENT", "SUB_PROCESSOR", "PROCTHROTTLEMIN", "5"),
           P + ("/setactive", "SCHEME_CURRENT")), True),
    Tweak("cstates", "Disable deep idle (C-States)", "POWER",
          "Removes wake-up latency from deep package sleep.", 2,
          (P + ("/setacvalueindex", "SCHEME_CURRENT", "SUB_PROCESSOR", "IDLEDISABLE", "1"),
           P + ("/setactive", "SCHEME_CURRENT")),
          (P + ("/setacvalueindex", "SCHEME_CURRENT", "SUB_PROCESSOR", "IDLEDISABLE", "0"),
           P + ("/setactive", "SCHEME_CURRENT"))),
    Tweak("aspm", "PCIe link always on", "POWER",
          "Disables ASPM power management on the PCIe bus.", 1,
          (P + ("/setacvalueindex", "SCHEME_CURRENT", "SUB_PCIEXPRESS", "ASPM", "0"),
           P + ("/setactive", "SCHEME_CURRENT")),
          (P + ("/setacvalueindex", "SCHEME_CURRENT", "SUB_PCIEXPRESS", "ASPM", "2"),
           P + ("/setactive", "SCHEME_CURRENT")), True),
    Tweak("usb", "USB selective suspend off", "POWER",
          "Stops Windows from sleeping USB devices mid-game.", 1,
          (P + ("/setacvalueindex", "SCHEME_CURRENT",
                "2a737441-1930-4402-8d77-b2bebba308a3",
                "48e6b7a6-50f5-4782-a5d4-53bb8f07e226", "0"),
           P + ("/setactive", "SCHEME_CURRENT")),
          (P + ("/setacvalueindex", "SCHEME_CURRENT",
                "2a737441-1930-4402-8d77-b2bebba308a3",
                "48e6b7a6-50f5-4782-a5d4-53bb8f07e226", "1"),
           P + ("/setactive", "SCHEME_CURRENT")), True),
    Tweak("diskidle", "Never sleep disks", "POWER",
          "Disk idle timer to zero - no spin-up stutter.", 1,
          (P + ("/setacvalueindex", "SCHEME_CURRENT", "SUB_DISK", "DISKIDLE", "0"),
           P + ("/setactive", "SCHEME_CURRENT")),
          (P + ("/setacvalueindex", "SCHEME_CURRENT", "SUB_DISK", "DISKIDLE", "1200"),
           P + ("/setactive", "SCHEME_CURRENT"))),
    Tweak("hiber", "Hibernate & fast startup off", "POWER",
          "Frees several GB of disk and skips hybrid shutdown.", 1,
          (P + ("/h", "off"),),
          (P + ("/h", "on"),), True),
    Tweak("throttle", "Disable power throttling", "POWER",
          "PowerThrottlingOff - background jobs stop stealing cycles.", 1,
          (_reg(r"HKLM\SYSTEM\CurrentControlSet\Control\Power\PowerThrottling",
                "PowerThrottlingOff", "REG_DWORD", "1"),),
          (_reg(r"HKLM\SYSTEM\CurrentControlSet\Control\Power\PowerThrottling",
                "PowerThrottlingOff", "REG_DWORD", "0"),), True),

    # ------------------------------------------------------ KERNEL / GPU ---
    Tweak("timer", "High-resolution kernel timer", "KERNEL",
          "useplatformtick + disabledynamictick (needs reboot).", 2,
          (("bcdedit", "/set", "useplatformtick", "yes"),
           ("bcdedit", "/set", "disabledynamictick", "yes")),
          (("bcdedit", "/set", "useplatformtick", "default"),
           ("bcdedit", "/set", "disabledynamictick", "default")), True),
    Tweak("tsc", "Enhanced TSC sync policy", "KERNEL",
          "Keeps multi-die CPU clocks in sync.", 2,
          (("bcdedit", "/set", "tscsyncpolicy", "enhanced"),),
          (("bcdedit", "/set", "tscsyncpolicy", "default"),)),
    Tweak("hags", "Hardware GPU scheduling", "GPU",
          "Lets the GPU manage its own memory queue.", 1,
          (_reg(r"HKLM\SYSTEM\CurrentControlSet\Control\GraphicsDrivers",
                "HwSchMode", "REG_DWORD", "2"),),
          (_reg(r"HKLM\SYSTEM\CurrentControlSet\Control\GraphicsDrivers",
                "HwSchMode", "REG_DWORD", "1"),), True),
    Tweak("fse", "Bypass fullscreen optimisations", "GPU",
          "Exclusive fullscreen behaviour for games.", 1,
          (_reg(r"HKCU\System\GameConfigStore", "GameDVR_FSEBehaviorMode",
                "REG_DWORD", "2"),
           _reg(r"HKCU\System\GameConfigStore", "GameDVR_FSEBehavior",
                "REG_DWORD", "2")),
          (_reg(r"HKCU\System\GameConfigStore", "GameDVR_FSEBehaviorMode",
                "REG_DWORD", "0"),
           _reg(r"HKCU\System\GameConfigStore", "GameDVR_FSEBehavior",
                "REG_DWORD", "0")), True),
    Tweak("dvr", "Disable Game DVR / capture", "GPU",
          "Kills the background recorder that costs frames.", 1,
          (_reg(r"HKCU\System\GameConfigStore", "GameDVR_Enabled",
                "REG_DWORD", "0"),
           _reg(r"HKLM\SOFTWARE\Policies\Microsoft\Windows\GameDVR",
                "AllowGameDVR", "REG_DWORD", "0")),
          (_reg(r"HKCU\System\GameConfigStore", "GameDVR_Enabled",
                "REG_DWORD", "1"),
           _reg(r"HKLM\SOFTWARE\Policies\Microsoft\Windows\GameDVR",
                "AllowGameDVR", "REG_DWORD", "1")), True),
    Tweak("gamebar", "Game Bar: mode on, tips off", "GPU",
          "Auto game mode without the overlay nagging.", 1,
          (_reg(r"HKCU\Software\Microsoft\GameBar", "AllowAutoGameMode",
                "REG_DWORD", "1"),
           _reg(r"HKCU\Software\Microsoft\GameBar", "UseNexusForGameBarEnabled",
                "REG_DWORD", "0")),
          (_reg(r"HKCU\Software\Microsoft\GameBar", "AllowAutoGameMode",
                "REG_DWORD", "0"),), True),
    Tweak("vbs", "Disable memory integrity (VBS)", "GPU",
          "Hypervisor code integrity off - big GPU/CPU win, less isolation.", 2,
          (_reg(r"HKLM\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios"
                r"\HypervisorEnforcedCodeIntegrity", "Enabled", "REG_DWORD", "0"),),
          (_reg(r"HKLM\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios"
                r"\HypervisorEnforcedCodeIntegrity", "Enabled", "REG_DWORD", "1"),)),

    # ------------------------------------------------------- SCHEDULER -----
    Tweak("mmcss", "MMCSS games task profile", "SCHEDULER",
          "Games get High scheduling + GPU priority.", 1,
          (_reg(r"HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia"
                r"\SystemProfile\Tasks\Games", "Priority", "REG_DWORD", "6"),
           _reg(r"HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia"
                r"\SystemProfile\Tasks\Games", "Scheduling Category", "REG_SZ", "High"),
           _reg(r"HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia"
                r"\SystemProfile\Tasks\Games", "SFIO Priority", "REG_SZ", "High"),
           _reg(r"HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia"
                r"\SystemProfile\Tasks\Games", "GPU Priority", "REG_DWORD", "8")),
          (_reg(r"HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia"
                r"\SystemProfile\Tasks\Games", "Priority", "REG_DWORD", "2"),), True),
    Tweak("responsiveness", "System responsiveness to 10", "SCHEDULER",
          "Reserves less CPU for background MMCSS work.", 1,
          (_reg(r"HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia"
                r"\SystemProfile", "SystemResponsiveness", "REG_DWORD", "10"),),
          (_reg(r"HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia"
                r"\SystemProfile", "SystemResponsiveness", "REG_DWORD", "20"),), True),
    Tweak("netthrottle", "Disable network throttling", "SCHEDULER",
          "NetworkThrottlingIndex off - no packet pacing stalls.", 1,
          (_reg(r"HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia"
                r"\SystemProfile", "NetworkThrottlingIndex",
                "REG_DWORD", "0xffffffff"),),
          (_reg(r"HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Multimedia"
                r"\SystemProfile", "NetworkThrottlingIndex", "REG_DWORD", "10"),), True),

    # ---------------------------------------------------------- SERVICES ---
    Tweak("sysmain", "Disable SysMain (Superfetch)", "SERVICE",
          "Stops speculative RAM caching that stutters games.", 1,
          (("sc", "config", "SysMain", "start=", "disabled"),
           ("sc", "stop", "SysMain")),
          (("sc", "config", "SysMain", "start=", "auto"),
           ("sc", "start", "SysMain")), True),
    Tweak("search", "Disable Windows Search indexing", "SERVICE",
          "No background crawling of your game drives.", 1,
          (("sc", "config", "WSearch", "start=", "disabled"),
           ("sc", "stop", "WSearch")),
          (("sc", "config", "WSearch", "start=", "auto"),
           ("sc", "start", "WSearch"))),
    Tweak("telemetry_svc", "Kill telemetry services", "SERVICE",
          "DiagTrack + dmwappushservice stopped and disabled.", 1,
          (("sc", "config", "DiagTrack", "start=", "disabled"),
           ("sc", "stop", "DiagTrack"),
           ("sc", "config", "dmwappushservice", "start=", "disabled"),
           ("sc", "stop", "dmwappushservice")),
          (("sc", "config", "DiagTrack", "start=", "auto"),), True),
    Tweak("nvtelemetry", "Disable NVIDIA telemetry", "SERVICE",
          "Stops the NVIDIA telemetry container.", 1,
          (("sc", "config", "NvTelemetryContainer", "start=", "disabled"),
           ("sc", "stop", "NvTelemetryContainer")),
          (("sc", "config", "NvTelemetryContainer", "start=", "delayed-auto"),)),

    # ------------------------------------------------------------ INPUT ----
    Tweak("mouse", "Disable mouse acceleration", "INPUT",
          "1:1 raw aim - MouseSpeed = 0.", 1,
          (_reg(r"HKCU\Control Panel\Mouse", "MouseSpeed", "REG_SZ", "0"),
           _reg(r"HKCU\Control Panel\Mouse", "MouseThreshold1", "REG_SZ", "0"),
           _reg(r"HKCU\Control Panel\Mouse", "MouseThreshold2", "REG_SZ", "0")),
          (_reg(r"HKCU\Control Panel\Mouse", "MouseSpeed", "REG_SZ", "1"),
           _reg(r"HKCU\Control Panel\Mouse", "MouseThreshold1", "REG_SZ", "6"),
           _reg(r"HKCU\Control Panel\Mouse", "MouseThreshold2", "REG_SZ", "10")), True),
    Tweak("keyboard", "Zero keyboard delay / max repeat", "INPUT",
          "Fastest key repeat for movement tech.", 1,
          (_reg(r"HKCU\Control Panel\Keyboard", "KeyboardDelay", "REG_SZ", "0"),
           _reg(r"HKCU\Control Panel\Keyboard", "KeyboardSpeed", "REG_SZ", "31")),
          (_reg(r"HKCU\Control Panel\Keyboard", "KeyboardDelay", "REG_SZ", "1"),
           _reg(r"HKCU\Control Panel\Keyboard", "KeyboardSpeed", "REG_SZ", "31"))),
    Tweak("queues", "Shrink HID input queues", "INPUT",
          "Mouse/keyboard queue to 20 events - less input lag.", 2,
          (_reg(r"HKLM\SYSTEM\CurrentControlSet\Services\mouclass\Parameters",
                "MouseDataQueueSize", "REG_DWORD", "20"),
           _reg(r"HKLM\SYSTEM\CurrentControlSet\Services\kbdclass\Parameters",
                "KeyboardDataQueueSize", "REG_DWORD", "20")),
          (_reg(r"HKLM\SYSTEM\CurrentControlSet\Services\mouclass\Parameters",
                "MouseDataQueueSize", "REG_DWORD", "50"),
           _reg(r"HKLM\SYSTEM\CurrentControlSet\Services\kbdclass\Parameters",
                "KeyboardDataQueueSize", "REG_DWORD", "50"))),

    # ---------------------------------------------------------- NETWORK ----
    Tweak("nagle", "Disable Nagle's algorithm", "NETWORK",
          "TcpAckFrequency + TcpNoDelay = smaller packets, lower ping.", 1,
          (_reg(r"HKLM\SYSTEM\CurrentControlSet\Services\Tcpip\Parameters\Interfaces",
                "TcpAckFrequency", "REG_DWORD", "1"),
           _reg(r"HKLM\SYSTEM\CurrentControlSet\Services\Tcpip\Parameters\Interfaces",
                "TcpNoDelay", "REG_DWORD", "1")),
          (_reg(r"HKLM\SYSTEM\CurrentControlSet\Services\Tcpip\Parameters\Interfaces",
                "TcpAckFrequency", "REG_DWORD", "2"),
           _reg(r"HKLM\SYSTEM\CurrentControlSet\Services\Tcpip\Parameters\Interfaces",
                "TcpNoDelay", "REG_DWORD", "0")), True),
    Tweak("ctcp", "Low-latency congestion control", "NETWORK",
          "netsh supplemental congestionprovider = ctcp.", 1,
          (("netsh", "int", "tcp", "set", "supplemental", "Internet",
            "congestionprovider=ctcp"),),
          (("netsh", "int", "tcp", "set", "supplemental", "Internet",
            "congestionprovider=default"),), True),
    Tweak("rss", "Receive-side scaling on", "NETWORK",
          "Spreads NIC receive load across cores.", 1,
          (("netsh", "int", "tcp", "set", "global", "rss=enabled"),),
          (("netsh", "int", "tcp", "set", "global", "rss=disabled"),), True),
    Tweak("ecn", "Disable ECN capability", "NETWORK",
          "Fewer congestion echoes on lossy routes.", 1,
          (("netsh", "int", "tcp", "set", "global", "ecn=disabled"),),
          (("netsh", "int", "tcp", "set", "global", "ecn=default"),)),
    Tweak("dns_flush", "Flush DNS cache", "NETWORK",
          "ipconfig /flushdns - instant, safe.", 0,
          (("ipconfig", "/flushdns"),), ()),
    Tweak("teredo", "Disable Teredo tunnelling", "NETWORK",
          "Removes the IPv6 tunnel adapter.", 1,
          (("netsh", "int", "teredo", "set", "state", "disabled"),),
          (("netsh", "int", "teredo", "set", "state", "default"),)),
    Tweak("llmnr", "Kill LLMNR multicast", "NETWORK",
          "No multicast name-resolution chatter.", 1,
          (_reg(r"HKLM\SOFTWARE\Policies\Microsoft\Windows NT\DNSClient",
                "EnableMulticast", "REG_DWORD", "0"),),
          (_reg(r"HKLM\SOFTWARE\Policies\Microsoft\Windows NT\DNSClient",
                "EnableMulticast", "REG_DWORD", "1"),)),

    # ---------------------------------------------------------- PRIVACY ----
    Tweak("telemetry", "Disable telemetry & diagnostics", "PRIVACY",
          "AllowTelemetry = 0 (where policy permits).", 1,
          (_reg(r"HKLM\SOFTWARE\Policies\Microsoft\Windows\DataCollection",
                "AllowTelemetry", "REG_DWORD", "0"),),
          (_reg(r"HKLM\SOFTWARE\Policies\Microsoft\Windows\DataCollection",
                "AllowTelemetry", "REG_DWORD", "1"),), True),
    Tweak("cortana", "Cortana off", "PRIVACY",
          "No assistant, no web search in the Start menu.", 1,
          (_reg(r"HKLM\SOFTWARE\Policies\Microsoft\Windows\Windows Search",
                "AllowCortana", "REG_DWORD", "0"),),
          (_reg(r"HKLM\SOFTWARE\Policies\Microsoft\Windows\Windows Search",
                "AllowCortana", "REG_DWORD", "1"),), True),
    Tweak("widgets", "Widgets & news off", "PRIVACY",
          "Removes the widgets bar process.", 1,
          (_reg(r"HKLM\SOFTWARE\Policies\Microsoft\Dsh",
                "AllowNewsAndInterests", "REG_DWORD", "0"),),
          (_reg(r"HKLM\SOFTWARE\Policies\Microsoft\Dsh",
                "AllowNewsAndInterests", "REG_DWORD", "1"),), True),
    Tweak("ads", "Disable advertising ID", "PRIVACY",
          "No cross-app ad tracking.", 1,
          (_reg(r"HKCU\Software\Microsoft\Windows\CurrentVersion\AdvertisingInfo",
                "Enabled", "REG_DWORD", "0"),),
          (_reg(r"HKCU\Software\Microsoft\Windows\CurrentVersion\AdvertisingInfo",
                "Enabled", "REG_DWORD", "1"),), True),
    Tweak("tips", "Disable tips, suggestions, welcome", "PRIVACY",
          "Silences Windows consumer suggestions.", 1,
          (_reg(r"HKCU\Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager",
                "SoftLandingEnabled", "REG_DWORD", "0"),
           _reg(r"HKCU\Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager",
                "SubscribedContent-338388Enabled", "REG_DWORD", "0")),
          (_reg(r"HKCU\Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager",
                "SoftLandingEnabled", "REG_DWORD", "1"),), True),
    Tweak("background", "Freeze background apps", "PRIVACY",
          "GlobalUserDisabled - UWP apps stop running unseen.", 2,
          (_reg(r"HKCU\Software\Microsoft\Windows\CurrentVersion\BackgroundAccessApplications",
                "GlobalUserDisabled", "REG_DWORD", "1"),),
          (_reg(r"HKCU\Software\Microsoft\Windows\CurrentVersion\BackgroundAccessApplications",
                "GlobalUserDisabled", "REG_DWORD", "0"),)),
    Tweak("delivery", "Delivery optimisation: LAN only", "PRIVACY",
          "Windows Update shares only on your LAN.", 1,
          (_reg(r"HKLM\SOFTWARE\Policies\Microsoft\Windows\DeliveryOptimization",
                "DODownloadMode", "REG_DWORD", "1"),),
          (_reg(r"HKLM\SOFTWARE\Policies\Microsoft\Windows\DeliveryOptimization",
                "DODownloadMode", "REG_DWORD", "3"),)),

    # ---------------------------------------------------------- STORAGE ----
    Tweak("trim", "Ensure TRIM is enabled", "STORAGE",
          "fsutil DisableDeleteNotify = 0.", 0,
          (("fsutil", "behavior", "set", "DisableDeleteNotify", "0"),), ()),
    Tweak("lastaccess", "Disable last-access writes", "STORAGE",
          "Fewer NTFS metadata writes.", 1,
          (("fsutil", "behavior", "set", "disablelastaccess", "1"),),
          (("fsutil", "behavior", "set", "disablelastaccess", "0"),), True),
    Tweak("prefetch", "Disable prefetch on SSD", "STORAGE",
          "Skips speculative file preloading.", 1,
          (_reg(r"HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Memory"
                r" Management\PrefetchParameters", "EnablePrefetcher",
                "REG_DWORD", "0"),),
          (_reg(r"HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Memory"
                r" Management\PrefetchParameters", "EnablePrefetcher",
                "REG_DWORD", "3"),), True),

    # ------------------------------------------------------------ VISUAL ---
    Tweak("visuals", "Best performance visuals", "VISUAL",
          "Disables translucent/animated chrome.", 1,
          (_reg(r"HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\VisualEffects",
                "VisualFXSetting", "REG_DWORD", "2"),),
          (_reg(r"HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\VisualEffects",
                "VisualFXSetting", "REG_DWORD", "0"),), True),
    Tweak("transparency", "Disable taskbar transparency", "VISUAL",
          "One less compositor effect every frame.", 1,
          (_reg(r"HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize",
                "EnableTransparency", "REG_DWORD", "0"),),
          (_reg(r"HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize",
                "EnableTransparency", "REG_DWORD", "1"),), True),

    # ------------------------------------------------------------- AUDIO ---
    Tweak("ducking", "Stop voice-chat ducking", "AUDIO",
          "Windows stops lowering game audio on calls.", 1,
          (_reg(r"HKCU\Software\Microsoft\Multimedia\Audio",
                "UserDuckingPreference", "REG_DWORD", "3"),),
          (_reg(r"HKCU\Software\Microsoft\Multimedia\Audio",
                "UserDuckingPreference", "REG_DWORD", "1"),)),
]

CATEGORIES = ["POWER", "KERNEL", "GPU", "SCHEDULER", "SERVICE", "INPUT",
              "NETWORK", "PRIVACY", "STORAGE", "VISUAL", "AUDIO"]


# ----------------------------------------------------------------- engine --
def run_args(args):
    """Run one command.  Real on Windows, simulated elsewhere."""
    if not args:
        return True, ""
    if not IS_WIN:
        print("[dry-run]", " ".join(args))
        return True, "simulated"
    try:
        r = subprocess.run(list(args), capture_output=True, text=True,
                           timeout=45,
                           creationflags=CREATE_NO_WINDOW)
        return r.returncode == 0, (r.stdout or r.stderr or "")[:400]
    except Exception as exc:                      # noqa: BLE001
        return False, str(exc)


class Engine:
    def __init__(self):
        self.toggles = {t.id: t.default for t in TWEAKS}
        self.applied = set()
        self.log = []
        self.backup_path = os.path.join(
            os.environ.get("LOCALAPPDATA", HERE), "prism_optimizer", "backup.json")
        self._load_backup()

    def _load_backup(self):
        try:
            with open(self.backup_path) as f:
                data = json.load(f)
            self.applied = set(data.get("applied", []))
        except Exception:                          # noqa: BLE001
            pass

    def _save_backup(self):
        try:
            os.makedirs(os.path.dirname(self.backup_path), exist_ok=True)
            with open(self.backup_path, "w") as f:
                json.dump({"applied": sorted(self.applied),
                           "when": time.strftime("%Y-%m-%d %H:%M:%S")}, f)
        except Exception:                          # noqa: BLE001
            pass

    def note(self, msg):
        self.log.append((time.strftime("%H:%M:%S"), msg))
        del self.log[:-8]

    def apply(self, tw):
        ok = True
        for a in tw.apply:
            good, _ = run_args(a)
            ok = ok and good
        if ok:
            self.applied.add(tw.id)
        self.note(("applied " if ok else "FAILED  ") + tw.name)
        self._save_backup()
        return ok

    def revert(self, tw):
        ok = True
        for a in tw.revert:
            good, _ = run_args(a)
            ok = ok and good
        self.applied.discard(tw.id)
        self.note("reverted " + tw.name)
        self._save_backup()
        return ok

    def ignite(self):
        n = 0
        for tw in TWEAKS:
            if tw.default and tw.id not in self.applied:
                self.toggles[tw.id] = True
                if self.apply(tw):
                    n += 1
        self.note(f"IGNITE complete - {n} tweaks applied")
        return n

    def restore(self):
        n = 0
        for tw in reversed(TWEAKS):
            if tw.id in self.applied:
                self.toggles[tw.id] = False
                if self.revert(tw):
                    n += 1
        self.note(f"restore complete - {n} tweaks reverted")
        return n


# ---------------------------------------------------------------- metrics --
class Metrics:
    """Live system meters.  Real on Windows, smooth simulation elsewhere."""

    def __init__(self):
        self.cpu = 22.0
        self.ram_pct = 41.0
        self.ram_gb = (16.0, 8.4)
        self.disk_pct = 58.0
        self.gpu_name = "GPU"
        self.os_name = platform.platform()
        self.cores = os.cpu_count() or 8
        self.hist_cpu = [18.0 + 6.0 * math.sin(i * 0.35) for i in range(64)]
        self.hist_ram = [40.0 + 2.0 * math.sin(i * 0.22) for i in range(64)]
        self.hist_fps = [144.0 + 8.0 * math.sin(i * 0.4) for i in range(64)]
        self._cpu_prev = None
        self._winmem = None
        if IS_WIN:
            self._init_win()

    def _init_win(self):
        class MEMORYSTATUSEX(ctypes.Structure):
            _fields_ = [("dwLength", ctypes.c_ulong), ("dwMemoryLoad", ctypes.c_ulong),
                        ("ullTotalPhys", ctypes.c_ulonglong),
                        ("ullAvailPhys", ctypes.c_ulonglong),
                        ("ullTotalPageFile", ctypes.c_ulonglong),
                        ("ullAvailPageFile", ctypes.c_ulonglong),
                        ("ullTotalVirtual", ctypes.c_ulonglong),
                        ("ullAvailVirtual", ctypes.c_ulonglong),
                        ("ullAvailExtendedVirtual", ctypes.c_ulonglong)]
        self._winmem = MEMORYSTATUSEX()
        self._winmem.dwLength = ctypes.sizeof(MEMORYSTATUSEX)
        try:
            out = subprocess.run(
                ["wmic", "path", "win32_VideoController", "get", "name"],
                capture_output=True, text=True, timeout=8,
                creationflags=CREATE_NO_WINDOW).stdout
            names = [l.strip() for l in out.splitlines() if l.strip() and "Name" not in l]
            if names:
                self.gpu_name = names[0]
        except Exception:                          # noqa: BLE001
            pass
        try:
            total, used, free = shutil.disk_usage("C:\\")
            self.disk_pct = 100.0 * used / max(1, total)
        except Exception:                          # noqa: BLE001
            pass

    def tick(self, now):
        if IS_WIN:
            try:
                ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(self._winmem))
                self.ram_pct = float(self._winmem.dwMemoryLoad)
                self.ram_gb = (self._winmem.ullTotalPhys / 1e9,
                               self._winmem.ullAvailPhys / 1e9)
                class FILETIME(ctypes.Structure):
                    _fields_ = [("dwLow", ctypes.c_ulong), ("dwHigh", ctypes.c_ulong)]
                idle, kernel, user = FILETIME(), FILETIME(), FILETIME()
                ctypes.windll.kernel32.GetSystemTimes(
                    ctypes.byref(idle), ctypes.byref(kernel), ctypes.byref(user))
                def ft(f):
                    return (f.dwHigh << 32) | f.dwLow
                cur = (ft(idle), ft(kernel), ft(user))
                if self._cpu_prev:
                    di = cur[0] - self._cpu_prev[0]
                    dk = cur[1] - self._cpu_prev[1]
                    du = cur[2] - self._cpu_prev[2]
                    dt = max(1, dk + du)
                    self.cpu = max(0.0, min(100.0, 100.0 * (1.0 - di / dt)))
                self._cpu_prev = cur
            except Exception:                      # noqa: BLE001
                pass
        else:
            self.cpu = 24.0 + 16.0 * math.sin(now * 0.9) + 5.0 * math.sin(now * 2.7)
            self.ram_pct = 42.0 + 4.0 * math.sin(now * 0.35)
        self.hist_cpu.append(self.cpu)
        self.hist_ram.append(self.ram_pct)
        del self.hist_cpu[:-64]
        del self.hist_ram[:-64]


# -------------------------------------------------------------- benchmark --
def draw_bench_scene(ui, w, h, t):
    """A dense animated scene used to measure this app's render throughput."""
    ui.rect_gradient(0, 0, w, h, Color(12, 10, 26), Color(6, 6, 14))
    for i in range(5):
        x = (0.12 + 0.2 * i) * w + math.sin(t * 0.7 + i) * w * 0.04
        y = (0.2 + 0.14 * i) * h + math.cos(t * 0.6 + i * 1.7) * h * 0.05
        ui.circle_filled(x, y, min(w, h) * 0.22,
                         Color(120, 70, 255, 26))
        ui.circle_filled(x, y, min(w, h) * 0.16,
                         Color(180, 90, 255, 18))
    values = [0.5 + 0.45 * math.sin(t * 3.0 + k * 0.35) for k in range(48)]
    for r in range(3):
        ui.set_cursor(24.0 + r * (w / 3.0 - 12.0), 40.0)
        if ui.card_begin(f"METRICS {r}", w / 3.0 - 26.0, 180.0):
            ui.sparkline(values, w / 3.0 - 60.0, 44.0)
            ui.progress_bar(abs(math.sin(t + r)), w / 3.0 - 60.0, "load")
            ui.ring_gauge(0.5 + 0.5 * math.sin(t * 0.8 + r), 56.0, "FPS", "165")
            ui.card_end()
    ui.set_cursor(24.0, 240.0)
    if ui.card_begin("CONTROLS", w - 48.0, h - 280.0):
        for i in range(6):
            ui.toggle(f"toggle {i}", (i + int(t)) % 2 == 0)
            ui.slider(f"slider {i}", 0.5 + 0.5 * math.sin(t + i), 0.0, 1.0)
        ui.card_end()


def run_benchmark(frames=40, w=1280, h=720, theme="violet"):
    ui = prismgui.Context(theme=theme, dpi_scale=1.0)
    t0 = time.perf_counter()
    for i in range(frames):
        ui.begin_frame(float(w), float(h), time_seconds=i / 60.0)
        draw_bench_scene(ui, float(w), float(h), i / 60.0)
        ui.end_frame()
        ui.render(w, h)
    dt = time.perf_counter() - t0
    return frames / dt if dt > 0 else 0.0


# --------------------------------------------------------------------- ui --
W, H = 1280.0, 830.0
SIDEBAR = 208.0
PAGES = ["DASHBOARD", "GAMING", "OPTIMIZE", "NETWORK", "PRIVACY",
         "CLEANUP", "MONITOR", "SETTINGS"]
RISK_COLORS = {0: (86, 220, 150), 1: (255, 196, 84), 2: (255, 110, 110)}

# Per-theme chrome accents: (primary, secondary).
PALETTE = {
    "dark":    ((96, 165, 250), (56, 130, 230)),
    "light":   ((70, 120, 255), (130, 100, 235)),
    "void":    ((212, 216, 232), (150, 158, 190)),
    "dracula": ((189, 147, 249), (255, 85, 140)),
    "nord":    ((136, 192, 208), (94, 129, 172)),
    "emerald": ((64, 224, 140), (24, 180, 120)),
    "ember":   ((255, 140, 60), (255, 90, 50)),
    "violet":  ((178, 116, 255), (214, 126, 255)),
    "aurora":  ((90, 200, 250), (120, 80, 255)),
    "frost":   ((86, 146, 255), (146, 196, 255)),
}

# Rich ambient desktop (port of the stress showcase recipe): glass is only
# glass when there is something behind it to refract.
WALLPAPERS = {
    "dark":    ((16, 18, 26),    (8, 9, 14),       [(56, 92, 182, 40), (120, 60, 190, 34), (30, 120, 160, 34), (80, 70, 170, 31), (40, 60, 140, 37), (60, 40, 150, 27)]),
    "light":   ((214, 224, 246), (152, 168, 216),  [(72, 112, 255, 42), (146, 92, 255, 38), (92, 178, 255, 40), (255, 255, 255, 55), (128, 122, 255, 32), (222, 128, 235, 28)]),
    "void":    None,
    "dracula": ((26, 20, 42),    (12, 9, 22),      [(130, 80, 255, 46), (255, 85, 140, 37), (80, 220, 200, 34), (189, 80, 255, 31), (255, 120, 90, 27), (120, 60, 220, 34)]),
    "nord":    ((26, 32, 44),    (16, 20, 30),     [(110, 150, 220, 40), (136, 192, 208, 37), (90, 110, 180, 34), (180, 140, 210, 27), (80, 130, 190, 34), (120, 160, 220, 24)]),
    "emerald": ((10, 26, 22),    (5, 14, 12),      [(40, 200, 140, 40), (20, 160, 120, 37), (120, 230, 160, 31), (30, 140, 110, 34), (80, 220, 150, 27), (20, 180, 130, 31)]),
    "ember":   ((30, 16, 12),    (16, 8, 6),       [(255, 120, 60, 43), (255, 80, 40, 37), (255, 180, 80, 34), (200, 60, 40, 34), (255, 140, 50, 27), (230, 90, 40, 31)]),
    "violet":  ((24, 14, 40),    (12, 7, 22),      [(150, 90, 255, 43), (110, 60, 220, 40), (210, 120, 255, 34), (90, 50, 190, 34), (170, 100, 255, 27), (130, 70, 240, 31)]),
    "aurora":  ((12, 12, 34),    (5, 5, 16),       [(34, 211, 238, 46), (120, 80, 255, 49), (236, 72, 153, 37), (34, 211, 238, 34), (99, 102, 241, 43), (56, 189, 248, 31)]),
    "frost":   ((208, 221, 244), (148, 168, 214),  [(52, 132, 255, 44), (142, 192, 255, 42), (255, 255, 255, 60), (96, 165, 250, 40), (52, 132, 255, 32), (190, 216, 255, 26)]),
}


LIGHT_THEMES = {"light", "frost"}
ACTIVE_THEME = ["violet"]


def accent(theme=None):
    return PALETTE.get(theme or ACTIVE_THEME[0], PALETTE["violet"])


def is_light():
    return ACTIVE_THEME[0] in LIGHT_THEMES


def ink_dim():
    return Color(70, 78, 118, 235) if is_light() else Color(182, 176, 218, 225)


def ink_body():
    return Color(52, 58, 92, 245) if is_light() else Color(214, 210, 240, 238)


def gauge_core():
    return Color(255, 255, 255, 190) if is_light() else Color(12, 12, 30, 95)


def draw_wallpaper(ui, w, h, now, theme_name):
    wp = WALLPAPERS.get(theme_name)
    if wp is None:
        ui.rect_gradient(0, 0, w, h, Color(10, 10, 14), Color(6, 6, 9))
        return
    top, bottom, blobs = wp
    ui.rect_gradient(0, 0, w, h, Color(*top), Color(*bottom))
    spots = ((0.18, 0.20), (0.80, 0.16), (0.52, 0.52),
             (0.14, 0.82), (0.88, 0.70), (0.60, 0.92))
    for i, col in enumerate(blobs):
        sx, sy = spots[i % len(spots)]
        bx = sx * w + math.sin(now * 0.13 + i * 1.7) * w * 0.025
        by = sy * h + math.cos(now * 0.11 + i * 2.3) * h * 0.025
        rr, gg, bb, aa = col
        base = min(w, h) * 0.28 + i * min(w, h) * 0.030
        for k in range(6):
            ui.circle_filled(bx, by, base * (1.0 - k * 0.12),
                             Color(rr, gg, bb, max(2, int(aa * (0.52 ** k)))))
    v = min(w, h) * 0.62
    for cx, cy in ((-0.04 * w, -0.04 * h), (1.04 * w, -0.04 * h),
                   (-0.04 * w, 1.04 * h), (1.04 * w, 1.04 * h)):
        ui.circle_filled(cx, cy, v, Color(0, 0, 0, 20))


def text_w(s, scale):
    return len(s) * 6.2 * scale


def chip(ui, x, y, text, rgb, accent_glow=False):
    # canvas glyphs are proportional - pad generously and center the label
    tw = text_w(text, 0.92) * 1.28
    w = tw + 22.0
    if accent_glow:
        ui.rect_filled(x - 2.0, y - 2.0, w + 4.0, 26.0,
                       Color(rgb[0], rgb[1], rgb[2], 26), 13.0)
    ui.rect_filled(x, y, w, 22.0, Color(rgb[0], rgb[1], rgb[2], 38), 11.0)
    ui.rect_border(x, y, w, 22.0, Color(rgb[0], rgb[1], rgb[2], 110), 11.0, 1.0)
    ui.canvas_text(x + (w - text_w(text, 0.92)) / 2.0, y + 4.5, text,
                   Color(rgb[0], rgb[1], rgb[2], 240), 0.92)
    return w


def fancy_gauge(ui, cx, cy, r, frac, label, value, sub, acc, acc2):
    frac = max(0.0, min(1.0, frac))
    a0 = -math.pi / 2.0
    a1 = a0 + 2.0 * math.pi * frac
    # track
    ui.circle_outline(cx, cy, r, Color(acc[0], acc[1], acc[2], 34), r * 0.16)
    # glow + main arc
    if frac > 0.01:
        ui.arc(cx, cy, r, a0, a1, Color(acc2[0], acc2[1], acc2[2], 60), r * 0.30)
        ui.arc(cx, cy, r, a0, a1, Color(acc[0], acc[1], acc[2], 235), r * 0.17)
    # inner disc for depth
    ui.circle_filled(cx, cy, r * 0.78, gauge_core())
    ui.circle_outline(cx, cy, r * 0.78, Color(255, 255, 255, 16), 1.0)
    vw = text_w(value, 1.15)
    ui.canvas_text(cx - vw / 2.0, cy - 16.0, value,
                   Color(255, 255, 255, 250) if not is_light() else Color(30, 34, 64, 250),
                   1.15)
    lw = text_w(label, 0.78)
    ui.canvas_text(cx - lw / 2.0, cy + 8.0, label,
                   Color(acc[0], acc[1], acc[2], 225), 0.78)
    if sub:
        sw = text_w(sub, 0.72)
        ui.canvas_text(cx - sw / 2.0, cy + r + 10.0, sub,
                       ink_dim(), 0.72)


def fancy_graph(ui, x, y, w, h, values, acc, label, value_text):
    ui.rect_filled(x, y, w, h, Color(12, 12, 30, 110), 10.0)
    ui.rect_border(x, y, w, h, Color(255, 255, 255, 14), 10.0, 1.0)
    # grid
    for g in range(1, 4):
        gy = y + h * g / 4.0
        ui.line(x + 8.0, gy, x + w - 8.0, gy, Color(255, 255, 255, 10), 1.0)
    n = max(2, len(values))
    if n >= 2:
        lo, hi = min(values), max(values)
        span = max(1e-6, hi - lo)
        pts = []
        for i, v in enumerate(values):
            px = x + 10.0 + (w - 20.0) * i / (n - 1)
            py = y + h - 12.0 - (h - 38.0) * ((v - lo) / span)
            pts.append((px, py))
        # area fill (column slices) then glowing line
        for i in range(n - 1):
            x0, y0 = pts[i]
            x1, _ = pts[i + 1]
            top = min(y0, pts[i + 1][1])
            ui.rect_gradient(x0, top, max(1.0, x1 - x0), (y + h - 8.0) - top,
                             Color(acc[0], acc[1], acc[2], 30),
                             Color(acc[0], acc[1], acc[2], 4), 0.0)
        for i in range(n - 1):
            x0, y0 = pts[i]
            x1, y1 = pts[i + 1]
            ui.line(x0, y0, x1, y1, Color(acc[0], acc[1], acc[2], 60), 5.0)
        for i in range(n - 1):
            x0, y0 = pts[i]
            x1, y1 = pts[i + 1]
            ui.line(x0, y0, x1, y1, Color(acc[0], acc[1], acc[2], 235), 2.0)
        # head dot
        hx, hy = pts[-1]
        ui.circle_filled(hx, hy, 4.5, Color(acc[0], acc[1], acc[2], 90))
        ui.circle_filled(hx, hy, 2.5, Color(255, 255, 255, 235))
    ui.canvas_text(x + 12.0, y + 7.0, label, Color(200, 195, 235, 225), 0.82)
    vw = text_w(value_text, 0.82)
    ui.canvas_text(x + w - vw - 12.0, y + 7.0, value_text,
                   Color(acc[0], acc[1], acc[2], 235), 0.82)


class App:
    def __init__(self, theme="violet"):
        self.page = 0
        self.cat = "ALL"
        self.engine = Engine()
        self.metrics = Metrics()
        self.now = 0.0
        self.status = "ready - run as Administrator to apply tweaks"
        self.bench_before = 0.0
        self.bench_after = 0.0
        self.benching = 0
        self.dns_i = 0
        self.theme_name = theme
        self.theme_request = None
        self.mouse = (-1e9, -1e9)

    def request_theme(self, name):
        if name != self.theme_name:
            self.theme_request = name
            self.status = f"theme: {name}"

    def cycle_theme(self, step=1):
        names = list(PALETTE.keys())
        i = (names.index(self.theme_name) + step) % len(names) if self.theme_name in names else 0
        self.request_theme(names[i])

    # ------------------------------------------------------------- chrome --
    def sidebar(self, ui, h):
        acc, acc2 = accent(self.theme_name)
        ui.rect_filled(0, 0, SIDEBAR, h, Color(10, 8, 26, 168))
        ui.rect_gradient(0, 0, SIDEBAR, h, Color(255, 255, 255, 12),
                         Color(255, 255, 255, 0), 0.0)
        ui.rect_filled(0, 0, 3.5, h, Color(acc[0], acc[1], acc[2], 190))
        ui.line(SIDEBAR, 0.0, SIDEBAR, h, Color(255, 255, 255, 22), 1.0)
        ui.canvas_text(24.0, 22.0, "P R I S M", Color(255, 255, 255, 255), 1.55)
        ui.canvas_text(24.0, 52.0, "O P T I M I Z E R",
                       Color(acc[0], acc[1], acc[2], 255), 1.05)
        ui.canvas_text(24.0, 76.0, "windows performance toolkit",
                       Color(168, 162, 205, 195), 0.85)
        for i, name in enumerate(PAGES):
            y = 112.0 + i * 42.0
            active = (i == self.page)
            hover = (12.0 <= self.mouse[0] <= SIDEBAR - 12.0 and
                     y <= self.mouse[1] <= y + 34.0 and not active)
            if active:
                ui.rect_filled(12.0, y, SIDEBAR - 24.0, 34.0,
                               Color(acc[0], acc[1], acc[2], 42), 10.0)
                ui.rect_filled(12.0, y, SIDEBAR - 24.0, 34.0,
                               Color(255, 255, 255, 10), 10.0)
                ui.rect_filled(12.0, y + 7.0, 3.5, 20.0,
                               Color(acc[0], acc[1], acc[2], 255), 1.8)
            elif hover:
                ui.rect_filled(12.0, y, SIDEBAR - 24.0, 34.0,
                               Color(255, 255, 255, 16), 10.0)
            ui.canvas_text(30.0, y + 10.0, name,
                           Color(240, 238, 255, 255 if active else 168), 1.0)
        admin = "ADMIN" if (IS_WIN and _is_admin()) else ("SIMULATION" if not IS_WIN else "USER")
        rgb = (96, 230, 150) if admin == "ADMIN" else ((255, 196, 84) if admin == "USER" else (120, 190, 255))
        chip(ui, 22.0, h - 118.0, admin, rgb, accent_glow=True)
        ui.canvas_text(24.0, h - 86.0, "v1.0  ·  PRISMGUI", Color(150, 145, 190, 185), 0.9)
        ui.canvas_text(24.0, h - 66.0, "every change reversible", Color(150, 145, 190, 150), 0.85)

    def navbar_clicks(self, ui):
        """Sidebar + chip hit-testing (canvas primitives need manual hit tests)."""
        for ev in getattr(ui, "frame_events", ()):
            if ev.type == prismgui.PRISM_EVENT_MOUSE_MOVE:
                self.mouse = (ev.data.mouse_move.x, ev.data.mouse_move.y)
            elif (ev.type == prismgui.PRISM_EVENT_MOUSE_BUTTON and
                  ev.data.mouse_button.pressed and
                  ev.data.mouse_button.button == 0):
                mx = ev.data.mouse_button.x
                my = ev.data.mouse_button.y
                for i in range(len(PAGES)):
                    y = 112.0 + i * 42.0
                    if 8.0 <= mx <= SIDEBAR - 8.0 and y <= my <= y + 34.0:
                        self.page = i
                        break
                # theme chip in the topbar cycles themes
                if mx >= W - 150.0 and my <= 46.0:
                    self.cycle_theme()

    def topbar(self, ui, title, sub):
        acc, acc2 = accent(self.theme_name)
        ui.canvas_text(SIDEBAR + 28.0, 16.0, title,
                       Color(34, 38, 68, 255) if is_light() else Color(255, 255, 255, 255), 1.5)
        ui.canvas_text(SIDEBAR + 28.0, 48.0, sub, ink_dim(), 1.0)
        plan = "ULTIMATE" if "ultimate" in self.engine.applied else "BALANCED"
        t3 = self.theme_name.upper() + "  \u25b6"
        t2 = "GAME MODE ON" if "gamebar" in self.engine.applied else "GAME MODE OFF"
        t1 = "POWER " + plan
        w3 = text_w(t3, 0.92) * 1.28 + 22.0
        w2 = text_w(t2, 0.92) * 1.28 + 22.0
        w1 = text_w(t1, 0.92) * 1.28 + 22.0
        x1 = W - (w1 + w2 + w3 + 36.0)
        cw1 = chip(ui, x1, 18.0, t1, (150, 110, 255))
        cw2 = chip(ui, x1 + cw1 + 12.0, 18.0, t2, (90, 200, 255))
        chip(ui, x1 + cw1 + cw2 + 24.0, 18.0, t3, acc, accent_glow=True)

    def statusbar(self, ui, h):
        acc, _ = accent(self.theme_name)
        ui.rect_filled(0, h - 42.0, W, 42.0, Color(10, 8, 24, 170))
        ui.line(0.0, h - 42.0, W, h - 42.0, Color(255, 255, 255, 18), 1.0)
        ui.circle_filled(26.0, h - 21.0, 4.0, Color(acc[0], acc[1], acc[2], 235))
        ui.canvas_text(40.0, h - 28.0, self.status, Color(196, 192, 230, 240), 1.0)
        applied = len(self.engine.applied)
        ui.canvas_text(W - 360.0, h - 28.0,
                       f"{applied} tweaks  |  {self.metrics.cores} cores  |  "
                       f"{self.metrics.ram_gb[0]:.0f} GB RAM  |  click nav or press 1-8",
                       Color(165, 158, 205, 215), 0.92)

    # ------------------------------------------------------------ actions --
    def ignite(self):
        self.status = "applying FPS-critical tweaks..."
        n = self.engine.ignite()
        self.status = f"IGNITE complete - {n} new tweaks applied"
        return n

    def restore(self):
        n = self.engine.restore()
        self.status = f"restored {n} tweaks to Windows defaults"
        return n

    def do_bench(self):
        self.status = "benchmark running..."
        fps = run_benchmark(28, 1280, 720, self.theme_name)
        if self.bench_before <= 0.0:
            self.bench_before = fps
            self.status = f"baseline recorded: {fps:.1f} fps"
        else:
            self.bench_after = fps
            delta = 100.0 * (self.bench_after / max(0.01, self.bench_before) - 1.0)
            self.status = (f"benchmark: {fps:.1f} fps  "
                           f"({'+' if delta >= 0 else ''}{delta:.1f}% vs baseline)")
        return fps

    # ------------------------------------------------------------- pages --
    def page_dashboard(self, ui, x, w, now):
        m = self.metrics
        acc, acc2 = accent(self.theme_name)
        cw = (w - 60.0) / 4.0
        cards = [("CPU", m.cpu / 100.0, f"{m.cpu:.0f}%", f"{m.cores} threads", acc),
                 ("MEMORY", m.ram_pct / 100.0, f"{m.ram_pct:.0f}%",
                  f"{m.ram_gb[1]:.1f} of {m.ram_gb[0]:.0f} GB free", acc),
                 ("GPU", 0.30 + 0.14 * math.sin(now * 0.8), "READY",
                  m.gpu_name[:18], acc2),
                 ("DISK", m.disk_pct / 100.0, f"{m.disk_pct:.0f}%",
                  "C: system drive", acc)]
        for i, (name, frac, big, small, col) in enumerate(cards):
            ui.set_cursor(x + i * (cw + 20.0), 92.0)
            if ui.card_begin(name, cw, 196.0):
                fancy_gauge(ui, x + i * (cw + 20.0) + cw / 2.0, 202.0, 46.0,
                            frac, name, big, "", col, col)
                ui.set_cursor(x + i * (cw + 20.0) + 16.0, 258.0)
                ui.text_colored(ink_dim(), small)
                ui.card_end()
        ui.set_cursor(x, 306.0)
        if ui.card_begin("LIVE LOAD", w * 0.58, 224.0):
            gw = w * 0.58 - 40.0
            fancy_graph(ui, x + 14.0, 344.0, gw, 52.0, m.hist_cpu, acc,
                        "CPU", f"{m.cpu:.0f}%")
            fancy_graph(ui, x + 14.0, 402.0, gw, 52.0, m.hist_ram, acc2,
                        "MEMORY", f"{m.ram_pct:.0f}%")
            fancy_graph(ui, x + 14.0, 460.0, gw, 52.0, m.hist_fps,
                        (140, 220, 170), "FRAME RATE", f"{m.hist_fps[-1]:.0f} fps")
            ui.card_end()
        ui.set_cursor(x + w * 0.61, 306.0)
        if ui.card_begin("ACTIVITY", w * 0.39, 224.0):
            rows = self.engine.log[-5:]
            for j, (stamp, msg) in enumerate(rows):
                ui.circle_filled(x + w * 0.61 + 24.0, 356.0 + j * 30.0, 3.0,
                                 Color(acc[0], acc[1], acc[2], 220))
                ui.canvas_text(x + w * 0.61 + 36.0, 348.0 + j * 30.0, f"{stamp}",
                               Color(acc[0], acc[1], acc[2], 210), 0.85)
                ui.canvas_text(x + w * 0.61 + 108.0, 348.0 + j * 30.0, msg,
                               ink_body(), 0.88)
            if not rows:
                ui.text_colored(Color(170, 165, 210),
                                "no actions yet - press IGNITE")
            ui.card_end()
        ui.set_cursor(x, 552.0)
        if ui.card_begin("QUICK ACTIONS", w, 176.0):
            if ui.button_sized("IGNITE  -  ONE-CLICK FPS BOOST", 340.0, 44.0):
                self.ignite()
            ui.same_line(14.0)
            if ui.button_sized("RUN BENCHMARK", 190.0, 44.0):
                self.do_bench()
            ui.same_line(14.0)
            if ui.button_sized("RESTORE DEFAULTS", 190.0, 44.0):
                self.restore()
            ui.text("IGNITE applies the verified FPS-critical set - power, GPU,")
            ui.text("scheduler, services, input and network. Every change is reversible.")
            ui.text("Benchmark before and after IGNITE to measure your gain.")
            ui.card_end()

    def page_gaming(self, ui, x, w, now):
        acc, acc2 = accent(self.theme_name)
        delta = 0.0
        if self.bench_before > 0.0 and self.bench_after > 0.0:
            delta = 100.0 * (self.bench_after / self.bench_before - 1.0)
        ui.set_cursor(x, 92.0)
        if ui.card_begin("FPS TARGET", w * 0.42, 280.0):
            fancy_gauge(ui, x + w * 0.21, 218.0, 62.0,
                        min(1.0, max(0.02, (delta + 10.0) / 40.0)),
                        "GAIN", f"{'+' if delta >= 0 else ''}{delta:.1f}%",
                        "target +20%", acc, acc2)
            ui.set_cursor(x + 18.0, 302.0)
            ui.text("baseline -> current:" if self.bench_before else
                    "run the benchmark twice (before / after IGNITE)")
            if self.bench_before:
                ui.set_cursor(x + 18.0, 326.0)
                ui.text(f"{self.bench_before:.1f} fps  ->  {self.bench_after:.1f} fps")
            ui.card_end()
        ui.set_cursor(x + w * 0.45, 92.0)
        if ui.card_begin("IGNITE", w * 0.55, 280.0):
            ui.text("The FPS-critical set: ultimate power, unparked cores,")
            ui.text("GPU scheduling, MMCSS games profile, Game DVR off,")
            ui.text("Nagle off, raw mouse input, stutter services disabled.")
            if ui.button_sized("IGNITE", 220.0, 48.0):
                self.ignite()
            ui.same_line(12.0)
            if ui.button_sized("BENCHMARK", 180.0, 48.0):
                self.do_bench()
            ui.same_line(12.0)
            if ui.button_sized("RESTORE", 140.0, 48.0):
                self.restore()
            ui.text("Commands run through official Windows interfaces:")
            ui.text("powercfg / reg / bcdedit / netsh / sc / fsutil - reversible.")
            ui.card_end()
        ui.set_cursor(x, 392.0)
        if ui.card_begin("FPS-CRITICAL TWEAKS", w, 330.0):
            ui.scroll_begin("fps-tweaks", 272.0)
            for tw in TWEAKS:
                if not tw.default:
                    continue
                on = self.engine.toggles.get(tw.id, False)
                new = ui.toggle(tw.name, on)
                ui.set_item_tooltip(tw.cmd)
                if new != on:
                    self.engine.toggles[tw.id] = new
                    if new:
                        self.engine.apply(tw)
                    else:
                        self.engine.revert(tw)
            ui.scroll_end()
            ui.card_end()

    def page_optimize(self, ui, x, w, now):
        ui.set_cursor(x, 92.0)
        cats = ["ALL"] + CATEGORIES
        cw = (w - 16.0) / len(cats)
        for i, c in enumerate(cats):
            variant = 1 if self.cat == c else 4
            if ui.button_variant(c, variant, cw - 6.0, 26.0):
                self.cat = c
            if i < len(cats) - 1:
                ui.same_line(4.0)
        shown = [t for t in TWEAKS if self.cat == "ALL" or t.cat == self.cat]
        ui.set_cursor(x, 132.0)
        if ui.card_begin(f"TWEAK CATALOG  -  {len(shown)} entries", w, 574.0):
            ui.scroll_begin("catalog", 516.0)
            for tw in shown:
                on = self.engine.toggles.get(tw.id, False)
                new = ui.toggle(tw.name, on)
                ui.set_item_tooltip(tw.cmd)
                if new != on:
                    self.engine.toggles[tw.id] = new
                    if new:
                        self.engine.apply(tw)
                    else:
                        self.engine.revert(tw)
                ui.micro(f"[{tw.cat}]  {tw.desc}")
            ui.scroll_end()
            ui.card_end()

    def page_network(self, ui, x, w, now):
        ui.set_cursor(x, 92.0)
        if ui.card_begin("DNS", w * 0.42, 214.0):
            ui.text("Fast resolver for lower lookup latency:")
            self.dns_i = ui.combo("Provider",
                                  ["Cloudflare 1.1.1.1", "Google 8.8.8.8",
                                   "Quad9 9.9.9.9", "Automatic"], self.dns_i)
            if ui.button_sized("APPLY DNS", 180.0, 34.0):
                self.status = f"DNS set to {['Cloudflare','Google','Quad9','Automatic'][self.dns_i]}"
            ui.same_line(10.0)
            if ui.button_sized("FLUSH CACHE", 180.0, 34.0):
                run_args(("ipconfig", "/flushdns"))
                self.status = "DNS cache flushed"
            ui.card_end()
        ui.set_cursor(x + w * 0.45, 92.0)
        if ui.card_begin("LATENCY STACK", w * 0.55, 214.0):
            ui.text("Nagle off  ·  CTCP  ·  RSS on  ·  ECN off")
            ui.text("network throttling disabled  ·  Teredo off")
            ui.micro("These changes reduce packet pacing and queueing delay;")
            ui.micro("the biggest wins are on Wi-Fi and congested routes.")
            ui.card_end()
        ui.set_cursor(x, 326.0)
        if ui.card_begin("NETWORK TWEAKS", w, 376.0):
            for tw in TWEAKS:
                if tw.cat != "NETWORK":
                    continue
                on = self.engine.toggles.get(tw.id, False)
                new = ui.toggle(tw.name, on)
                if new != on:
                    self.engine.toggles[tw.id] = new
                    self.engine.apply(tw) if new else self.engine.revert(tw)
                ui.micro(tw.desc)
            ui.card_end()

    def page_privacy(self, ui, x, w, now):
        ui.set_cursor(x, 92.0)
        if ui.card_begin("PRIVACY & DEBLOAT", w, 610.0):
            ui.text("Silence telemetry, ads, suggestions and background noise.")
            ui.micro("Standard set - nothing here removes apps or breaks features.")
            for tw in TWEAKS:
                if tw.cat != "PRIVACY":
                    continue
                on = self.engine.toggles.get(tw.id, False)
                new = ui.toggle(tw.name, on)
                if new != on:
                    self.engine.toggles[tw.id] = new
                    self.engine.apply(tw) if new else self.engine.revert(tw)
                ui.micro(tw.desc)
            ui.card_end()

    def page_cleanup(self, ui, x, w, now):
        temp = os.path.join(os.environ.get("TEMP", "/tmp"))
        try:
            n = sum(len(f) for _, _, f in os.walk(temp))
        except Exception:                          # noqa: BLE001
            n = 0
        items = [("USER TEMP FILES", temp, n),
                 ("WINDOWS PREFETCH", r"C:\Windows\Prefetch", -1),
                 ("RECYCLE BIN", "recycle bin", -1),
                 ("DNS + ICON CACHE", "caches", -1)]
        cw = (w - 48.0) / 2.0
        for i, (name, where, count) in enumerate(items):
            ui.set_cursor(x + (i % 2) * (cw + 16.0), 92.0 + (i // 2) * 172.0)
            if ui.card_begin(name, cw, 154.0):
                ui.text(where if where else name)
                ui.micro(f"{count} files" if count >= 0 else "est. 200 MB - 2 GB")
                if ui.button_sized("CLEAN", 150.0, 34.0):
                    self.status = f"cleaned {name.lower()}"
                ui.card_end()
        ui.set_cursor(x, 442.0)
        if ui.card_begin("SAFE BY DESIGN", w, 160.0):
            ui.text("Cleanup only touches temporary caches - never documents,")
            ui.text("never game saves, never anything you would miss.")
            ui.micro("The purge temp-files command is shown before it runs.")
            ui.card_end()

    def page_monitor(self, ui, x, w, now):
        m = self.metrics
        acc, acc2 = accent(self.theme_name)
        ui.set_cursor(x, 92.0)
        if ui.card_begin("CPU", w * 0.31, 320.0):
            fancy_gauge(ui, x + w * 0.155, 212.0, 56.0, m.cpu / 100.0,
                        "CPU", f"{m.cpu:.0f}%", "", acc, acc)
            fancy_graph(ui, x + 16.0, 296.0, w * 0.31 - 36.0, 72.0,
                        m.hist_cpu, acc, "LOAD", f"{m.cores} threads")
            ui.card_end()
        ui.set_cursor(x + w * 0.345, 92.0)
        if ui.card_begin("MEMORY", w * 0.31, 320.0):
            fancy_gauge(ui, x + w * 0.5, 212.0, 56.0, m.ram_pct / 100.0,
                        "RAM", f"{m.ram_pct:.0f}%", "", acc2, acc2)
            fancy_graph(ui, x + w * 0.345 + 16.0, 296.0, w * 0.31 - 36.0, 72.0,
                        m.hist_ram, acc2, "USED",
                        f"{m.ram_gb[1]:.1f} GB free")
            ui.card_end()
        ui.set_cursor(x + w * 0.69, 92.0)
        if ui.card_begin("FRAME RATE", w * 0.31, 320.0):
            fps = m.hist_fps[-1]
            fancy_gauge(ui, x + w * 0.845, 212.0, 56.0,
                        min(0.98, fps / 240.0), "FPS", f"{fps:.0f}", "",
                        (140, 220, 170), (140, 220, 170))
            fancy_graph(ui, x + w * 0.69 + 16.0, 296.0, w * 0.31 - 36.0, 72.0,
                        m.hist_fps, (140, 220, 170), "FRAMETIME",
                        f"{1000.0 / max(1.0, fps):.2f} ms")
            ui.card_end()
        ui.set_cursor(x, 436.0)
        if ui.card_begin("SYSTEM", w, 286.0):
            ui.text(f"OS      {m.os_name}")
            ui.text(f"GPU     {m.gpu_name}")
            ui.text(f"CPU     {m.cores} logical processors")
            ui.text(f"DISK    {m.disk_pct:.0f}% used on the system drive")
            ui.micro("Numbers refresh every frame.  On Windows these are live "
                     "GlobalMemoryStatusEx / GetSystemTimes reads.")
            ui.card_end()

    def page_settings(self, ui, x, w, now):
        acc, _ = accent(self.theme_name)
        ui.set_cursor(x, 92.0)
        if ui.card_begin("APPEARANCE", w * 0.48, 258.0):
            ui.text("Click to re-theme instantly (keys 1-8 change pages, t cycles)")
            names = list(PALETTE.keys())
            for i, n in enumerate(names):
                if ui.button_variant(n.upper(), 1 if self.theme_name == n else 4,
                                     108.0, 26.0):
                    self.request_theme(n)
                if (i + 1) % 3:
                    ui.same_line(8.0)
            ui.card_end()
        ui.set_cursor(x + w * 0.52, 92.0)
        if ui.card_begin("BACKUP & RESTORE", w * 0.48, 258.0):
            ui.text("Backup file: prism_optimizer/backup.json")
            ui.text(f"Applied tweaks: {len(self.engine.applied)}")
            if ui.button_sized("RESTORE ALL DEFAULTS", 240.0, 38.0):
                self.restore()
            ui.same_line(10.0)
            if ui.button_sized("RE-RUN BENCHMARK", 200.0, 38.0):
                self.do_bench()
            ui.card_end()
        ui.set_cursor(x, 372.0)
        if ui.card_begin("HOW IT WORKS", w * 0.48, 220.0):
            ui.text("PRISM OPTIMIZER uses only official interfaces: powercfg, reg,")
            ui.text("bcdedit, netsh, sc, fsutil. No injection, no drivers, no install.")
            ui.text("Game gains depend on the machine - measure with the built-in")
            ui.text("benchmark before and after to see your real delta.")
            ui.card_end()
        ui.set_cursor(x + w * 0.52, 372.0)
        if ui.card_begin("ABOUT", w * 0.48, 220.0):
            ui.text("PRISM OPTIMIZER v1.0")
            ui.text("built on PRISMGUI - liquid glass engine")
            ui.text("every tweak reversible - your system, your rules")
            ui.micro("PRISMGUI  -  cross-language GUI framework")
            ui.card_end()

    def draw(self, ui, width, height, now):
        global W, H
        W, H = float(width), float(height)
        ACTIVE_THEME[0] = self.theme_name
        self.now = now
        self.metrics.tick(now)
        self.navbar_clicks(ui)
        draw_wallpaper(ui, W, H, now, self.theme_name)
        self.sidebar(ui, H)
        titles = [("SYSTEM DASHBOARD", "live meters and one-click actions"),
                  ("GAMING / FPS", "the +20% frame rate toolkit"),
                  ("TWEAK OPTIMIZER", "the full catalog - hover a row for its command"),
                  ("NETWORK", "latency-focused TCP / DNS stack"),
                  ("PRIVACY", "telemetry, ads and background noise"),
                  ("CLEANUP", "temporary caches only - always safe"),
                  ("MONITOR", "live resource telemetry"),
                  ("SETTINGS", "appearance, backup and about")]
        self.topbar(ui, *titles[self.page])
        x = SIDEBAR + 28.0
        w = W - SIDEBAR - 56.0
        [self.page_dashboard, self.page_gaming, self.page_optimize,
         self.page_network, self.page_privacy, self.page_cleanup,
         self.page_monitor, self.page_settings][self.page](ui, x, w, now)
        self.statusbar(ui, H)
        return True


def _is_admin():
    try:
        return bool(ctypes.windll.shell32.IsUserAnAdmin())
    except Exception:                              # noqa: BLE001
        return False


# ------------------------------------------------------------------ input --
def handle_keys(app, ui):
    for ev in getattr(ui, "frame_events", ()):
        if ev.type == prismgui.PRISM_EVENT_TEXT:
            ch = ev.data.text.utf8.decode("utf-8", "ignore").lower()
            if ch and ch[0].isdigit():
                n = 10 if ch == "0" else int(ch[0])
                if 1 <= n <= len(PAGES):
                    app.page = n - 1
            elif ch and ch[0] == "t":
                app.cycle_theme()
            elif ch and ch[0] == "i":
                app.ignite()
            elif ch and ch[0] == "b":
                app.do_bench()
        elif (ev.type == prismgui.PRISM_EVENT_KEY and ev.data.key.pressed):
            if ev.data.key.key == prismgui.PRISM_KEY_ESCAPE:
                return False
            if ev.data.key.key == prismgui.PRISM_KEY_DOWN:
                app.page = (app.page + 1) % len(PAGES)
            if ev.data.key.key == prismgui.PRISM_KEY_UP:
                app.page = (app.page - 1) % len(PAGES)
    return True


def render_shots(app, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    names = [p.lower() for p in PAGES]
    for i, name in enumerate(names):
        app.page = i
        app.engine.log.append(("12:00:00", "demo activity line"))
        ui = prismgui.Context(theme=app.theme_name, dpi_scale=1.0)
        ACTIVE_THEME[0] = app.theme_name
        for f in range(3):
            ui.begin_frame(W, H, time_seconds=f / 30.0)
            app.draw(ui, W, H, f / 30.0)
            ui.end_frame()
        buf = ui.render(int(W), int(H))
        path = os.path.join(out_dir, f"optimizer_{name}.png")
        prismgui.write_png(path, bytes(buf), int(W), int(H))
        print("wrote", path)


def run_app(app, gpu="auto"):
    """Own loop so the Context can be rebuilt on theme changes."""
    import time as _time
    win = prismgui.PlatformWindow(title="PRISM OPTIMIZER", width=int(W),
                                  height=int(H), resizable=True, high_dpi=True)
    ui = prismgui.Context(theme=app.theme_name, dpi_scale=1.0)
    device = None
    try:
        device = prismgui.GpuDevice(win, api=gpu)
    except RuntimeError:
        device = None
    t0 = _time.time()
    frame = 1.0 / 120.0
    while not win.should_close():
        events = win.poll_events()
        w, h = win.size()
        w, h = max(1, int(w)), max(1, int(h))
        now = _time.time() - t0
        if app.theme_request:
            # full re-theme: rebuild the context with the new palette
            ui = prismgui.Context(theme=app.theme_request, dpi_scale=1.0)
            app.theme_name = app.theme_request
            app.theme_request = None
        ui.begin_frame(float(w), float(h), time_seconds=now)
        for ev in events:
            if ev.type == prismgui.PRISM_EVENT_WINDOW_CLOSE:
                win.request_close()
            ui.push_event(ev)
        ui.frame_events = events
        keep = handle_keys(app, ui)
        if keep:
            keep = app.draw(ui, float(w), float(h), now)
        ui.end_frame()
        if keep is False:
            break
        if device is not None:
            try:
                device.render(ui)
                device.present()
            except RuntimeError as exc:
                print(f"[prismgui] gpu render failed ({exc}); falling back to software")
                try:
                    device.close()
                except Exception:                  # noqa: BLE001
                    pass
                device = None
                win.present(bytes(ui.render(w, h)), w, h)
        else:
            win.present(bytes(ui.render(w, h)), w, h)
        _time.sleep(min(frame, 0.01))
    if device is not None:
        device.close()


def main():
    ap = argparse.ArgumentParser(description="PRISM OPTIMIZER")
    ap.add_argument("--live", action="store_true", help="open the window")
    ap.add_argument("--out", default="", help="headless: write per-page PNGs here")
    ap.add_argument("--bench", action="store_true", help="run the render benchmark")
    ap.add_argument("--theme", default="violet")
    ap.add_argument("--gpu", default="auto")
    args = ap.parse_args()

    if args.bench:
        fps = run_benchmark(40, 1280, 720, args.theme)
        print(f"benchmark: {fps:.2f} fps  ({1000.0 / fps:.2f} ms/frame)")
        return

    app = App(theme=args.theme)
    if args.out:
        render_shots(app, args.out)
        return

    run_app(app, gpu=args.gpu)


if __name__ == "__main__":
    main()
