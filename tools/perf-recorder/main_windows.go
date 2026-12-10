//go:build windows

package main

// Dafin Perf Recorder: starts Dafin with its timing log on (DRIFT_PERF_LOG=1), samples the memory
// and CPU of Dafin and its worker processes every second, lets the user mark slow moments with
// Ctrl+Alt+M, and when Dafin closes puts everything in one zip on the desktop. See README.md.

import (
	"archive/zip"
	"bufio"
	"bytes"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"sort"
	"strings"
	"sync"
	"syscall"
	"time"
)

const recorderVersion = "1.0"
const caption = "Dafin Perf Recorder"

// The installer's AppIds (installer/windows/Drift.iss), release and nightly; Inno adds "_is1".
var installKeys = []string{
	`SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{873FEB4F-1F9C-446C-B88B-F39A64823BAA}_is1`,
	`SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{FAEDEE19-55F3-4445-999A-19E5511A7F75}_is1`,
}

func main() {
	dafin := findDafin()
	if dafin == "" {
		messageBox("Dafin was not found.\n\nDrag dafin.exe onto this file (or put this file in Dafin's folder) and try again.",
			caption, mbOK|mbIconWarning)
		return
	}
	for dafinRunning() {
		if messageBox("Dafin is already open.\n\nClose it (and save your work), then press Retry.",
			caption, mbRetryCancel|mbIconWarning) != idRetry {
			return
		}
	}
	intro := "Dafin will open with performance recording on.\n\n" +
		"1. Do what feels slow (open the project, scrub, play, edit, export...).\n" +
		"2. When something is slow right now, press Ctrl+Alt+M (you hear a beep).\n" +
		"3. Close Dafin when you are done.\n\n" +
		"The log is then saved on your desktop as one zip file to send to Claude.\n" +
		"It holds timings, memory use and Dafin's logs; your projects and media are not included."
	if messageBox(intro, caption, mbOKCancel|mbIconInformation) != idOK {
		return
	}

	work, err := os.MkdirTemp("", "dafin-perf-")
	if err != nil {
		messageBox("Could not create a temporary folder: "+err.Error(), caption, mbOK|mbIconError)
		return
	}
	defer os.RemoveAll(work)

	info, sessionLog, err := record(dafin, work)
	if err != nil {
		messageBox("Could not start Dafin:\n"+err.Error(), caption, mbOK|mbIconError)
		return
	}
	zipPath, err := writeZip(info, work, sessionLog)
	if err != nil {
		messageBox("Could not save the log:\n"+err.Error(), caption, mbOK|mbIconError)
		return
	}
	messageBox("Saved on your desktop:\n\n"+filepath.Base(zipPath)+"\n\nSend this file to Claude.",
		caption, mbOK|mbIconInformation)
	exec.Command("explorer.exe", "/select,", zipPath).Start()
}

func fileExists(path string) bool {
	st, err := os.Stat(path)
	return err == nil && !st.IsDir()
}

func findDafin() string {
	// Dragged onto the recorder.
	for _, arg := range os.Args[1:] {
		if strings.EqualFold(filepath.Base(arg), "dafin.exe") && fileExists(arg) {
			return arg
		}
	}
	// Next to the recorder.
	if self, err := os.Executable(); err == nil {
		if candidate := filepath.Join(filepath.Dir(self), "dafin.exe"); fileExists(candidate) {
			return candidate
		}
	}
	// Where the installer put it.
	for _, root := range []syscall.Handle{syscall.HKEY_LOCAL_MACHINE, syscall.HKEY_CURRENT_USER} {
		for _, key := range installKeys {
			if dir := registryString(root, key, "InstallLocation"); dir != "" {
				if candidate := filepath.Join(dir, "dafin.exe"); fileExists(candidate) {
					return candidate
				}
			}
		}
	}
	for _, base := range []string{os.Getenv("ProgramFiles"), os.Getenv("LOCALAPPDATA") + `\Programs`} {
		for _, name := range []string{"Dafin", "Dafin Nightly"} {
			if candidate := filepath.Join(base, name, "dafin.exe"); base != "" && fileExists(candidate) {
				return candidate
			}
		}
	}
	return ""
}

func dafinRunning() bool {
	for _, p := range listProcesses() {
		if strings.EqualFold(p.exe, "dafin.exe") {
			return true
		}
	}
	return false
}

func windowsVersion() string {
	const key = `SOFTWARE\Microsoft\Windows NT\CurrentVersion`
	name := registryString(syscall.HKEY_LOCAL_MACHINE, key, "ProductName")
	display := registryString(syscall.HKEY_LOCAL_MACHINE, key, "DisplayVersion")
	build := registryString(syscall.HKEY_LOCAL_MACHINE, key, "CurrentBuild")
	ubr := registryString(syscall.HKEY_LOCAL_MACHINE, key, "UBR")
	text := strings.TrimSpace(name + " " + display)
	if build != "" {
		text += " (build " + build
		if ubr != "" {
			text += "." + ubr
		}
		text += ")"
	}
	return text
}

