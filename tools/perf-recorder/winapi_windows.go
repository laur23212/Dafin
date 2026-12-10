//go:build windows

package main

// The few Win32 calls the recorder needs, through the standard syscall package only, so it builds
// with nothing but Go (GOOS=windows go build).

import (
	"runtime"
	"syscall"
	"unsafe"
)

var (
	user32   = syscall.NewLazyDLL("user32.dll")
	kernel32 = syscall.NewLazyDLL("kernel32.dll")
	shell32  = syscall.NewLazyDLL("shell32.dll")
	ole32    = syscall.NewLazyDLL("ole32.dll")

	procMessageBoxW          = user32.NewProc("MessageBoxW")
	procMessageBeep          = user32.NewProc("MessageBeep")
	procRegisterHotKey       = user32.NewProc("RegisterHotKey")
	procUnregisterHotKey     = user32.NewProc("UnregisterHotKey")
	procGetMessageW          = user32.NewProc("GetMessageW")
	procPostThreadMessageW   = user32.NewProc("PostThreadMessageW")
	procGetCurrentThreadId   = kernel32.NewProc("GetCurrentThreadId")
	procGlobalMemoryStatusEx = kernel32.NewProc("GlobalMemoryStatusEx")
	procK32GetProcessMemInfo = kernel32.NewProc("K32GetProcessMemoryInfo")
	procSHGetKnownFolderPath = shell32.NewProc("SHGetKnownFolderPath")
	procCoTaskMemFree        = ole32.NewProc("CoTaskMemFree")
)

const (
	mbOK              = 0x0
	mbOKCancel        = 0x1
	mbRetryCancel     = 0x5
	mbIconError       = 0x10
	mbIconWarning     = 0x30
	mbIconInformation = 0x40
	mbSetForeground   = 0x10000
	mbTopmost         = 0x40000
	idOK              = 1
	idRetry           = 4

	modAlt      = 0x1
	modControl  = 0x2
	modNoRepeat = 0x4000
	wmHotkey    = 0x0312
	wmQuit      = 0x0012

	processQueryLimitedInformation = 0x1000
	keyWow6464Key                  = 0x0100
)

func messageBox(text, caption string, flags uint32) int {
	t, _ := syscall.UTF16PtrFromString(text)
	c, _ := syscall.UTF16PtrFromString(caption)
	r, _, _ := procMessageBoxW.Call(0, uintptr(unsafe.Pointer(t)), uintptr(unsafe.Pointer(c)),
		uintptr(flags|mbSetForeground|mbTopmost))
	return int(r)
}

func beep() { procMessageBeep.Call(0) }

func utf16PtrToString(p *uint16) string {
	if p == nil {
		return ""
	}
	var chars []uint16
	for ptr := unsafe.Pointer(p); ; ptr = unsafe.Add(ptr, 2) {
		c := *(*uint16)(ptr)
		if c == 0 {
			break
		}
		chars = append(chars, c)
	}
	return syscall.UTF16ToString(chars)
}

// The user's desktop as Explorer shows it (OneDrive may have moved it), or "" when unknown.
func desktopFolder() string {
	// FOLDERID_Desktop {B4BFCC3A-DB2C-424C-B029-7FE99A87C641}
	id := syscall.GUID{Data1: 0xB4BFCC3A, Data2: 0xDB2C, Data3: 0x424C,
		Data4: [8]byte{0xB0, 0x29, 0x7F, 0xE9, 0x9A, 0x87, 0xC6, 0x41}}
	var path *uint16
	r, _, _ := procSHGetKnownFolderPath.Call(uintptr(unsafe.Pointer(&id)), 0, 0, uintptr(unsafe.Pointer(&path)))
	if r != 0 {
		return ""
	}
	defer procCoTaskMemFree.Call(uintptr(unsafe.Pointer(path)))
	return utf16PtrToString(path)
}

type memoryStatusEx struct {
	length               uint32
	memoryLoad           uint32
	totalPhys            uint64
	availPhys            uint64
	totalPageFile        uint64
	availPageFile        uint64
	totalVirtual         uint64
	availVirtual         uint64
	availExtendedVirtual uint64
}

func systemFreeMB() float64 {
	var status memoryStatusEx
	status.length = uint32(unsafe.Sizeof(status))
	r, _, _ := procGlobalMemoryStatusEx.Call(uintptr(unsafe.Pointer(&status)))
	if r == 0 {
		return 0
	}
	return float64(status.availPhys) / (1 << 20)
}

type processMemoryCounters struct {
	cb                         uint32
	pageFaultCount             uint32
	peakWorkingSetSize         uintptr
	workingSetSize             uintptr
	quotaPeakPagedPoolUsage    uintptr
	quotaPagedPoolUsage        uintptr
	quotaPeakNonPagedPoolUsage uintptr
	quotaNonPagedPoolUsage     uintptr
	pagefileUsage              uintptr // private committed bytes
	peakPagefileUsage          uintptr
}

