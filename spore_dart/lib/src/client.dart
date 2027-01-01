// Copyright 2027 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

part of '../spore_dart.dart';

enum SporeEventKind {
  request,
  response,
  rejection,
  guard,
  mutate,
  publish,
  witness,
  watchAttach,
  watchDetach,
  watchEmit,
  watchEnd,
  streamOpen,
  streamChunk,
  streamClose,
  parseError,
}

/// A wire frame already classified by the shared Spore client.
final class SporeEvent {
  const SporeEvent(
    this.kind,
    this.raw, {
    this.name,
    this.handle,
    this.arguments = const {},
    this.flags = const {},
    this.field,
    this.text,
    this.code,
    this.message,
  });

  final SporeEventKind kind;
  final String raw;
  final String? name;
  final String? handle;
  final Map<String, String> arguments;
  final Set<String> flags;
  final String? field;
  final String? text;
  final String? code;
  final String? message;
}

final class SporeClientException implements Exception {
  const SporeClientException(this.message);

  final String message;

  @override
  String toString() => 'SporeClientException: $message';
}

/// One connection to a Spore hub. Create a new client to reconnect.
final class SporeClient {
  SporeClient._(this._onSetup);

  final FutureOr<void> Function(SporeClient)? _onSetup;
  final _events = StreamController<SporeEvent>.broadcast();
  final _started = Completer<void>();
  final _done = Completer<void>();
  final _pendingCalls = <String, Completer<SporeEvent?>>{};
  late final NativeCallable<bindings.spore_dart_event_fnFunction> _listener;
  late final Pointer<bindings.spore_dart_client> _handle;
  Future<void> _sendQueue = Future<void>.value();
  bool _closing = false;

  /// Starts the handshake and lets [onSetup] subscribe or make setup calls
  /// before the shared client sends `READY`. If omitted, no setup is required.
  static Future<SporeClient> connect(
    String nodeId, {
    String? socketPath,
    FutureOr<void> Function(SporeClient)? onSetup,
  }) async {
    if (nodeId.isEmpty || nodeId.contains('\n') || nodeId.contains('\r')) {
      throw ArgumentError.value(nodeId, 'nodeId', 'Expected a single node ID');
    }
    if (socketPath != null && socketPath.isEmpty) {
      throw ArgumentError.value(socketPath, 'socketPath', 'Must not be empty');
    }
    final client = SporeClient._(onSetup);
    using((arena) {
      final id = _nativeText(nodeId, arena);
      final path = socketPath == null
          ? nullptr
          : _nativeText(socketPath, arena);
      client._listener = NativeCallable.listener(client._onNativeEvent);
      client._handle = bindings.spore_dart_client_start(
        id,
        path,
        client._listener.nativeFunction,
      );
    });
    if (client._handle == nullptr) {
      client._listener.close();
      throw const SporeClientException('Could not start native Spore client');
    }
    try {
      await client._started.future;
    } catch (_) {
      await client.close();
      rethrow;
    }
    return client;
  }

  /// Incoming frames. Subscribe in `onSetup` to see frames arriving immediately.
  Stream<SporeEvent> get events => _events.stream;

  /// Completes after the listener has stopped and native resources are freed.
  Future<void> get done => _done.future;

  Future<void> sendRequest(
    String command, {
    String handle = '',
    Map<String, String> arguments = const {},
    Iterable<String> flags = const [],
  }) => sendRaw(
    serializeRequest(
      command,
      handle: handle,
      arguments: arguments,
      flags: flags,
    ),
  );

  /// Waits for a final response or rejection with this request's handle.
  /// [timeout] applies after the send. Intermediate frames arrive via [events].
  Future<SporeEvent> call(
    String command, {
    required String handle,
    Map<String, String> arguments = const {},
    Iterable<String> flags = const [],
    Duration timeout = const Duration(seconds: 5),
  }) async {
    if (handle.isEmpty || _pendingCalls.containsKey(handle)) {
      throw ArgumentError.value(
        handle,
        'handle',
        'Expected a unique nonempty handle',
      );
    }
    final waiter = Completer<SporeEvent?>();
    _pendingCalls[handle] = waiter;
    try {
      await sendRequest(
        command,
        handle: handle,
        arguments: arguments,
        flags: flags,
      );
      final reply = await waiter.future.timeout(timeout);
      if (reply == null) {
        throw const SporeClientException('Connection closed before response');
      }
      return reply;
    } finally {
      _pendingCalls.remove(handle);
    }
  }