// Lines Dafin prints, each stamped with the time it arrived, plus the user's marks, in one file.
type sessionWriter struct {
	mu      sync.Mutex
	file    *os.File
	partial []byte
}

func (s *sessionWriter) line(text string) {
	s.mu.Lock()
	defer s.mu.Unlock()
	fmt.Fprintf(s.file, "%s  %s\r\n", time.Now().Format("15:04:05.000"), text)
}

// io.Writer for the child's stdout and stderr: splits into lines and stamps each.
type lineStamper struct{ out *sessionWriter }

func (l lineStamper) Write(p []byte) (int, error) {
	l.out.mu.Lock()
	buf := append(l.out.partial, p...)
	var lines []string
	for {
		i := bytes.IndexByte(buf, '\n')
		if i < 0 {
			break
		}
		lines = append(lines, strings.TrimRight(string(buf[:i]), "\r"))
		buf = buf[i+1:]
	}
	l.out.partial = append([]byte(nil), buf...)
	l.out.mu.Unlock()
	for _, text := range lines {
		l.out.line(text)
	}
	return len(p), nil
}

func record(dafin, work string) (sessionInfo, string, error) {
	info := sessionInfo{recorderVersion: recorderVersion, dafinPath: dafin, windows: windowsVersion()}
	if st, err := os.Stat(dafin); err == nil {
		info.dafinVersion = "dafin.exe of " + st.ModTime().Format("2006-01-02 15:04")
	}
	sessionPath := filepath.Join(work, "session.log")
	file, err := os.Create(sessionPath)
	if err != nil {
		return info, "", err
	}
	defer file.Close()
	out := &sessionWriter{file: file}

	cmd := exec.Command(dafin)
	cmd.Dir = filepath.Dir(dafin)
	cmd.Env = append(os.Environ(),
		"DRIFT_PERF_LOG=1",          // timing summaries once a second ("DafinPerf ...")
		"DRIFT_PLAYBACK_STATS=1",    // a playback summary at each pause
		"QT_FORCE_STDERR_LOGGING=1", // Qt's messages to our pipe, not only to the debugger
	)
	stamper := lineStamper{out: out}
	cmd.Stdout = stamper
	cmd.Stderr = stamper
	// A worker process that inherited the pipe must not keep the recording open after Dafin.
	cmd.WaitDelay = 5 * time.Second

	out.line(fmt.Sprintf("==== Recording started: %s", dafin))
	info.started = time.Now()
	if err := cmd.Start(); err != nil {
		return info, "", err
	}

	var marksMu sync.Mutex
	stopHotkey, hotkeyOK := watchHotkey(func() {
		marksMu.Lock()
		info.marks = append(info.marks, time.Now())
		n := len(info.marks)
		marksMu.Unlock()
		out.line(fmt.Sprintf("==== MARK %d: slow right now (Ctrl+Alt+M) ====", n))
		beep()
	})
	if !hotkeyOK {
		info.warnings = append(info.warnings, "Ctrl+Alt+M is taken by another program; no marks could be recorded.")
	}

	// Dafin and every process it starts (the export worker, the software-OpenGL relaunch on weak
	// computers), sampled every second until the last dafin.exe of the family has closed.
	family := map[uint32]bool{uint32(cmd.Process.Pid): true}
	lastCPU := map[uint32]uint64{}
	lastAt := time.Now()
	rootDone := make(chan struct{})
	var exitErr error
	go func(done chan struct{}) { exitErr = cmd.Wait(); close(done) }(rootDone)

	ticker := time.NewTicker(time.Second)
	defer ticker.Stop()
	rootExited := false
	for {
		select {
		case <-rootDone:
			rootExited = true
			rootDone = nil // a closed channel is always ready: from now on, only the ticker
		case <-ticker.C:
		}
		procs := listProcesses()
		for changed := true; changed; {
			changed = false
			for _, p := range procs {
				if !family[p.pid] && family[p.parent] {
					family[p.pid] = true
					changed = true
				}
			}
		}
		now := time.Now()
		s := sample{at: now, systemFreeMB: systemFreeMB()}
		var cpuDelta uint64
		dafinAlive := false
		for _, p := range procs {
			if !family[p.pid] {
				continue
			}
			working, private, cpu, ok := processUsage(p.pid)
			if !ok {
				continue
			}
			s.processes++
			s.workingMB += float64(working) / (1 << 20)
			s.privateMB += float64(private) / (1 << 20)
			if prev, seen := lastCPU[p.pid]; seen && cpu >= prev {
				cpuDelta += cpu - prev
			}
			lastCPU[p.pid] = cpu
			if strings.EqualFold(p.exe, "dafin.exe") {
				dafinAlive = true
			}
		}
		if wall := now.Sub(lastAt).Seconds(); wall > 0 {
			s.cpuPercent = float64(cpuDelta) / 1e7 / wall * 100
		}
		lastAt = now
		if s.processes > 0 {
			info.samples = append(info.samples, s)
		}
		if rootExited && !dafinAlive {
			break
		}
	}
	stopHotkey()
	marksMu.Lock() // a mark being written as the loop stopped has finished
	marks := append([]time.Time(nil), info.marks...)
	marksMu.Unlock()
	info.marks = marks
	info.ended = time.Now()
	info.exitCode = cmd.ProcessState.ExitCode()
	if exitErr != nil && info.exitCode == 0 {
		info.warnings = append(info.warnings, "Dafin's output: "+exitErr.Error())
	}
	out.line(fmt.Sprintf("==== Dafin closed, exit code %d", info.exitCode))
	return info, sessionPath, nil
}

