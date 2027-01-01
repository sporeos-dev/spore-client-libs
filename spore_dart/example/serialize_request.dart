// Copyright 2027 Matt Harrison
// SPDX-License-Identifier: Apache-2.0

import 'dart:io';

import 'package:spore_dart/spore_dart.dart';

void main() {
  stdout.write(
    serializeRequest(
      'echo.say',
      handle: 'example-1',
      arguments: {'text': 'Hello from Dart'},
    ),
  );
}
