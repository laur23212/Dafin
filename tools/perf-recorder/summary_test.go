package main

import (
	"strings"
	"testing"
	"time"
)

func TestParsePerfLine(t *testing.T) {
	line := "12:00:01.000  DafinPerf seek.engine n=42 p50=3.10 p95=12.50 max=40.00 sum=180.2 over16=3 over33=1"
	p, ok := parsePerfLine(line)
	if !ok {
		t.Fatal("not parsed")
	}
	if p.name != "seek.engine" || p.n != 42 || p.p95 != 12.5 || p.max != 40 || p.over33 != 1 || p.sum != 180.2 {
		t.Fatalf("wrong fields: %+v", p)
	}
	if _, ok := parsePerfLine("warning: DafinPerf enabled"); ok {
		t.Fatal("the enabled notice is not a timing line")
	}
}

func TestTotalsSortsByTimeOverAFrame(t *testing.T) {
	lines := []string{
		"DafinPerf gui.stall n=2 p50=5.00 p95=50.00 max=60.00 sum=65.0 over16=2 over33=2",
		"DafinPerf composite.work n=30 p50=8.00 p95=12.00 max=20.00 sum=250.0 over16=1 over33=0",
		"DafinPerf gui.stall n=1 p50=40.00 p95=40.00 max=90.00 sum=40.0 over16=1 over33=1",
		"some other line",
	}
	totals := totalsFrom(lines)
	if len(totals) != 2 || totals[0].name != "gui.stall" {
		t.Fatalf("order: %+v", totals)
	}
	stall := totals[0]
	if stall.n != 3 || stall.over33 != 3 || stall.worstMax != 90 || stall.seconds != 2 || stall.slowSecond != 2 {
		t.Fatalf("totals: %+v", stall)
	}
	if got := stall.mean(); got < 34.9 || got > 35.1 {
		t.Fatalf("mean %v", got)
	}
}

func TestSummaryMentionsMarksMemoryAndTimings(t *testing.T) {
	start := time.Date(2026, 12, 10, 12, 0, 0, 0, time.Local)
	info := sessionInfo{
		recorderVersion: "1.0", dafinPath: `C:\Program Files\Dafin\dafin.exe`, windows: "Windows 11",
		started: start, ended: start.Add(90 * time.Second),
		marks: []time.Time{start.Add(30 * time.Second)},
		samples: []sample{
			{at: start.Add(time.Second), workingMB: 900, privateMB: 1100, cpuPercent: 50, processes: 1, systemFreeMB: 6000},
			{at: start.Add(2 * time.Second), workingMB: 1500, privateMB: 1700, cpuPercent: 150, processes: 2, systemFreeMB: 5000},
		},
	}
	text := formatSummary(info, []string{"DafinPerf seek.gui n=5 p50=1.00 p95=2.00 max=3.00 sum=6.0 over16=0 over33=0"})
	for _, want := range []string{"1. 12:00:30", "Peak memory in use   1500 MB", "average 100%", "seek.gui", "Lowest free memory   5000 MB"} {
		if !strings.Contains(text, want) {
			t.Errorf("summary lacks %q:\n%s", want, text)
		}
	}
	empty := formatSummary(sessionInfo{started: start, ended: start}, nil)
	if !strings.Contains(empty, "No DafinPerf lines") || !strings.Contains(empty, "none") {
		t.Errorf("empty summary:\n%s", empty)
	}
	csv := formatResourcesCSV(info)
	if !strings.Contains(csv, "12:00:02,2.0,1500.0,1700.0,150.0,2,5000") {
		t.Errorf("csv:\n%s", csv)
	}
}

func TestZipNameIsPlain(t *testing.T) {
	name := zipName(time.Date(2026, 12, 10, 9, 5, 0, 0, time.Local))
	if name != "Dafin performance log 2026-12-10 09-05.zip" {
		t.Fatalf("name %q", name)
	}
}