// Working set, committed private bytes and CPU time (100 ns units) of one process.
func processUsage(pid uint32) (working, private uint64, cpu100ns uint64, ok bool) {
	h, err := syscall.OpenProcess(processQueryLimitedInformation, false, pid)
	if err != nil {
		return 0, 0, 0, false
	}
	defer syscall.CloseHandle(h)
	var counters processMemoryCounters
	counters.cb = uint32(unsafe.Sizeof(counters))
	if r, _, _ := procK32GetProcessMemInfo.Call(uintptr(h), uintptr(unsafe.Pointer(&counters)), uintptr(counters.cb)); r != 0 {
		working = uint64(counters.workingSetSize)
		private = uint64(counters.pagefileUsage)
	}
	var creation, exit, kernel, user syscall.Filetime
	if syscall.GetProcessTimes(h, &creation, &exit, &kernel, &user) == nil {
		cpu100ns = uint64(kernel.HighDateTime)<<32 | uint64(kernel.LowDateTime)
		cpu100ns += uint64(user.HighDateTime)<<32 | uint64(user.LowDateTime)
	}
	return working, private, cpu100ns, true
}

type processEntry struct {
	pid, parent uint32
	exe         string
}

func listProcesses() []processEntry {
	snap, err := syscall.CreateToolhelp32Snapshot(syscall.TH32CS_SNAPPROCESS, 0)
	if err != nil {
		return nil
	}
	defer syscall.CloseHandle(snap)
	var entry syscall.ProcessEntry32
	entry.Size = uint32(unsafe.Sizeof(entry))
	var out []processEntry
	for err = syscall.Process32First(snap, &entry); err == nil; err = syscall.Process32Next(snap, &entry) {
		out = append(out, processEntry{pid: entry.ProcessID, parent: entry.ParentProcessID,
			exe: syscall.UTF16ToString(entry.ExeFile[:])})
	}
	return out
}

func registryString(root syscall.Handle, path, name string) string {
	p, _ := syscall.UTF16PtrFromString(path)
	var key syscall.Handle
	if syscall.RegOpenKeyEx(root, p, 0, syscall.KEY_READ|keyWow6464Key, &key) != nil {
		return ""
	}
	defer syscall.RegCloseKey(key)
	n, _ := syscall.UTF16PtrFromString(name)
	var kind, size uint32
	if syscall.RegQueryValueEx(key, n, nil, &kind, nil, &size) != nil || size == 0 {
		return ""
	}
	buf := make([]uint16, size/2+1)
	if syscall.RegQueryValueEx(key, n, nil, &kind, (*byte)(unsafe.Pointer(&buf[0])), &size) != nil {
		return ""
	}
	switch kind {
	case syscall.REG_SZ, syscall.REG_EXPAND_SZ:
		return syscall.UTF16ToString(buf)
	case syscall.REG_DWORD:
		return uintToString(uint64(*(*uint32)(unsafe.Pointer(&buf[0]))))
	}
	return ""
}

func uintToString(v uint64) string {
	if v == 0 {
		return "0"
	}
	var digits [20]byte
	i := len(digits)
	for v > 0 {
		i--
		digits[i] = byte('0' + v%10)
		v /= 10
	}
	return string(digits[i:])
}

// Ctrl+Alt+M anywhere marks "slow right now". Runs a message loop on its own OS thread until
// stop() is called. Returns false (and no loop) when the shortcut is taken by another program.
func watchHotkey(onMark func()) (stop func(), ok bool) {
	started := make(chan uint32)
	failed := make(chan struct{})
	go func() {
		runtime.LockOSThread()
		defer runtime.UnlockOSThread()
		tid, _, _ := procGetCurrentThreadId.Call()
		if r, _, _ := procRegisterHotKey.Call(0, 1, modControl|modAlt|modNoRepeat, 'M'); r == 0 {
			close(failed)
			return
		}
		defer procUnregisterHotKey.Call(0, 1)
		started <- uint32(tid)
		var msg struct {
			hwnd    uintptr
			message uint32
			wParam  uintptr
			lParam  uintptr
			time    uint32
			ptX     int32
			ptY     int32
			private uint32
		}
		for {
			r, _, _ := procGetMessageW.Call(uintptr(unsafe.Pointer(&msg)), 0, 0, 0)
			if int32(r) <= 0 { // WM_QUIT or an error
				return
			}
			if msg.message == wmHotkey {
				onMark()
			}
		}
	}()
	select {
	case tid := <-started:
		return func() { procPostThreadMessageW.Call(uintptr(tid), wmQuit, 0, 0) }, true
	case <-failed:
		return func() {}, false
	}
}