  /// Replies to a request, guard, mutate or watch attach event.
  Future<void> reply(
    SporeEvent event, {
    Map<String, String> arguments = const {},
    Iterable<String> flags = const [],
  }) => _reply(
    bindings.SPORE_DART_RESPONSE,
    event,
    arguments: arguments,
    flags: flags,
  );

  Future<void> reject(
    SporeEvent event,
    String code,
    String message, {
    Map<String, String> arguments = const {},
  }) => _reply(
    bindings.SPORE_DART_REJECTION,
    event,
    code: code,
    message: message,
    arguments: arguments,
  );

  Future<void> _reply(
    int kind,
    SporeEvent event, {
    String code = '',
    String message = '',
    Map<String, String> arguments = const {},
    Iterable<String> flags = const [],
  }) {
    final name = event.name;
    final handle = event.handle;
    if (name == null || handle == null || name.isEmpty || handle.isEmpty) {
      throw ArgumentError('A reply needs an event with a name and a handle');
    }
    return _sendFrame(
      kind,
      name: name,
      handle: handle,
      code: code,
      message: message,
      arguments: arguments,
      flags: flags,
    );
  }

  Future<void> publish(
    String topic, {
    Map<String, String> arguments = const {},
    Iterable<String> flags = const [],
  }) => _sendFrame(
    bindings.SPORE_DART_PUBLISH,
    name: topic,
    arguments: arguments,
    flags: flags,
  );

  Future<void> witness(
    String body, {
    Map<String, String> arguments = const {},
    Iterable<String> flags = const [],
  }) => _sendFrame(
    bindings.SPORE_DART_WITNESS,
    message: body,
    arguments: arguments,
    flags: flags,
  );

  Future<void> watchAttach(
    String name,
    String handle, {
    Map<String, String> arguments = const {},
    Iterable<String> flags = const [],
  }) => _sendFrame(
    bindings.SPORE_DART_WATCH_ATTACH,
    name: name,
    handle: handle,
    arguments: arguments,
    flags: flags,
  );

  Future<void> watchDetach(String handle) =>
      _sendFrame(bindings.SPORE_DART_WATCH_DETACH, handle: handle);

  Future<void> watchEmit(
    String handle, {
    Map<String, String> arguments = const {},
    Iterable<String> flags = const [],
  }) => _sendFrame(
    bindings.SPORE_DART_WATCH_EMIT,
    handle: handle,
    arguments: arguments,
    flags: flags,
  );

  Future<void> watchEnd(
    String handle, {
    Map<String, String> arguments = const {},
    Iterable<String> flags = const [],
  }) => _sendFrame(
    bindings.SPORE_DART_WATCH_END,
    handle: handle,
    arguments: arguments,
    flags: flags,
  );

  Future<void> _sendFrame(
    int kind, {
    String name = '',
    String handle = '',
    String code = '',
    String message = '',
    Map<String, String> arguments = const {},
    Iterable<String> flags = const [],
  }) => sendRaw(
    _encodeWithFields(
      arguments,
      flags,
      (arena, keys, values, count, nativeFlags, flagCount) =>
          bindings.spore_dart_frame_to_wire(
            kind,
            _nativeText(name, arena),
            _nativeText(handle, arena),
            _nativeText(code, arena),
            _nativeText(message, arena),
            keys,
            values,
            count,
            nativeFlags,
            flagCount,
          ),
    ),
  );

  /// Sends an already serialized wire frame in order, off the calling isolate.
  Future<void> sendRaw(String line) =>
      _enqueue((address) => _send(address, line));

  /// Opens a streamed reply with the given field names.
  Future<SporeStreamWriter> openStream(
    SporeEvent event,
    Iterable<String> fields, {
    Map<String, String> arguments = const {},
    Iterable<String> flags = const [],
  }) async {
    final name = event.name;
    final handle = event.handle;
    if (name == null || handle == null || name.isEmpty || handle.isEmpty) {
      throw ArgumentError('A streamed reply needs a name and a handle');
    }
    final fieldList = fields.toList();
    final copiedArgs = Map<String, String>.of(arguments);
    final copiedFlags = flags.toList();
    final writer = await _enqueue(
      (address) => _openWriter(
        address,
        name,
        handle,
        fieldList,
        copiedArgs,
        copiedFlags,
      ),
    );
    return SporeStreamWriter._(this, writer);
  }

