// Standard Go (GOOS=wasip1 GOARCH=wasm -buildmode=c-shared) guest calling a host function.
package main

import "github.com/extism/go-pdk"

//go:wasmimport extism:host/user shout
func hostShout(offset uint64) uint64

//go:wasmexport loud
func loud() int32 {
	in := pdk.Input()
	mem := pdk.AllocateBytes(in)
	defer mem.Free()
	outOffset := hostShout(mem.Offset())
	reply := pdk.FindMemory(outOffset)
	pdk.OutputString(string(reply.ReadBytes()) + "!")
	return 0
}

func main() {}
