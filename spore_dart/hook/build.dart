import 'package:code_assets/code_assets.dart';
import 'package:hooks/hooks.dart';
import 'package:logging/logging.dart';
import 'package:native_toolchain_c/native_toolchain_c.dart';

void main(List<String> args) async {
  await build(args, (input, output) async {
    if (!input.config.buildCodeAssets) return;
    final targetOS = input.config.code.targetOS;
    if (targetOS != OS.macOS &&
        targetOS != OS.linux &&
        targetOS != OS.windows) {
      throw UnsupportedError(
        'spore_dart supports Linux, macOS, and Windows desktop targets only',
      );
    }
    final logger = Logger('spore_dart');
    final coreFlags = targetOS == OS.windows
        ? <String>[]
        : ['-fvisibility=hidden'];
    // Keep the archives private, and avoid duplicate message.obj names on MSVC.
    final parser = CBuilder.library(
      name: 'spore_dart_parser',
      language: Language.cpp,
      std: 'c++17',
      linkModePreference: LinkModePreference.static,
      flags: coreFlags,
      includes: ['../parser/include', '../parser/source'],
      sources: [
        '../parser/source/message.cpp',
        '../parser/source/parser.cpp',
        '../parser/source/spore_parser.cpp',
      ],
    );
    await parser.run(input: input, output: output, logger: logger);
    final core = CBuilder.library(
      name: 'spore_dart_core',
      language: Language.cpp,
      std: 'c++17',
      linkModePreference: LinkModePreference.static,
      flags: coreFlags,
      includes: [
        '../spore_c/include',
        '../spore_c/source',
        '../parser/include',
        '../parser/source',
      ],
      sources: [
        '../spore_c/source/client.cpp',
        '../spore_c/source/message.cpp',
        '../spore_c/source/parsed_message_util.cpp',
        '../spore_c/source/publish.cpp',
        '../spore_c/source/request.cpp',
        '../spore_c/source/response.cpp',
        '../spore_c/source/spore_c.cpp',
        '../spore_c/source/stream.cpp',
        '../spore_c/source/watch.cpp',
        '../spore_c/source/witness.cpp',
      ],
    );
    await core.run(input: input, output: output, logger: logger);
    final wrapper = CBuilder.library(
      name: 'spore_dart_wrapper',
      assetName: 'src/bindings_generated.dart',
      language: Language.cpp,
      std: 'c++17',
      linkModePreference: LinkModePreference.dynamic,
      includes: ['../spore_c/include', '../parser/include', 'src'],
      sources: ['src/spore_dart_wrapper.cpp', 'src/spore_dart_client.cpp'],
      libraries: [
        'spore_dart_core',
        'spore_dart_parser',
        if (targetOS == OS.windows) 'ws2_32',
      ],
    );
    await wrapper.run(input: input, output: output, logger: logger);
  });
}
