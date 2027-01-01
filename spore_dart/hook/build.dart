import 'package:code_assets/code_assets.dart';
import 'package:hooks/hooks.dart';
import 'package:logging/logging.dart';
import 'package:native_toolchain_c/native_toolchain_c.dart';

void main(List<String> args) async {
  await build(args, (input, output) async {
    if (!input.config.buildCodeAssets) return;
    if (input.config.code.targetOS != OS.macOS) {
      throw UnsupportedError('spore_dart currently supports macOS only');
    }
    final logger = Logger('spore_dart');
    // This archive is private to the wrapper and is not bundled separately.
    final core = CBuilder.library(
      name: 'spore_dart_core',
      language: Language.cpp,
      std: 'c++17',
      linkModePreference: LinkModePreference.static,
      flags: ['-fvisibility=hidden'],
      includes: [
        '../spore_c/include',
        '../spore_c/source',
        '../parser/include',
        '../parser/source',
      ],
      sources: [
        '../parser/source/message.cpp',
        '../parser/source/parser.cpp',
        '../parser/source/spore_parser.cpp',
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
      includes: ['../spore_c/include', '../parser/include', 'src'],
      sources: ['src/spore_dart_wrapper.cpp', 'src/spore_dart_client.cpp'],
      libraries: ['spore_dart_core'],
    );
    await wrapper.run(input: input, output: output, logger: logger);
  });
}
