// Copyright 2027 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

import 'package:spore_dart/spore_dart.dart';
import 'package:test/test.dart';

void main() {
  test('serializes through the native client with no optional fields', () {
    expect(serializeRequest('clock.get_time'), 'clock.get_time\n');
  });

  test('preserves Unicode, quotes and line breaks in arguments', () {
    expect(
      serializeRequest(
        'echo.say',
        handle: 'h1',
        arguments: {'text': 'café "hello"\n', 'zone': 'UTC'},
        flags: ['verbose'],
      ),
      'echo.say ~h1 text="café \\"hello\\"\\n" zone=UTC verbose\n',
    );
  });

  test('rejects a NUL rather than passing truncated text to the C wrapper', () {
    expect(
      () => serializeRequest('echo.say', arguments: {'text': 'hey\u0000there'}),
      throwsArgumentError,
    );
  });
}
