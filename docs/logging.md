# Logging

A plug-in can write to the log of its host. In Blood, that is the service `std.Log`.

## Show the messages

The first examples provide `std.Log.Null`, which ignores all messages. Blood's `log` package has layers that write them. Add it:

```sh
blood pkg add log --caps Clock,Env,Fs,Stdio
```

This program writes messages from the level Debug to the standard error output:

```blood docs/programs/logs.blood#main
```

The plug-in `greet` of the [PDK](https://eleven19.github.io/extism-blood-pdk/examples/) writes one message, so this prints the
time and `INFO  extism: greeting Ada`.

Keep `std.Log.Null` as the first one. It is the end of the chain, and each log layer can give a message to the one before it.

## Levels

| Plug-in | `std.Log` |
| --- | --- |
| `log_trace` | `Trace` |
| `log_debug` | `Debug` |
| `log_info` | `Info` |
| `log_warn` | `Warn` |
| `log_error` | `Error` |

A plug-in can ask for the lowest level that somebody reads. The SDK asks `std.Log.enabled` for the answer, so a plug-in of the
PDK does not even make a message that your layer would drop.

## Tell plug-ins from your program

All messages of plug-ins have the target `extism`. To treat them in a different way, use `log.Filter.By` with a rule for that
target.

The host uses the separate target `extism.call` when you [trace plug-in calls](observability.md).
To collect only the host's call events, match that target exactly. A guest can include private data in its own messages.
