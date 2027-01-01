// Copyright 2027 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

import 'dart:async';
import 'dart:io';

import 'package:spore_dart/spore_dart.dart';

Future<void> main(List<String> args) async {
  if (args.length != 2) {
    stderr.writeln('Usage: dart run example/echo_node.dart NODE_ID CAPABILITY');
    exitCode = 64;
    return;
  }

  StreamSubscription<SporeEvent>? events;
  StreamSubscription<ProcessSignal>? interrupt;
  SporeClient? client;
  try {
    final connection = await SporeClient.connect(
      args[0],
      onSetup: (connection) {
        events = connection.events.listen((event) async {
          if (event.kind != SporeEventKind.request || event.name != args[1]) {
            return;
          }
          try {
            await connection.reply(
              event,
              arguments: {'text': event.arguments['text'] ?? ''},
            );
          } on SporeClientException catch (error) {
            stderr.writeln(error);
          }
        }, onError: (Object error) => stderr.writeln(error));
      },
    );
    client = connection;
    interrupt = ProcessSignal.sigint.watch().listen((_) {
      unawaited(connection.close());
    });
    await connection.done;
  } on SporeClientException catch (error) {
    stderr.writeln(error);
    exitCode = 1;
  } finally {
    await interrupt?.cancel();
    await events?.cancel();
    await client?.close();
  }
}
