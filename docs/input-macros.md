# Real-time input macros

Build an immutable sequence, then execute it synchronously against an Application window:

```cpp
spk::Macro::Builder builder;
builder.add("/keyPress Z");
builder.add("/wait 2000");
builder.add("/keyRelease Z");
const auto macro = builder.build();

spk::Macro::Executor executor;
executor.execute(macro, window);
```

Run blocking playback outside the update thread while the normal application loop is running. The executor does not create a worker. Keep the supplied Window reference valid until execute has copied its facade at entry. The invocation then retains the shared window resource objects; this does not keep the native window open.

| Command | Meaning |
| --- | --- |
| `/keyPress Z` | Enqueue a key press using Sparkle's existing key names. |
| `/keyRelease Z` | Enqueue a key release. |
| `/mouseMove 120 80` | Enqueue an absolute position in client pixels. |
| `/mousePress Left` | Enqueue a button press; buttons are Left, Right and Middle. |
| `/mouseRelease Left` | Enqueue a button release. |
| `/mouseDoubleClick Left` | Enqueue the normal double-click record. |
| `/mouseScroll 0 -1` | Enqueue horizontal and vertical wheel deltas. |
| `/textInput U+00E9` | Enqueue one Unicode scalar. U+0020 represents a space. |
| `/wait 2000` | Wait at least 2,000 milliseconds on the calling thread. |

Commands use the existing CommandParser, including its named parameters. There is no quoted-string text syntax: submit individual Unicode scalars, including whitespace, with textInput. Numeric values must parse fully; non-finite wheel deltas, invalid Unicode scalars and invalid durations are rejected.

Register application-specific commands through executor.commandParser().addCommand using the existing CommandParser API. Callbacks run synchronously on the playback thread and must respect the thread affinity of any objects they access. An executor is reusable sequentially, cannot be reentered, and must not be used concurrently or have its parser mutated during playback. It is neither copyable nor movable.

Completion means the commands finished and input records were queued. It does not mean the records were consumed or their frame rendered. Consecutive commands can be consumed in one update. Use explicit waits when intermediate device state must be observed. A screenshot test must independently synchronize event processing and frame capture; a final fixed sleep is not a completion barrier.

If the target closes during a wait, that wait finishes. Execution then throws spk::Exception and skips remaining commands. Closure is checked before playback and after every command, including the final one. Parser failures and command exceptions also stop execution, with the command number and source text included in the diagnostic. Invocation state is cleared on all exits so the executor can be reused. A moved-from Macro with no backing storage is rejected.

Physical input remains enabled and can interleave with injected events. Playback does not restore held keys or mouse buttons after failure. The first implementation provides neither recording nor file loading.
