# Reads or sets the mute of Windows' default sound output, for dev runs driven from the Mac: the VM's sound comes
# out of the Mac's speakers, and a game or a screen reader in the VM must not talk over whoever is at the Mac.
#   volume.ps1            prints "muted" or "unmuted"
#   volume.ps1 mute | unmute
param([string]$Action = "")
Add-Type -TypeDefinition @"
using System; using System.Runtime.InteropServices;
[Guid("5CDF2C82-841E-4546-9722-0CF74078229A"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IAudioEndpointVolume {
  int f0(); int f1(); int f2(); int f3(); int f4(); int f5(); int f6(); int f7(); int f8(); int f9(); int f10();
  int SetMute([MarshalAs(UnmanagedType.Bool)] bool mute, ref Guid ctx);
  int GetMute([MarshalAs(UnmanagedType.Bool)] out bool mute);
}
[Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IMMDevice { int Activate(ref Guid iid, int ctx, IntPtr p, [MarshalAs(UnmanagedType.IUnknown)] out object o); }
[Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IMMDeviceEnumerator { int f0(); int GetDefaultAudioEndpoint(int flow, int role, out IMMDevice dev); }
[ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class MMDeviceEnumerator { }
public static class Vol {
  static IAudioEndpointVolume Get() {
    var e = (IMMDeviceEnumerator)(new MMDeviceEnumerator()); IMMDevice d; e.GetDefaultAudioEndpoint(0, 1, out d);
    var iid = typeof(IAudioEndpointVolume).GUID; object o; d.Activate(ref iid, 23, IntPtr.Zero, out o); return (IAudioEndpointVolume)o;
  }
  public static bool Muted() { bool m; Get().GetMute(out m); return m; }
  public static void Set(bool m) { var g = Guid.Empty; Get().SetMute(m, ref g); }
}
"@
if ($Action -eq "mute") { [Vol]::Set($true) } elseif ($Action -eq "unmute") { [Vol]::Set($false) }
if ([Vol]::Muted()) { "muted" } else { "unmuted" }
