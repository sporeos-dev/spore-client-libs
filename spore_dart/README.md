# Spore Dart

Use Spore from Dart command-line programs and Flutter desktop apps on Linux,
macOS, and Windows. Mobile and web are not supported.

## Create a project

Install Dart 3.14.4 or newer, Flutter 3.50.4 or newer for the Flutter example,
and a C++17 toolchain (Clang on Linux, Xcode command-line tools on macOS, or
Visual Studio C++ build tools and the Windows SDK on Windows). Flutter desktop
also needs its platform build dependencies; on Linux these include CMake,
Ninja, pkg-config, and GTK 3 development headers. Run `flutter doctor -v` to
check your setup.

From the directory containing your `spore-client-libs` checkout, create either
or both projects:

```sh
dart create -t console spore_cli
flutter create --platforms=linux,macos,windows spore_flutter
```

In each project's `pubspec.yaml`, add:

```yaml
dependencies:
  spore_dart:
    path: ../spore-client-libs/spore_dart
```

Keep any existing dependencies in that section. Adjust the path if your
checkout is elsewhere, then fetch dependencies:

```sh
(cd spore_cli && dart pub get)
(cd spore_flutter && flutter pub get)
```

Keep `spore_dart` in its repository checkout: its build hook needs the sibling
C client and parser sources. No Flutter plugin registration is needed.

## Before connecting

Start the Spore hub and install a [node manifest](https://github.com/sporeos-dev/spore-os-protocol/blob/main/versions/v0d3/MANIFEST.md)
for each application:

```sh
spore SPORE.node.install path=/absolute/path/to/your.manifest.spore.yaml
```

The examples use `com.example.spore_cli` and `com.example.spore_flutter`;
replace these IDs with your installed node IDs if different. Set the
manifest's `app` to the executable being run and request this permission:

```yaml
permissions:
  - name: dev.sporeos.SPORE.node.path
    reasons:
      - Look up this node's executable path.
```

Approve the permission during installation. The hub verifies the node during
connection; changing `socketPath` does not bypass registration or
verification. For `dart run` or `flutter run`, configure the manifest for
the actual runtime executable and the trust appropriate to your setup.

Both examples ask the hub for their own installed node's executable path.
`call` matches the final response or rejection by handle. Use a fresh handle
for every request, including after a timeout.

## Command line

Replace `spore_cli/bin/spore_cli.dart` with:

```dart
import 'dart:io';

import 'package:spore_dart/spore_dart.dart';

Future<void> main() async {
  const nodeId = 'com.example.spore_cli';
  SporeClient? client;

  try {
    client = await SporeClient.connect(nodeId);
    final response = await client.call(
      'dev.sporeos.SPORE.node.path',
      handle: 'path-1',
      arguments: {'node': nodeId},
    );
    if (response.kind == SporeEventKind.rejection) {
      stderr.writeln('Request rejected: ${response.code}: ${response.message}');
      exitCode = 1;
    } else {
      print('Node executable: ${response.arguments['path']}');
    }
  } catch (error) {
    stderr.writeln('Spore request failed: $error');
    exitCode = 1;
  } finally {
    await client?.close();
  }
}
```

Run it from `spore_cli` with `dart run`. To use a non-default hub socket,
pass `socketPath: '/path/to/spore.sock'` to `SporeClient.connect`.

## Flutter

Replace `spore_flutter/lib/main.dart` with:

```dart
import 'dart:async';

import 'package:material_ui/material_ui.dart';
import 'package:spore_dart/spore_dart.dart';

void main() => runApp(const SporeApp());

class SporeApp extends StatefulWidget {
  const SporeApp({super.key});

  @override
  State<SporeApp> createState() => _SporeAppState();
}

class _SporeAppState extends State<SporeApp> {
  static const nodeId = 'com.example.spore_flutter';
  SporeClient? _client;
  String _status = 'Connecting...';
  bool _busy = false;
  int _nextHandle = 0;

  @override
  void initState() {
    super.initState();
    _connect();
  }

  Future<void> _connect() async {
    try {
      final client = await SporeClient.connect(nodeId);
      if (!mounted) {
        await client.close();
        return;
      }
      setState(() {
        _client = client;
        _status = 'Connected';
      });
    } catch (error) {
      if (mounted) setState(() => _status = 'Connection failed: $error');
    }
  }

  Future<void> _getNodePath() async {
    final client = _client!;
    setState(() => _busy = true);
    try {
      final response = await client.call(
        'dev.sporeos.SPORE.node.path',
        handle: 'path-${++_nextHandle}',
        arguments: {'node': nodeId},
      );
      if (!mounted) return;
      setState(() {
        _status = response.kind == SporeEventKind.rejection
            ? 'Request rejected: ${response.code}: ${response.message}'
            : 'Node executable: ${response.arguments['path']}';
      });
    } catch (error) {
      if (mounted) setState(() => _status = 'Request failed: $error');
    } finally {
      if (mounted) setState(() => _busy = false);
    }
  }

  @override
  void dispose() {
    final client = _client;
    if (client != null) unawaited(client.close());
    super.dispose();
  }

  @override
  Widget build(BuildContext context) => MaterialApp(
    home: Scaffold(
      appBar: AppBar(title: const Text('Spore example')),
      body: Center(
        child: Column(
          mainAxisSize: MainAxisSize.min,
          children: [
            Text(_status),
            ElevatedButton(
              onPressed: _client == null || _busy ? null : _getNodePath,
              child: const Text('Get node path'),
            ),
          ],
        ),
      ),
    ),
  );
}
```

Run `flutter run -d linux` from `spore_flutter` (or use `macos` or `windows`
on that platform). The app owns one client and starts closing it when the
root widget is disposed. If your app controls its shutdown, await
`client.close()` before disposing the root for ordered cleanup.

## Sharing a Flutter client

For a small widget tree, pass the client through constructors. For a deeper
tree, an `InheritedWidget` can make the same client available to descendants:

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
    if (scope == null) throw StateError('No SporeScope above this widget');
    return scope.client;
  }

  @override
  bool updateShouldNotify(SporeScope oldWidget) => client != oldWidget.client;
}
```

Once the root has connected, wrap the part of the tree that needs the client:
`SporeScope(client: client, child: const MyApp())`. Descendant widgets can
then get it with `SporeScope.of(context)` and make calls as above. The root
still owns and closes the client; the scope only shares it.
