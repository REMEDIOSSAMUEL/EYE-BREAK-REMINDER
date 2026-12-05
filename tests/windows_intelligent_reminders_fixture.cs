using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public static class EbrReminderFixture
{
    private const uint FixtureMode = 0x8001;
    private const uint Close = 0x0010;
    private const int OverlappedWindow = 0x00CF0000;
    private const int Popup = unchecked((int)0x80000000);
    private const string FixtureClass = "EyeBreakReminder.Acceptance.ForeignWindow";
    private static readonly WindowProcedure WindowProc = Dispatch;
    private static readonly ManualResetEventSlim Created = new ManualResetEventSlim(false);
    private static Exception failure;
    private static IntPtr fixture;
    private static Thread thread;

    public enum Mode { Normal, Maximized, WindowedVideo, Fullscreen, Minimized, Hidden }

    [StructLayout(LayoutKind.Sequential)]
    public struct Rect { public int Left, Top, Right, Bottom; }

    [StructLayout(LayoutKind.Sequential)]
    private struct MonitorInfo
    {
        public int Size;
        public Rect Monitor, Work;
        public uint Flags;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct Message
    {
        public IntPtr Window;
        public uint Id;
        public UIntPtr WParam;
        public IntPtr LParam;
        public uint Time;
        public int X, Y;
        public uint Private;
    }

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct WindowClass
    {
        public int Size;
        public uint Style;
        public WindowProcedure Procedure;
        public int ClassExtra, WindowExtra;
        public IntPtr Instance, Icon, Cursor, Background;
        public string Menu, Name;
        public IntPtr SmallIcon;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct LastInput { public uint Size, Tick; }

    [StructLayout(LayoutKind.Sequential)]
    private struct Keyboard
    {
        public ushort Key, ScanCode;
        public uint Flags, Time;
        public UIntPtr ExtraInfo;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct Mouse
    {
        public int X, Y;
        public uint Data, Flags, Time;
        public UIntPtr ExtraInfo;
    }

    [StructLayout(LayoutKind.Explicit)]
    private struct InputData
    {
        [FieldOffset(0)] public Keyboard Keyboard;
        [FieldOffset(0)] public Mouse Mouse;
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct Input { public uint Type; public InputData Data; }

    [StructLayout(LayoutKind.Sequential)]
    private struct ThreadInfo
    {
        public uint Size, Flags;
        public IntPtr Active, Focus, Capture, MenuOwner, MoveSize, Caret;
        public Rect CaretBounds;
    }

    private delegate IntPtr WindowProcedure(IntPtr window, uint msg, IntPtr wParam, IntPtr lParam);
    private delegate bool WindowEnumeration(IntPtr window, IntPtr unused);

    // UIAutomationClient.h vtable prefixes. The managed UIA API does not expose the LegacyIAccessible property.
    [ComImport, Guid("30cbe57d-d9d0-452a-ab13-7ac5ac4825ee"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IUIAutomation
    {
        [PreserveSig] int CompareElements(IntPtr first, IntPtr second, out int same);
        [PreserveSig] int CompareRuntimeIds(IntPtr first, IntPtr second, out int same);
        [PreserveSig] int GetRootElement(out IntPtr element);
        [PreserveSig] int ElementFromHandle(IntPtr window, out IUIAutomationElement element);
    }

    [ComImport, Guid("d22108aa-8ac5-49a5-837b-37bbb3d7591e"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    private interface IUIAutomationElement
    {
        [PreserveSig] int SetFocus();
        [PreserveSig] int GetRuntimeId(out IntPtr id);
        [PreserveSig] int FindFirst(int scope, IntPtr condition, out IntPtr found);
        [PreserveSig] int FindAll(int scope, IntPtr condition, out IntPtr found);
        [PreserveSig] int FindFirstBuildCache(int scope, IntPtr condition, IntPtr cache, out IntPtr found);
        [PreserveSig] int FindAllBuildCache(int scope, IntPtr condition, IntPtr cache, out IntPtr found);
        [PreserveSig] int BuildUpdatedCache(IntPtr cache, out IntPtr updated);
        [PreserveSig] int GetCurrentPropertyValue(int property, [MarshalAs(UnmanagedType.Struct)] out object value);
    }

    [DllImport("kernel32.dll")] private static extern IntPtr GetModuleHandleW(IntPtr name);
    [DllImport("kernel32.dll")] private static extern uint GetCurrentThreadId();
    [DllImport("kernel32.dll")] private static extern uint GetTickCount();
    [DllImport("user32.dll", SetLastError = true)] private static extern ushort RegisterClassExW(ref WindowClass cls);
    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern IntPtr CreateWindowExW(uint exStyle, string cls, string title, int style,
        int x, int y, int width, int height, IntPtr parent, IntPtr menu, IntPtr instance, IntPtr data);
    [DllImport("user32.dll")] private static extern IntPtr DefWindowProcW(IntPtr window, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll")] private static extern int GetMessageW(out Message message, IntPtr window, uint min, uint max);
    [DllImport("user32.dll")] private static extern bool PeekMessageW(out Message message, IntPtr window, uint min, uint max, uint remove);
    [DllImport("user32.dll")] private static extern IntPtr DispatchMessageW(ref Message message);
    [DllImport("user32.dll")] private static extern bool DestroyWindow(IntPtr window);
    [DllImport("user32.dll")] private static extern void PostQuitMessage(int exitCode);
    [DllImport("user32.dll")] private static extern bool ShowWindow(IntPtr window, int command);
    [DllImport("user32.dll")] private static extern IntPtr SetWindowLongPtrW(IntPtr window, int index, IntPtr value);
    [DllImport("user32.dll")] private static extern IntPtr MonitorFromWindow(IntPtr window, uint flags);
    [DllImport("user32.dll")] private static extern bool GetMonitorInfoW(IntPtr monitor, ref MonitorInfo info);
    [DllImport("user32.dll")] private static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);
    [DllImport("user32.dll")] private static extern bool EnumWindows(WindowEnumeration callback, IntPtr data);
    [DllImport("user32.dll")] private static extern bool EnumChildWindows(IntPtr parent, WindowEnumeration callback, IntPtr data);
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr window, out uint processId);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern int GetClassNameW(IntPtr window, StringBuilder text, int capacity);
    [DllImport("user32.dll")] private static extern bool GetLastInputInfo(ref LastInput input);
    [DllImport("user32.dll", SetLastError = true)] private static extern uint SendInput(uint size, Input[] inputs, int elementSize);
    [DllImport("user32.dll")] private static extern bool AttachThreadInput(uint own, uint other, bool attach);
    [DllImport("user32.dll")] private static extern bool SetForegroundWindow(IntPtr window);
    [DllImport("user32.dll")] private static extern bool GetGUIThreadInfo(uint thread, ref ThreadInfo info);
    [DllImport("user32.dll")] private static extern IntPtr SetFocus(IntPtr window);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern IntPtr GetParent(IntPtr window);
    [DllImport("user32.dll")] private static extern IntPtr GetWindow(IntPtr window, uint command);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr window);
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr window);
    [DllImport("user32.dll")] public static extern bool IsZoomed(IntPtr window);
    [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr window);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rect rect);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr window);
    [DllImport("user32.dll")] public static extern int GetSystemMetrics(int index);
    [DllImport("user32.dll")] private static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr window, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern int GetGuiResources(IntPtr process, uint flags);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool PostMessageW(IntPtr window, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern uint RegisterWindowMessageW(string name);
    [DllImport("user32.dll", SetLastError = true)]
    private static extern bool SetWindowPos(IntPtr window, IntPtr after, int x, int y, int width, int height, uint flags);
    [DllImport("user32.dll", SetLastError = true)]
    private static extern IntPtr SendMessageTimeoutW(IntPtr window, uint msg, IntPtr wp, IntPtr lp, uint flags, uint timeout, out IntPtr result);

    public static void UsePhysicalCoordinates()
    {
        if (SetThreadDpiAwarenessContext(new IntPtr(-4)) == IntPtr.Zero)
            throw new Win32Exception();
        Message ignored;
        PeekMessageW(out ignored, IntPtr.Zero, 0, 0, 0); // AttachThreadInput requires both threads to have queues.
    }

    public static IntPtr Start()
    {
        thread = new Thread(CreateFixture) { IsBackground = true };
        thread.Start();
        if (!Created.Wait(TimeSpan.FromSeconds(10))) throw new TimeoutException("Fixture creation timed out.");
        if (failure != null) throw new InvalidOperationException("Could not create the native fixture.", failure);
        return fixture;
    }

    private static void CreateFixture()
    {
        try
        {
            UsePhysicalCoordinates();
            IntPtr instance = GetModuleHandleW(IntPtr.Zero);
            var cls = new WindowClass {
                Size = Marshal.SizeOf<WindowClass>(), Instance = instance, Name = FixtureClass,
                Procedure = WindowProc, Background = new IntPtr(6)
            };
            if (RegisterClassExW(ref cls) == 0) throw new Win32Exception();
            fixture = CreateWindowExW(0, FixtureClass, "Disposable Eye Break Reminder test fixture",
                OverlappedWindow, 40, 40, 480, 340, IntPtr.Zero, IntPtr.Zero, instance, IntPtr.Zero);
            if (fixture == IntPtr.Zero) throw new Win32Exception();
        }
        catch (Exception error)
        {
            failure = error;
        }
        finally
        {
            Created.Set();
        }
        if (failure != null) return;
        Message message;
        while (GetMessageW(out message, IntPtr.Zero, 0, 0) > 0) DispatchMessageW(ref message);
    }

    private static IntPtr Dispatch(IntPtr window, uint msg, IntPtr wp, IntPtr lp)
    {
        if (msg == FixtureMode) return new IntPtr(ApplyMode(window, (Mode)wp.ToInt32()) ? 1 : 0);
        if (msg == Close)
        {
            DestroyWindow(window);
            PostQuitMessage(0);
            return IntPtr.Zero;
        }
        return DefWindowProcW(window, msg, wp, lp);
    }

    private static bool ApplyMode(IntPtr window, Mode mode)
    {
        if (mode == Mode.Hidden || mode == Mode.Minimized)
        {
            ShowWindow(window, mode == Mode.Hidden ? 0 : 6);
            return true;
        }
        var info = new MonitorInfo { Size = Marshal.SizeOf<MonitorInfo>() };
        if (!GetMonitorInfoW(MonitorFromWindow(window, 2), ref info)) return false;
        ShowWindow(window, 9);
        int style = mode == Mode.Fullscreen || mode == Mode.WindowedVideo ? Popup : OverlappedWindow;
        SetWindowLongPtrW(window, -16, new IntPtr(style | 0x10000000));
        bool full = mode == Mode.Fullscreen;
        Rect bounds = full ? info.Monitor : info.Work;
        int margin = full ? 0 : 65;
        if (!SetWindowPos(window, IntPtr.Zero, bounds.Left + margin, bounds.Top + margin,
            bounds.Right - bounds.Left - margin * 2, bounds.Bottom - bounds.Top - margin * 2,
            0x0020 | 0x0040)) return false; // SWP_FRAMECHANGED | SWP_SHOWWINDOW
        if (mode == Mode.Maximized) ShowWindow(window, 3);
        return true;
    }

    public static void Present(Mode mode)
    {
        if (Send(fixture, FixtureMode, new IntPtr((int)mode), IntPtr.Zero) == IntPtr.Zero)
            throw new InvalidOperationException("The fixture did not apply " + mode);
    }

    public static void Stop()
    {
        if (fixture != IntPtr.Zero) PostMessageW(fixture, Close, IntPtr.Zero, IntPtr.Zero);
        if (thread != null) thread.Join(TimeSpan.FromSeconds(5));
    }

    public static bool Activate(IntPtr window)
    {
        if (SetForegroundWindow(window) || GetForegroundWindow() == window) return true;
        uint unused;
        uint current = GetCurrentThreadId();
        uint foreground = GetWindowThreadProcessId(GetForegroundWindow(), out unused);
        bool attached = foreground != 0 && current != foreground && AttachThreadInput(current, foreground, true);
        try { return SetForegroundWindow(window) || GetForegroundWindow() == window; }
        finally { if (attached) AttachThreadInput(current, foreground, false); }
    }

    public static bool Focus(IntPtr window)
    {
        uint unused;
        uint current = GetCurrentThreadId();
        uint target = GetWindowThreadProcessId(window, out unused);
        if (target == 0) return false;
        bool attached = current != target && AttachThreadInput(current, target, true);
        try {
            SetFocus(window);
            return Focused(window) == window;
        }
        finally { if (attached) AttachThreadInput(current, target, false); }
    }

    public static IntPtr Focused(IntPtr window)
    {
        uint unused;
        uint threadId = GetWindowThreadProcessId(window, out unused);
        var info = new ThreadInfo { Size = (uint)Marshal.SizeOf<ThreadInfo>() };
        return GetGUIThreadInfo(threadId, ref info) ? info.Focus : IntPtr.Zero;
    }

    public static IntPtr[] Windows(int processId, string cls)
    {
        var result = new List<IntPtr>();
        EnumWindows(delegate(IntPtr window, IntPtr data) {
            uint owner;
            GetWindowThreadProcessId(window, out owner);
            if (owner == (uint)processId && Class(window) == cls) result.Add(window);
            return true;
        }, IntPtr.Zero);
        return result.ToArray();
    }

    public static IntPtr[] Children(IntPtr parent)
    {
        var result = new List<IntPtr>();
        EnumChildWindows(parent, delegate(IntPtr window, IntPtr data) {
            result.Add(window);
            return true;
        }, IntPtr.Zero);
        return result.ToArray();
    }

    public static string Class(IntPtr window)
    {
        var name = new StringBuilder(256);
        GetClassNameW(window, name, name.Capacity);
        return name.ToString();
    }

    public static IntPtr PreviousSibling(IntPtr window) { return GetWindow(window, 3); }

    public static string AutomationStringProperty(IntPtr window, int property)
    {
        var cls = Type.GetTypeFromCLSID(new Guid("ff48dba4-60ef-4201-aa87-54103eef594e"));
        var automation = (IUIAutomation)Activator.CreateInstance(cls);
        IUIAutomationElement element = null;
        try {
            Marshal.ThrowExceptionForHR(automation.ElementFromHandle(window, out element));
            object value;
            Marshal.ThrowExceptionForHR(element.GetCurrentPropertyValue(property, out value));
            return value as string;
        }
        finally {
            if (element != null) Marshal.ReleaseComObject(element);
            Marshal.ReleaseComObject(automation);
        }
    }

    public static IntPtr Send(IntPtr window, uint msg, IntPtr wp, IntPtr lp)
    {
        IntPtr result;
        if (SendMessageTimeoutW(window, msg, wp, lp, 2, 3000, out result) == IntPtr.Zero)
            throw new Win32Exception(Marshal.GetLastWin32Error(), "Window did not respond to message " + msg);
        return result;
    }

    public static string Text(IntPtr window)
    {
        int length = Send(window, 0x000E, IntPtr.Zero, IntPtr.Zero).ToInt32();
        IntPtr data = Marshal.AllocHGlobal((length + 1) * sizeof(char));
        try {
            int copied = Send(window, 0x000D, new IntPtr(length + 1), data).ToInt32();
            return Marshal.PtrToStringUni(data, copied);
        }
        finally { Marshal.FreeHGlobal(data); }
    }

    public static uint IdleMilliseconds()
    {
        var sample = new LastInput { Size = (uint)Marshal.SizeOf<LastInput>() };
        if (!GetLastInputInfo(ref sample)) throw new Win32Exception();
        return unchecked(GetTickCount() - sample.Tick);
    }

    public static void PressKey(ushort key) { Inject(Key(key, false), Key(key, true)); }
    public static void PressShiftTab() { Inject(Key(0x10, false), Key(9, false), Key(9, true), Key(0x10, true)); }

    public static void ReplaceSelectedText(string text)
    {
        var inputs = new List<Input> { Key(0x11, false), Key(0x41, false), Key(0x41, true), Key(0x11, true) };
        foreach (char character in text)
        {
            inputs.Add(new Input { Type = 1, Data = new InputData { Keyboard = new Keyboard { ScanCode = character, Flags = 4 } } });
            inputs.Add(new Input { Type = 1, Data = new InputData { Keyboard = new Keyboard { ScanCode = character, Flags = 6 } } });
        }
        Inject(inputs.ToArray());
    }

    private static Input Key(ushort key, bool released)
    {
        return new Input { Type = 1, Data = new InputData { Keyboard = new Keyboard { Key = key, Flags = released ? 2U : 0U } } };
    }

    public static void MoveMouse() { Inject(new Input { Data = new InputData { Mouse = new Mouse { X = 4, Y = -4, Flags = 1 } } }); }

    public static void CenterMouse()
    {
        Rect bounds;
        if (!GetWindowRect(fixture, out bounds) ||
            !SetCursorPos((bounds.Left + bounds.Right) / 2, (bounds.Top + bounds.Bottom) / 2))
            throw new Win32Exception();
    }

    public static void ClickMouse()
    {
        Inject(new Input { Data = new InputData { Mouse = new Mouse { Flags = 2 } } },
               new Input { Data = new InputData { Mouse = new Mouse { Flags = 4 } } });
    }

    private static void Inject(params Input[] inputs)
    {
        if (SendInput((uint)inputs.Length, inputs, Marshal.SizeOf<Input>()) != (uint)inputs.Length)
            throw new Win32Exception(Marshal.GetLastWin32Error(), "Session input injection failed.");
    }
}