  Future<T> _enqueue<T>(Future<T> Function(int) run) {
    if (_closing) {
      return Future.error(const SporeClientException('Client is closed'));
    }
    final operation = _sendQueue.then((_) {
      if (_closing) {
        throw const SporeClientException('Client is closed');
      }
      return run(_handle.address);
    });
    // A send failure belongs to its caller, not to the next send.
    _sendQueue = operation.then<void>((_) {}, onError: (Object _) {});
    return operation;
  }

  Future<void> close() {
    if (!_closing) {
      _closing = true;
      bindings.spore_dart_client_stop(_handle);
    }
    return done;
  }

  static Future<void> _send(int address, String line) => Isolate.run(
    () => using((arena) {
      final data = _nativeText(line, arena);
      final result = bindings.spore_dart_client_send(
        Pointer.fromAddress(address),
        data,
        data.cast<Utf8>().length,
      );
      _checkNativeResult(result);
    }),
  );

  void _onNativeEvent(int kind, Pointer<Char> text, int size) {
    try {
      switch (kind) {
        case bindings.SPORE_DART_SETUP:
          unawaited(_finishSetup());
        case bindings.SPORE_DART_FAILURE:
          _failSetup(SporeClientException(_decode(text, size)));
        case bindings.SPORE_DART_CLOSED:
          _closing = true;
          _failSetup(
            const SporeClientException('Connection closed during setup'),
          );
          for (final waiter in _pendingCalls.values) {
            if (!waiter.isCompleted) waiter.complete(null);
          }
          unawaited(_dispose());
        default:
          if (!_closing) {
            try {
              final event = _event(kind, text, size);
              if (event.kind == SporeEventKind.response ||
                  event.kind == SporeEventKind.rejection) {
                final waiter = _pendingCalls[event.handle];
                if (waiter != null && !waiter.isCompleted) {
                  waiter.complete(event);
                }
              }
              _events.add(event);
            } on SporeClientException catch (error, stack) {
              _events.addError(error, stack);
            }
          }
      }
    } finally {
      bindings.spore_dart_free_string(text);
    }
  }

  Future<void> _finishSetup() async {
    try {
      if (_closing) return;
      await _onSetup?.call(this);
      if (_closing) return;
      bindings.spore_dart_client_ready(_handle);
      _started.complete();
    } catch (error, stack) {
      _failSetup(error, stack);
      await close();
    }
  }

  void _failSetup(Object error, [StackTrace? stack]) {
    if (!_started.isCompleted) {
      _started.completeError(error, stack);
    }
  }

  Future<void> _dispose() async {
    await _sendQueue;
    bindings.spore_dart_client_destroy(_handle);
    _listener.close();
    unawaited(_events.close());
    _done.complete();
  }
}

/// A streamed response managed by the shared Spore client.
final class SporeStreamWriter {
  SporeStreamWriter._(this._client, this._writer);

  final SporeClient _client;
  final int _writer;

  Future<void> chunk(String field, String text) =>
      _update(bindings.SPORE_DART_STREAM_WRITE_CHUNK, field: field, text: text);
  Future<void> closeField(String field) =>
      _update(bindings.SPORE_DART_STREAM_WRITE_CLOSE, field: field);
  Future<void> complete() => _update(bindings.SPORE_DART_STREAM_WRITE_COMPLETE);
  Future<void> fail(String code, String message) =>
      _update(bindings.SPORE_DART_STREAM_WRITE_FAIL, code: code, text: message);

  /// Releases the writer without sending a terminal response.
  Future<void> abandon() => _update(bindings.SPORE_DART_STREAM_WRITE_ABANDON);

  Future<void> _update(
    int operation, {
    String field = '',
    String text = '',
    String code = '',
  }) => _client._enqueue(
    (address) => _writeStream(address, _writer, operation, field, text, code),
  );
}

Future<int> _openWriter(
  int address,
  String name,
  String handle,
  List<String> fields,
  Map<String, String> arguments,
  List<String> flags,
) => Isolate.run(
  () => _withFields(arguments, flags, (
    arena,
    keys,
    values,
    count,
    nativeFlags,
    flagCount,
  ) {
    final nativeFields = fields.isEmpty
        ? nullptr
        : arena<Pointer<Char>>(fields.length);
    for (var i = 0; i < fields.length; i++) {
      nativeFields[i] = _nativeText(fields[i], arena);
    }
    final writer = arena<Uint64>();
    _checkNativeResult(
      bindings.spore_dart_writer_open(
        Pointer.fromAddress(address),
        _nativeText(name, arena),
        _nativeText(handle, arena),
        nativeFields,
        fields.length,
        keys,
        values,
        count,
        nativeFlags,
        flagCount,
        writer,
      ),
    );
    return writer.value;
  }),
);

