# Test a host

`blood test` runs your program with real plug-ins, without network and without files.

## Write a plug-in in the test

Wasm has a text format, and [`Manifest.new`](reference.md#manifestnew) accepts it. A small plug-in fits into the test:

```blood docs/snippets/snippets_tests.blood#returns its input
```

Here, `ECHO` is this module:

```text docs/snippets/snippets_tests.blood#ECHO
```

Extism's functions for a plug-in are in the module `extism:host/env`. Your own functions are in `extism:host/user`.

## Use a plug-in from a file

For a compiled plug-in, read the file with [`Manifest.file`](reference.md#manifestfile) in a test that provides
`std.sys.Host`. Its package needs `test_caps: [.Fs]`.

To test the text of a manifest, use the file system in memory, `std.sys.MemFs`:

```blood docs/snippets/snippets_tests.blood#reads manifests
```

## Replace the services

A host function is ordinary code, and its services can have a stand-in:

```blood docs/snippets/snippets_tests.blood#FixedUsers,answers functions of the host
```

[HTTP](http.md#test-it) shows a client without network. For the log, provide a `std.Log` layer that keeps the messages, such
as `log.Ring` of Blood's `log` package.

## Test a failure

Use `try` to get the failure as a value, or `catch` to look into it:

```blood docs/snippets/snippets_tests.blood#gives the problem of the closure to the caller
```
