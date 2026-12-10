package main

// Summary of a recorded session: the "DafinPerf" lines Dafin writes once a second with
// DRIFT_PERF_LOG=1 (src/playback/stats/PerfLog.cpp), the marks the user pressed, and the memory
// and CPU samples the recorder took. Pure, so it is tested on any platform (summary_test.go).

import (
	"fmt"
	"regexp"
	"sort"
	"strconv"
	"strings"
	"time"
)

// One "DafinPerf <name> n= p50= p95= max= sum= over16= over33=" line.
type perfLine struct {
	name   string
	n      int
	p50    float64
	p95    float64
	max    float64
	sum    float64
	over16 int
	over33 int
}

var perfPattern = regexp.MustCompile(
	`DafinPerf (\S+) n=(\d+) p50=([\d.]+) p95=([\d.]+) max=([\d.]+) sum=([\d.]+) over16=(\d+) over33=(\d+)`)

func parsePerfLine(line string) (perfLine, bool) {
	m := perfPattern.FindStringSubmatch(line)
	if m == nil {
		return perfLine{}, false
	}
	atoi := func(s string) int { v, _ := strconv.Atoi(s); return v }
	atof := func(s string) float64 { v, _ := strconv.ParseFloat(s, 64); return v }
	return perfLine{
		name: m[1], n: atoi(m[2]), p50: atof(m[3]), p95: atof(m[4]), max: atof(m[5]),
		sum: atof(m[6]), over16: atoi(m[7]), over33: atoi(m[8]),
	}, true
}

// Totals for one metric over the whole session.
type perfTotal struct {
	name       string
	seconds    int     // summary lines seen (one per second it had samples)
	n          int     // samples
	sum        float64 // ms
	worstP95   float64
	worstMax   float64
	over16     int
	over33     int
	slowSecond int // seconds whose p95 was over one 30 fps frame (33.4 ms)
}

func (t perfTotal) mean() float64 {
	if t.n == 0 {
		return 0
	}
	return t.sum / float64(t.n)
}

func totalsFrom(lines []string) []perfTotal {
	byName := map[string]*perfTotal{}
	for _, line := range lines {
		p, ok := parsePerfLine(line)
		if !ok {
			continue
		}
		t := byName[p.name]
		if t == nil {
			t = &perfTotal{name: p.name}
			byName[p.name] = t
		}
		t.seconds++
		t.n += p.n
		t.sum += p.sum
		t.over16 += p.over16
		t.over33 += p.over33
		if p.p95 > t.worstP95 {
			t.worstP95 = p.p95
		}
		if p.max > t.worstMax {
			t.worstMax = p.max
		}
		if p.p95 > 33.4 {
			t.slowSecond++
		}
	}
	out := make([]perfTotal, 0, len(byName))
	for _, t := range byName {
		out = append(out, *t)
	}
	// Most time over a frame first: what the user most likely felt.
	sort.Slice(out, func(i, j int) bool {
		if out[i].over33 != out[j].over33 {
			return out[i].over33 > out[j].over33
		}
		if out[i].worstMax != out[j].worstMax {
			return out[i].worstMax > out[j].worstMax
		}
		return out[i].name < out[j].name
	})
	return out
}

// One memory/CPU sample of Dafin and its child processes (the export worker).
type sample struct {
	at           time.Time
	workingMB    float64 // physical memory in use
	privateMB    float64 // committed private memory
	cpuPercent   float64 // of one core, all processes together
	processes    int
	systemFreeMB float64
}

type sessionInfo struct {
	recorderVersion string
	dafinPath       string
	dafinVersion    string
	windows         string
	started         time.Time
	ended           time.Time
	exitCode        int
	marks           []time.Time
	samples         []sample
	warnings        []string // things the recorder could not do
}

