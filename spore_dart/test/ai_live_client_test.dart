// Copyright 2027 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:spore_dart/spore_dart.dart';
import 'package:test/test.dart';

void main() {
  test(
    'setup can receive replies before READY and close wakes the listener',
    () async {
      final directory = await Directory('/tmp').createTemp('spore_dart_test.');
      addTearDown(() => directory.delete(recursive: true));
      final path = '${directory.path}/hub.sock';
      final server = await ServerSocket.bind(
        InternetAddress(path, type: InternetAddressType.unix),
        0,
      );
      addTearDown(server.close);
      final peer = server.first;
      final opening = SporeClient.connect(
        'test.dart',
        socketPath: path,
        onSetup: (client) async {
          final reply = await client.call('demo.setup', handle: 'setup');
          expect(reply.kind, SporeEventKind.response);
          expect(reply.raw, '~setup:demo.setup ok\n');
        },
      );
      final socket = await peer;
      addTearDown(socket.destroy);
      final lines = StreamIterator(
        socket
            .cast<List<int>>()
            .transform(utf8.decoder)
            .transform(const LineSplitter()),
      );
      addTearDown(lines.cancel);
      Future<String> readLine() async {
        expect(await lines.moveNext(), isTrue);
        return lines.current;
      }

      expect(await readLine(), 'test.dart');
      socket.write('OK\n');
      expect(await readLine(), 'demo.setup ~setup');
      socket.write('~setup:demo.setup ok\n');
      expect(await readLine(), 'READY');
      final client = await opening;
      addTearDown(client.close);

      final request = client.events.firstWhere(
        (event) => event.kind == SporeEventKind.request,
      );
      socket.write('echo.say text=hello ~echo\n');
      final event = await request;
      expect(event.name, 'echo.say');
      expect(event.handle, 'echo');
      expect(event.arguments, {'text': 'hello'});
      await client.reply(event, arguments: event.arguments);
      expect(await readLine(), '~echo:echo.say ok text=hello');

      await client.publish('clock.changed', arguments: {'value': '1'});
      expect(await readLine(), 'publish clock.changed value=1');
      await client.watchAttach(
        'fs.changed',
        'watch',
        arguments: {'path': '/notes'},
      );
      expect(await readLine(), 'watch attach fs.changed path=/notes ~watch');
      final watching = client.events.firstWhere(
        (event) => event.kind == SporeEventKind.watchEmit,
      );
      socket.write('watch emit ~watch path=/notes/file\n');
      expect((await watching).arguments, {'path': '/notes/file'});

      final check = client.events.firstWhere(
        (event) => event.kind == SporeEventKind.guard,
      );
      socket.write('guard check echo.say ~guard\n');
      await client.reject(await check, 'Denied', 'not allowed');
      expect(
        await readLine(),
        '~guard:echo.say error code=Denied what="not allowed" node_error',
      );

      final inbound = client.events.firstWhere(
        (event) => event.kind == SporeEventKind.streamChunk,
      );
      socket.write('~incoming:output<< first\\n\n');
      final chunk = await inbound;
      expect(chunk.handle, 'incoming');
      expect(chunk.field, 'output');
      expect(chunk.text, 'first\n');

      final streamRequest = client.events.firstWhere(
        (event) => event.kind == SporeEventKind.request,
      );
      socket.write('echo.say ~outgoing\n');
      final writer = await client.openStream(await streamRequest, ['output']);
      expect(await readLine(), '~outgoing:echo.say output=<<');
      await writer.chunk('output', 'one\n');
      expect(await readLine(), r'~outgoing:output<< one\n');
      await writer.closeField('output');
      expect(await readLine(), '~outgoing:output>>');
      await writer.complete();
      expect(await readLine(), '~outgoing:echo.say ok');

      await client.close();
      expect(await lines.moveNext(), isFalse);
      await expectLater(
        client.sendRaw('demo.late'),
        throwsA(isA<SporeClientException>()),
      );
    },
    timeout: const Timeout(Duration(seconds: 10)),
  );

  test('reports a missing hub instead of hanging during setup', () async {
    final directory = await Directory('/tmp').createTemp('spore_dart_test.');
    addTearDown(() => directory.delete(recursive: true));
    await expectLater(
      SporeClient.connect('test.dart', socketPath: '${directory.path}/absent'),
      throwsA(
        isA<SporeClientException>().having(
          (error) => error.message,
          'message',
          contains('ConnectFailed'),
        ),
      ),
    );
  }, timeout: const Timeout(Duration(seconds: 10)));

  test(
    'peer EOF stops the native listener while setup is still pending',
    () async {
      final directory = await Directory('/tmp').createTemp('spore_dart_test.');
      addTearDown(() => directory.delete(recursive: true));
      final path = '${directory.path}/hub.sock';
      final server = await ServerSocket.bind(
        InternetAddress(path, type: InternetAddressType.unix),
        0,
      );
      addTearDown(server.close);
      final peer = server.first;
      final entered = Completer<void>();
      final pending = Completer<void>();
      addTearDown(() => pending.complete());
      final opening = expectLater(
        SporeClient.connect(
          'test.dart',
          socketPath: path,
          onSetup: (_) {
            entered.complete();
            return pending.future;
          },
        ),
        throwsA(isA<SporeClientException>()),
      );
      final socket = await peer;
      addTearDown(socket.destroy);
      final nodeId = socket.first;
      expect(utf8.decode(await nodeId), 'test.dart\n');
      socket.write('OK\n');
      await socket.flush();
      await entered.future;
      await socket.close();
      await opening;
    },
    timeout: const Timeout(Duration(seconds: 10)),
  );
}
