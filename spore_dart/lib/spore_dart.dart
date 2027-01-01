// Copyright 2027 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

import 'dart:async';
import 'dart:convert';
import 'dart:ffi';
import 'dart:isolate';

import 'package:ffi/ffi.dart';

import 'src/bindings_generated.dart' as bindings;

part 'src/client.dart';

/// Serializes a request using the Spore client library.
///
/// [handle] excludes the wire `~` prefix. This does not contact the hub.
String serializeRequest(
  String command, {
  String handle = '',
  Map<String, String> arguments = const {},
  Iterable<String> flags = const [],
}) => _encodeWithFields(arguments, flags, (
  arena,
  keys,
  values,
  count,
  nativeFlags,
  flagCount,
) {
  return bindings.spore_dart_request_to_wire(
    _nativeText(command, arena),
    _nativeText(handle, arena),
    keys,
    values,
    count,
    nativeFlags,
    flagCount,
  );
});

String _encodeWithFields(
  Map<String, String> arguments,
  Iterable<String> flags,
  Pointer<Char> Function(
    Arena,
    Pointer<Pointer<Char>>,
    Pointer<Pointer<Char>>,
    int,
    Pointer<Pointer<Char>>,
    int,
  )
  encode,
) => _withFields(arguments, flags, (
  arena,
  keys,
  values,
  count,
  nativeFlags,
  flagCount,
) {
  final wire = encode(arena, keys, values, count, nativeFlags, flagCount);
  if (wire == nullptr) throw ArgumentError('Could not serialize Spore frame');
  try {
    return wire.cast<Utf8>().toDartString();
  } finally {
    bindings.spore_dart_free_string(wire);
  }
});

T _withFields<T>(
  Map<String, String> arguments,
  Iterable<String> flags,
  T Function(
    Arena,
    Pointer<Pointer<Char>>,
    Pointer<Pointer<Char>>,
    int,
    Pointer<Pointer<Char>>,
    int,
  )
  encode,
) {
  return using((arena) {
    Pointer<Char> utf8(String value) => _nativeText(value, arena);

    final entries = arguments.entries.toList();
    final flagList = flags.toList();
    final keys = entries.isEmpty
        ? nullptr
        : arena<Pointer<Char>>(entries.length);
    final values = entries.isEmpty
        ? nullptr
        : arena<Pointer<Char>>(entries.length);
    final nativeFlags = flagList.isEmpty
        ? nullptr
        : arena<Pointer<Char>>(flagList.length);
    for (var i = 0; i < entries.length; i++) {
      keys[i] = utf8(entries[i].key);
      values[i] = utf8(entries[i].value);
    }
    for (var i = 0; i < flagList.length; i++) {
      nativeFlags[i] = utf8(flagList[i]);
    }
    return encode(
      arena,
      keys,
      values,
      entries.length,
      nativeFlags,
      flagList.length,
    );
  });
}

Pointer<Char> _nativeText(String value, Arena arena) {
  if (value.contains('\u0000')) {
    throw ArgumentError('Spore strings must not contain NUL');
  }
  return value.toNativeUtf8(allocator: arena).cast<Char>();
}