Future<void> _writeStream(
  int address,
  int writer,
  int operation,
  String field,
  String text,
  String code,
) => Isolate.run(
  () => using((arena) {
    _checkNativeResult(
      bindings.spore_dart_writer_update(
        Pointer.fromAddress(address),
        writer,
        operation,
        _nativeText(field, arena),
        _nativeText(text, arena),
        _nativeText(code, arena),
      ),
    );
  }),
);

void _checkNativeResult(Pointer<Char> result) {
  if (result == nullptr) return;
  try {
    throw SporeClientException(result.cast<Utf8>().toDartString());
  } finally {
    bindings.spore_dart_free_string(result);
  }
}

String _decode(Pointer<Char> text, int size) =>
    utf8.decode(text.cast<Uint8>().asTypedList(size), allowMalformed: true);

String? _readText(Pointer<Char> text) =>
    text == nullptr ? null : _decode(text, text.cast<Utf8>().length);

SporeEvent _event(int kind, Pointer<Char> data, int size) {
  if (kind == bindings.SPORE_DART_PARSE_ERROR) {
    final raw = _decode(data, size);
    final codeEnd = raw.indexOf('\n');
    final messageEnd = raw.indexOf('\n', codeEnd + 1);
    return SporeEvent(
      SporeEventKind.parseError,
      raw.substring(messageEnd + 1),
      code: raw.substring(0, codeEnd),
      message: raw.substring(codeEnd + 1, messageEnd),
    );
  }
  final type = switch (kind) {
    bindings.SPORE_DART_REQUEST => SporeEventKind.request,
    bindings.SPORE_DART_RESPONSE => SporeEventKind.response,
    bindings.SPORE_DART_REJECTION => SporeEventKind.rejection,
    bindings.SPORE_DART_GUARD => SporeEventKind.guard,
    bindings.SPORE_DART_MUTATE => SporeEventKind.mutate,
    bindings.SPORE_DART_PUBLISH => SporeEventKind.publish,
    bindings.SPORE_DART_WITNESS => SporeEventKind.witness,
    bindings.SPORE_DART_WATCH_ATTACH => SporeEventKind.watchAttach,
    bindings.SPORE_DART_WATCH_DETACH => SporeEventKind.watchDetach,
    bindings.SPORE_DART_WATCH_EMIT => SporeEventKind.watchEmit,
    bindings.SPORE_DART_WATCH_END => SporeEventKind.watchEnd,
    bindings.SPORE_DART_STREAM_OPEN => SporeEventKind.streamOpen,
    bindings.SPORE_DART_STREAM_CHUNK => SporeEventKind.streamChunk,
    bindings.SPORE_DART_STREAM_CLOSE => SporeEventKind.streamClose,
    _ => throw StateError('Unknown Spore event: $kind'),
  };
  String? field;
  if (type == SporeEventKind.streamOpen ||
      type == SporeEventKind.streamChunk ||
      type == SporeEventKind.streamClose) {
    final offset = data.cast<Uint8>().asTypedList(size).indexOf(10);
    if (offset < 0) throw const SporeClientException('Missing stream field');
    field = _decode(data, offset);
    data += offset + 1;
    size -= offset + 1;
  }
  final fields = bindings.spore_dart_fields_decode(data, size);
  if (fields == nullptr) {
    throw const SporeClientException('Could not decode Spore event');
  }
  try {
    final frame = fields.ref;
    final arguments = <String, String>{
      for (var i = 0; i < frame.arg_count; i++)
        _readText(frame.arguments[i].key)!: _readText(
          frame.arguments[i].value,
        )!,
    };
    return SporeEvent(
      type,
      _decode(data, size),
      name: _readText(frame.name),
      handle: _readText(frame.handle),
      arguments: Map.unmodifiable(arguments),
      flags: Set.unmodifiable({
        for (var i = 0; i < frame.flag_count; i++) _readText(frame.flags[i])!,
      }),
      field: field,
      text: frame.stream_text == nullptr
          ? null
          : _decode(frame.stream_text, frame.stream_text_size),
      code: type == SporeEventKind.rejection ? arguments['code'] : null,
      message: type == SporeEventKind.rejection ? arguments['what'] : null,
    );
  } finally {
    bindings.spore_dart_fields_destroy(fields);
  }
}
