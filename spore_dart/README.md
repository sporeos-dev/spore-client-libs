# Spore Dart

Standalone client for Dart CLI programs and Flutter desktop apps on Linux,
macOS, and Windows. The client reuses the shared Spore C client and parser.
Mobile and web targets are not supported.

## Try it

Install Dart 3.14.4 or newer and a native C++17 toolchain (Clang on Linux,
Xcode command-line tools on macOS, or the Visual Studio C++ build tools and
Windows SDK on Windows). Run from this directory:

```sh
dart pub get
dart run example/serialize_request.dart
```

Run `dart test` on Linux or macOS. On Windows, run
`dart test test/ai_wrapper_test.dart`; the live-client tests require Dart's
Unix-domain socket server, which is not available on Windows.

For a deployable CLI bundle that includes the native asset:

```sh
dart build cli -t example/serialize_request.dart -o build/serialize_request
```

Run the executable in `build/serialize_request/bundle/bin/` and keep the
adjacent `bundle/lib/` directory with it. `dart compile exe` does not bundle
the native asset.

From a Dart or Flutter app in a neighboring directory, add a path dependency
(adjust the path for your checkout):

```yaml
dependencies:
  spore_dart:
    path: ../spore-client-libs/spore_dart
```

No Flutter project or plugin registration is required. The package must stay
in its repository checkout: the build hook uses the sibling C and parser
sources.

## Run a node

With the hub running and a node ID and capability registered for your
executable, run the [echo example](example/echo_node.dart):

```sh
dart run example/echo_node.dart YOUR_NODE_ID YOUR_ECHO_CAPABILITY
```

When developing against a separate hub, `SporeClient.connect` also accepts
`socketPath`; the default is the normal installed hub socket. This does not
bypass the hub's node registration or verification.

```dart
final client = await SporeClient.connect(
  'com.example.node',
  onSetup: (client) async {
    // Register incoming event handlers or await setup replies here.
    // The shared client sends READY after this callback returns successfully.
  },
);
try {
  final reply = await client.call('echo.say', handle: 'echo-1',
    arguments: {'text': 'hello'});
  print(reply.arguments['text']);
} finally {
  await client.close();
}
```

`events` is a broadcast stream of Dart-owned messages. Subscribe in `onSetup`
if you need the earliest events. `sendRequest` only sends; `call` waits for
the final matching response or rejection. Use a fresh handle for each
request so a late reply cannot be mistaken for a newer call. Stream opens, chunks, and field closes are delivered
separately from the final response.

Use `reply` or `reject` for incoming requests, guard checks, mutations, and
watch attaches. `publish`, `witness`, and `watchAttach`/`watchDetach`/
`watchEmit`/`watchEnd` send those frame types. A successful watch attach send
is not acceptance; match the ordinary reply by handle. To stream a reply,
call `openStream`, send `chunk` values, `closeField` for each declared field,
and `complete` (or `fail` for a terminal error).

Use `await client.close()` to stop the listener and release its resources.
`client.done` also completes when the peer disconnects; create a new
`SporeClient` to reconnect. Close the client before shutting down its Dart
isolate.

## Use from Flutter

Keep one client at the app root. The root opens and closes it; widgets that
listen to `client.events` own and cancel their subscriptions. For a short
widget chain, constructor injection is simplest:

```dart
class EchoPage extends StatelessWidget {
  const EchoPage({super.key, required this.client});

  final SporeClient client;

  @override
  Widget build(BuildContext context) => StreamBuilder<SporeEvent>(
    stream: client.events,
    builder: (context, snapshot) => Text(snapshot.data?.raw ?? 'Waiting'),
  );
}

// In the root's build method, once the client is ready:
// EchoPage(client: client)
```

For deeper trees, use an `InheritedWidget`. Like `Theme.of(context)`, lookup
depends on where the widget sits in the tree, not a global variable:

```dart
class SporeScope extends InheritedWidget {
  const SporeScope({
    super.key,
    required this.client,
    required super.child,
  });

  final SporeClient client;

  static SporeClient of(BuildContext context) {
    final scope = context.dependOnInheritedWidgetOfExactType<SporeScope>();
    if (scope == null) {
      throw StateError('No SporeScope above this widget');
    }
    return scope.client;
  }

  @override
  bool updateShouldNotify(SporeScope oldWidget) => client != oldWidget.client;
}

// At the root: SporeScope(client: client, child: const MyApp())
// In a descendant's build method: EchoPage(client: SporeScope.of(context))
```

The scope updates consumers if the client instance changes; it doesn't
rebuild them for every Spore message. Use `StreamBuilder` (as above) or a
separate subscription for messages. For ordered app shutdown, await
`client.close()` before disposing the root. A Flutter `dispose` callback is
synchronous, so use it only as a fallback to start cleanup if needed.

## Native boundary

The generated Dart bindings target only the private
[wrapper header](src/spore_dart_wrapper.h). Do not pass `spore_c` client or
message handles through that header. The wrapper copies borrowed callback
data before handing it to Dart and waits for native work to stop before
releasing the callback. The [build hook](hook/build.dart) compiles the C
client and parser into private static archives, then links them into a single
native asset named `spore_dart_wrapper`. Dart and Flutter load that asset as a
dynamic library; there is no separate Spore C or parser library to install.
This is not a fully statically linked app.

Regenerate bindings after changing the wrapper header:

```sh
dart run ffigen --config ffigen.yaml
```