func readLines(path string) []string {
	data, err := os.ReadFile(path)
	if err != nil {
		return nil
	}
	return strings.Split(strings.ReplaceAll(string(data), "\r\n", "\n"), "\n")
}

// Dafin's own files for this session: %LOCALAPPDATA%\Dafin\crash (the session log and any crash
// report) and %LOCALAPPDATA%\Dafin\Dafin\logs (the rotating log), changed since the start.
func dafinFiles(since time.Time) map[string]string {
	files := map[string]string{} // name in the zip -> path
	local := os.Getenv("LOCALAPPDATA")
	if local == "" {
		return files
	}
	since = since.Add(-2 * time.Second)
	crash := filepath.Join(local, "Dafin", "crash")
	if entries, err := os.ReadDir(crash); err == nil {
		for _, e := range entries {
			name := e.Name()
			if e.IsDir() || !(name == "dafin-log.txt" || strings.HasPrefix(name, "crash-")) {
				continue
			}
			if st, err := e.Info(); err == nil && st.ModTime().After(since) {
				files[name] = filepath.Join(crash, name)
			}
		}
	}
	logs := filepath.Join(local, "Dafin", "Dafin", "logs")
	if entries, err := os.ReadDir(logs); err == nil {
		for _, e := range entries {
			name := e.Name()
			if e.IsDir() || !strings.HasPrefix(name, "dafin.log") {
				continue
			}
			if st, err := e.Info(); err == nil && st.ModTime().After(since) {
				files[name] = filepath.Join(logs, name)
			}
		}
	}
	return files
}

func writeZip(info sessionInfo, work, sessionLog string) (string, error) {
	files := dafinFiles(info.started)
	lines := readLines(sessionLog)
	if len(totalsFrom(lines)) == 0 {
		// Nothing reached the pipe (a relaunched Dafin does not inherit it): Dafin's own log.
		if path, ok := files["dafin-log.txt"]; ok {
			lines = readLines(path)
		}
	}
	summary := formatSummary(info, lines)

	desktop := desktopFolder()
	if desktop == "" {
		desktop = filepath.Join(os.Getenv("USERPROFILE"), "Desktop")
	}
	target := filepath.Join(desktop, zipName(info.started))
	for i := 2; fileExists(target); i++ {
		target = filepath.Join(desktop, strings.TrimSuffix(zipName(info.started), ".zip")+fmt.Sprintf(" %d.zip", i))
	}
	out, err := os.Create(target)
	if err != nil {
		return "", err
	}
	zw := zip.NewWriter(out)
	add := func(name string, data []byte) error {
		w, err := zw.CreateHeader(&zip.FileHeader{Name: name, Method: zip.Deflate, Modified: time.Now()})
		if err != nil {
			return err
		}
		_, err = w.Write(data)
		return err
	}
	addFile := func(name, path string) error {
		in, err := os.Open(path)
		if err != nil {
			return nil // gone or locked: skip it, the rest is still worth having
		}
		defer in.Close()
		w, err := zw.CreateHeader(&zip.FileHeader{Name: name, Method: zip.Deflate, Modified: time.Now()})
		if err != nil {
			return err
		}
		_, err = io.Copy(w, bufio.NewReader(in))
		return err
	}
	errs := []error{
		add("summary.txt", []byte(summary)),
		add("resources.csv", []byte(formatResourcesCSV(info))),
		addFile("session.log", sessionLog),
	}
	names := make([]string, 0, len(files))
	for name := range files {
		names = append(names, name)
	}
	sort.Strings(names)
	for _, name := range names {
		errs = append(errs, addFile(name, files[name]))
	}
	errs = append(errs, zw.Close(), out.Close())
	for _, e := range errs {
		if e != nil {
			os.Remove(target)
			return "", e
		}
	}
	return target, nil
}
