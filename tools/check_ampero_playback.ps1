# Inspect Windows' Ampero One endpoint. Mute changes require an explicit capture-only switch.
param([switch]$Capture, [switch]$UnmuteCapture, [switch]$MuteCapture)
$ErrorActionPreference = 'Stop'
if ($UnmuteCapture -and $MuteCapture) { throw 'Choose only one capture mute action.' }
if (($UnmuteCapture -or $MuteCapture) -and -not $Capture) { throw 'Mute actions require -Capture.' }
$definition = @'
using System;
using System.Runtime.InteropServices;

public static class EndpointMuteProbe {
    [ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")]
    public class EnumeratorClass { }

    [ComImport, InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("A95664D2-9614-4F35-A746-DE8DB63617E6")]
    public interface IDeviceEnumerator {
        void EnumAudioEndpoints(int flow, uint stateMask, out IDeviceCollection devices);
        void GetDefaultAudioEndpoint(int flow, int role, out IDevice device);
        void GetDevice([MarshalAs(UnmanagedType.LPWStr)] string id, out IDevice device);
        void RegisterEndpointNotificationCallback(IntPtr callback);
        void UnregisterEndpointNotificationCallback(IntPtr callback);
    }

    [ComImport, InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("0BD7A1BE-7A1A-44DB-8397-CC5392387B5E")]
    public interface IDeviceCollection {
        void GetCount(out uint count);
        void Item(uint index, out IDevice device);
    }

    [ComImport, InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("D666063F-1587-4E43-81F1-B948E807363F")]
    public interface IDevice {
        void Activate(ref Guid iid, uint context, IntPtr parameters, [MarshalAs(UnmanagedType.IUnknown)] out object result);
        void OpenPropertyStore(uint access, out IPropertyStore store);
        void GetId(out IntPtr id);
        void GetState(out uint state);
    }

    [ComImport, InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("886D8EEB-8CF2-4446-8D02-CDBA1DBDCF99")]
    public interface IPropertyStore {
        void GetCount(out uint count);
        void GetAt(uint index, out PropertyKey key);
        void GetValue(ref PropertyKey key, out PropertyValue value);
        void SetValue(ref PropertyKey key, ref PropertyValue value);
        void Commit();
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct PropertyKey { public Guid Format; public uint Id; }

    [StructLayout(LayoutKind.Explicit, Size = 24)]
    public struct PropertyValue {
        [FieldOffset(0)] public ushort Type;
        [FieldOffset(8)] public IntPtr Text;
    }

    [ComImport, InterfaceType(ComInterfaceType.InterfaceIsIUnknown), Guid("5CDF2C82-841E-4546-9722-0CF74078229A")]
    public interface IEndpointVolume {
        void RegisterControlChangeNotify(IntPtr notify);
        void UnregisterControlChangeNotify(IntPtr notify);
        void GetChannelCount(out uint count);
        void SetMasterVolumeLevel(float level, ref Guid context);
        void SetMasterVolumeLevelScalar(float level, ref Guid context);
        void GetMasterVolumeLevel(out float level);
        void GetMasterVolumeLevelScalar(out float level);
        void SetChannelVolumeLevel(uint channel, float level, ref Guid context);
        void SetChannelVolumeLevelScalar(uint channel, float level, ref Guid context);
        void GetChannelVolumeLevel(uint channel, out float level);
        void GetChannelVolumeLevelScalar(uint channel, out float level);
        void SetMute([MarshalAs(UnmanagedType.Bool)] bool mute, ref Guid context);
        void GetMute([MarshalAs(UnmanagedType.Bool)] out bool mute);
    }

    [DllImport("ole32.dll")]
    public static extern int PropVariantClear(ref PropertyValue value);

    public static string Probe(bool capture, int setMute) {
        IDeviceEnumerator enumerator = (IDeviceEnumerator)new EnumeratorClass();
        IDeviceCollection devices;
        enumerator.EnumAudioEndpoints(capture ? 1 : 0, 1, out devices);
        uint count;
        devices.GetCount(out count);
        PropertyKey nameKey = new PropertyKey {
            Format = new Guid("a45c254e-df1c-4efd-8020-67d146a850e0"), Id = 14
        };
        for (uint index = 0; index < count; index++) {
            IDevice device;
            devices.Item(index, out device);
            IPropertyStore store;
            device.OpenPropertyStore(0, out store);
            PropertyValue value;
            store.GetValue(ref nameKey, out value);
            string name;
            try { name = Marshal.PtrToStringUni(value.Text); }
            finally { PropVariantClear(ref value); }
            if (name == null || !name.Contains("Ampero One")) continue;
            Guid iid = new Guid("5cdf2c82-841e-4546-9722-0cf74078229a");
            object volumeObject;
            device.Activate(ref iid, 23, IntPtr.Zero, out volumeObject);
            IEndpointVolume volume = (IEndpointVolume)volumeObject;
            if (setMute >= 0) {
                Guid context = Guid.Empty;
                volume.SetMute(setMute == 1, ref context);
            }
            bool mute;
            float level;
            volume.GetMute(out mute);
            volume.GetMasterVolumeLevelScalar(out level);
            return name + ": muted=" + mute + ", volume=" + level.ToString("F3");
        }
        throw new InvalidOperationException("Ampero One " + (capture ? "capture" : "render") + " endpoint not found");
    }
}
'@
if (-not ('EndpointMuteProbe' -as [type])) {
    Add-Type -TypeDefinition $definition
}
$setMute = if ($MuteCapture) { 1 } elseif ($UnmuteCapture) { 0 } else { -1 }
[EndpointMuteProbe]::Probe($Capture.IsPresent, $setMute)
