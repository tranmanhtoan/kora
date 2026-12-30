// Windows entry point for the LINE JSON-RPC bridge. Keep the system PATH and
// the account-specific working directory out of runtime discovery.
package main

import (
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"syscall"
)

func main() {
	exe, err := os.Executable()
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	dir := filepath.Join(filepath.Dir(exe), "line")
	args := append([]string{filepath.Join(dir, "bridge.mjs")}, os.Args[1:]...)
	cmd := exec.Command(filepath.Join(dir, "node.exe"), args...)
	cmd.SysProcAttr = &syscall.SysProcAttr{HideWindow: true, CreationFlags: 0x08000000} // CREATE_NO_WINDOW
	cmd.Stdin, cmd.Stdout, cmd.Stderr = os.Stdin, os.Stdout, os.Stderr
	if err := cmd.Run(); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
