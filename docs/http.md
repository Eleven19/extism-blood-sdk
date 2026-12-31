# HTTP

A plug-in cannot open a connection. It asks its host, and the host decides. In this SDK, two things must be true:

1. The program has an HTTP client. Without one, a request fails.
2. The manifest allows the server.

## Turn it on

Add the second package of this project:

```sh
blood pkg add github:Eleven19/extism-blood-sdk@v{version} --path http --name extism.http --caps Clock,Fs,Net,Process,Random,Scheduler --allow-ffi
```

The command stops, and prints the `Grant` lines that your `package.blood` must have. With them you agree that the HTTP client of
Blood can use the network, the clock and the certificates of the computer. Add them, and run the command again:

```blood
grants: [
    Grant { via: ["extism.http", "http"], source: .Blood, caps: [.Clock, .Fs, .Net, .Process, .Random, .Scheduler] }
    Grant { via: ["extism.http", "http", "schedule"], source: .Blood, caps: [.Clock] }
    Grant { via: ["extism.http", "tls"], source: .Blood, caps: [.Fs] }
    Grant { via: ["extism.http", "http", "tls.io"], source: .Blood, caps: [.Fs, .Net] }
]
```

Then write `extism.http.Live` in place of `extism.Live`:

```blood docs/programs/web.blood#main
```

This program lets [`http.wasm`](https://github.com/extism/plugins/releases/latest/download/http.wasm), a plug-in that Extism
publishes, get a page.

> Blood's TLS is new code, and nobody has audited it. If you use `extism.http.Live`, you accept that. If you cannot accept it,
> [use AWS-LC](#use-a-different-tls).

## Allow servers

[`with_allowed_host`](reference.md#manifestwith_allowed_host) allows one server, or a pattern. In a pattern, `*` stands for any text and
`?` for one character:

| Pattern | Allows | Does not allow |
| --- | --- | --- |
| `example.com` | `example.com` | `www.example.com` |
| `*.example.com` | `www.example.com` | `example.com` |
| `*` | All servers | |

The port and the path have no effect. The SDK reads the address in the same way as a browser does, and sends the request to
the host that it checked. For all other hosts, the call fails with `HttpNotAllowed`.

## What the client does

- It sends only `https` requests, and only to public addresses. A plug-in cannot reach `localhost` or the network of your office.
- It uses TLS 1.3. A server that has only TLS 1.2 gives a failure.
- It does not follow redirects. The plug-in gets the status 301 or 302 and can send a new request, which the SDK checks again.
- A request gets the time that remains for the call. If the plug-in has no time limit, one request can take 60 seconds.
- An answer can have 50 MiB. [`with_max_http_response_bytes`](reference.md#manifestwith_max_http_response_bytes) changes that.

A status such as 404 is an answer, not a failure.

## Use `http` or a local server

[`extism.http.Unrestricted`](reference.md#extismhttpunrestricted) is the same client, but it also sends clear `http` requests and
reaches private addresses. `with_allowed_host` still applies. The example `relay` uses it for a server on the same computer:

```blood examples/relay/relay.blood#relayed,main
```

## Give the headers to the plug-in

A plug-in gets the status and the body. As in other Extism hosts, it does not get the headers of the answer. To change that, use
[`with_response_headers`](reference.md#manifestwith_response_headers).

## Use a different TLS

[`extism.http.Public`](reference.md#extismhttppublic) is the client of `Live` without a choice of TLS. With Blood's `tls.awslc`
package, the same client uses AWS-LC, a C library that many products use:

```blood
provide { std.sys.Host, std.Log.Null, extism.Wasmtime, http.DnsLookup, tls.awslc.Sys, tls.awslc.Live, extism.http.Public } {
    // ...
}
```

The program needs the packages `http`, `tls` and `tls.awslc` for this.

## Use a client of your own

If the program has an `http.Client`, for example with retries, [`extism.http.FromClient`](reference.md#extismhttpfromclient) lets the
plug-ins use it. This function adds it around one call:

```blood docs/snippets/clients.blood#page
```

Do not use a client that follows redirects. It can go to a server that the manifest does not allow.

You can also write the service yourself. It has one function, and the SDK has already checked the host:

```blood docs/snippets/clients.blood#Offline
```

## Test it

A test needs no network. Blood's `http.Client.Stub` gives fixed answers, and a layer such as `Offline` works too:

```blood docs/snippets/snippets_tests.blood#uses a client of its own
```
