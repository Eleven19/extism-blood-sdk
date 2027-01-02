// Standard Go (GOOS=wasip1 GOARCH=wasm -buildmode=c-shared) Extism reactor plug-in.
package main

import (
	"errors"
	"strconv"

	"github.com/extism/go-pdk"
)

//go:wasmexport count_vowels
func countVowels() int32 {
	vowels, ok := pdk.GetConfig("vowels")
	if !ok || vowels == "" {
		vowels = "aeiouAEIOU"
	}
	input := pdk.InputString()
	count := 0
	for _, r := range input {
		for _, v := range vowels {
			if r == v {
				count++
				break
			}
		}
	}
	total := count
	if prev := pdk.GetVar("total"); len(prev) > 0 {
		if n, err := strconv.Atoi(string(prev)); err == nil {
			total += n
		}
	}
	pdk.SetVar("total", []byte(strconv.Itoa(total)))
	pdk.OutputString(`{"count":` + strconv.Itoa(count) + `,"total":` + strconv.Itoa(total) + `,"vowels":"` + vowels + `"}`)
	return 0
}

//go:wasmexport fail_empty
func failEmpty() int32 {
	if len(pdk.Input()) == 0 {
		pdk.SetError(errors.New("input is empty"))
		return 1
	}
	pdk.Output(pdk.Input())
	return 0
}

func main() {}