func formatSummary(info sessionInfo, logLines []string) string {
	var b strings.Builder
	w := func(format string, args ...any) { fmt.Fprintf(&b, format, args...) }

	w("Dafin performance recording\r\n")
	w("===========================\r\n\r\n")
	w("Recorder      %s\r\n", info.recorderVersion)
	w("Dafin         %s\r\n", info.dafinPath)
	if info.dafinVersion != "" {
		w("Dafin build   %s\r\n", info.dafinVersion)
	}
	if info.windows != "" {
		w("Windows       %s\r\n", info.windows)
	}
	w("Started       %s\r\n", info.started.Format("2006-01-02 15:04:05"))
	w("Ended         %s (%s)\r\n", info.ended.Format("2006-01-02 15:04:05"),
		info.ended.Sub(info.started).Round(time.Second))
	w("Exit code     %d\r\n", info.exitCode)
	for _, warning := range info.warnings {
		w("Note          %s\r\n", warning)
	}

	w("\r\nMarks (Ctrl+Alt+M)\r\n")
	if len(info.marks) == 0 {
		w("  none\r\n")
	}
	for i, m := range info.marks {
		w("  %d. %s  (+%s)\r\n", i+1, m.Format("15:04:05"), m.Sub(info.started).Round(time.Second))
	}

	if len(info.samples) > 0 {
		var peakWorking, peakPrivate, peakCPU, minFree float64
		minFree = -1
		var sumCPU float64
		for _, s := range info.samples {
			if s.workingMB > peakWorking {
				peakWorking = s.workingMB
			}
			if s.privateMB > peakPrivate {
				peakPrivate = s.privateMB
			}
			if s.cpuPercent > peakCPU {
				peakCPU = s.cpuPercent
			}
			if s.systemFreeMB > 0 && (minFree < 0 || s.systemFreeMB < minFree) {
				minFree = s.systemFreeMB
			}
			sumCPU += s.cpuPercent
		}
		last := info.samples[len(info.samples)-1]
		w("\r\nMemory and CPU (every second, Dafin and its worker processes; resources.csv)\r\n")
		w("  Peak memory in use   %.0f MB (at the end %.0f MB)\r\n", peakWorking, last.workingMB)
		w("  Peak committed       %.0f MB\r\n", peakPrivate)
		w("  CPU                  average %.0f%%, peak %.0f%% (100%% = one core)\r\n",
			sumCPU/float64(len(info.samples)), peakCPU)
		if minFree >= 0 {
			w("  Lowest free memory   %.0f MB (whole computer)\r\n", minFree)
		}
	}

	totals := totalsFrom(logLines)
	w("\r\nTimings (DafinPerf, ms; sorted by how often a step took longer than a 30 fps frame)\r\n")
	if len(totals) == 0 {
		w("  No DafinPerf lines were recorded. Is this a Dafin build with DRIFT_PERF_LOG support?\r\n")
	} else {
		w("  %-28s %8s %8s %9s %9s %8s %8s\r\n", "step", "samples", "mean", "worst p95", "worst max", ">16.7ms", ">33.4ms")
		for _, t := range totals {
			w("  %-28s %8d %8.2f %9.2f %9.2f %8d %8d\r\n", t.name, t.n, t.mean(), t.worstP95, t.worstMax, t.over16, t.over33)
		}
	}
	w("\r\nFiles in this zip\r\n")
	w("  summary.txt         this page\r\n")
	w("  session.log         everything Dafin printed, with the time and your marks\r\n")
	w("  resources.csv       memory and CPU every second\r\n")
	w("  dafin-log.txt       Dafin's own log of this session\r\n")
	w("  dafin.log*          Dafin's rotating log\r\n")
	w("  crash-*.txt         crash reports written during the session, if any\r\n")
	return b.String()
}

func formatResourcesCSV(info sessionInfo) string {
	var b strings.Builder
	b.WriteString("time,seconds,working_mb,committed_mb,cpu_percent_of_one_core,processes,system_free_mb\r\n")
	for _, s := range info.samples {
		fmt.Fprintf(&b, "%s,%.1f,%.1f,%.1f,%.1f,%d,%.0f\r\n", s.at.Format("15:04:05"),
			s.at.Sub(info.started).Seconds(), s.workingMB, s.privateMB, s.cpuPercent, s.processes, s.systemFreeMB)
	}
	return b.String()
}

// The zip's name on the desktop: no characters File Explorer or a mail program trips over.
func zipName(at time.Time) string {
	return "Dafin performance log " + at.Format("2006-01-02 15-04") + ".zip"
}
