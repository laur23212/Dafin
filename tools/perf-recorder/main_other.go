//go:build !windows

package main

import "fmt"

// The recorder drives Windows APIs; elsewhere only the summary code builds (for its tests).
func main() {
	fmt.Println("Dafin Perf Recorder runs on Windows only.")
}
